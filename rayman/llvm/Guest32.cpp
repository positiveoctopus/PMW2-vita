// guest32: runs the game's C on a 32-bit CPU with its data somewhere else than on the PS2.
//
// Every pointer value of the game is a PS2 address ("guest"): it is what the game's data holds, compares and
// computes with. Only where memory is reached is it made a real address, by adding a constant:
//
//     real = guest + BASE        BASE = &revo_zone - ZONE_LO   (modulo 2^32)
//
// Being modulo 2^32, this also covers what is outside the zone (heap, stack, constants of the C): their guest
// address is real - BASE. No 4 GB block and no second stack are needed, unlike on a 64-bit CPU.
//
// Values that are certainly real (locals, the C's own constants, and offsets from them) are used as they are, and
// converted only when they are stored, passed, returned or compared.
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/InlineAsm.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/IntrinsicInst.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Operator.h"
#include "llvm/IR/PassManager.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Transforms/Utils/ModuleUtils.h"
#include <map>

using namespace llvm;

static cl::opt<std::string> Symbols("guest32-symbols", cl::desc("name address kind(func|data), one per line"));
static cl::opt<unsigned> ZoneLo("guest32-zone-lo", cl::init(0x100000));
static cl::opt<unsigned> ZoneEnd("guest32-zone-end", cl::init(0x440000));

namespace {

struct Guest32 {
    Module &M;
    LLVMContext &C;
    Type *I32;
    PointerType *Ptr;
    Constant *Base;
    GlobalVariable *Zone;
    FunctionCallee Code;
    std::map<std::string, uint32_t, std::less<>> Syms;
    DenseMap<Value *, Value *> Reals;
    SmallVector<Constant *, 0> Fixups;
    unsigned Accesses = 0, Indirect = 0, Escapes = 0, Shifts = 0;

    explicit Guest32(Module &M) : M(M), C(M.getContext()) {
        if (M.getDataLayout().getPointerSizeInBits() != 32) report_fatal_error("guest32: a 32-bit target is needed");
        I32 = Type::getInt32Ty(C);
        Ptr = PointerType::get(C, 0);
        Zone = cast<GlobalVariable>(M.getOrInsertGlobal("revo_zone", Type::getInt8Ty(C)));
        Base = ConstantExpr::getSub(ConstantExpr::getPtrToInt(Zone, I32), ConstantInt::get(I32, ZoneLo));
        Code = M.getOrInsertFunction("revo_code", FunctionType::get(Ptr, {Ptr}, false));
        auto Buf = MemoryBuffer::getFile(Symbols);
        if (!Buf) report_fatal_error("guest32: -guest32-symbols cannot be read");
        SmallVector<StringRef, 0> Lines;
        (*Buf)->getBuffer().split(Lines, '\n', -1, false);
        for (StringRef L : Lines) {
            auto [Name, Rest] = L.split(' ');
            uint32_t A;
            if (Rest.split(' ').first.getAsInteger(0, A)) report_fatal_error("guest32: bad line in the symbols");
            Syms[Name.str()] = A;
        }
    }

    Constant *guestAddress(uint32_t A) { return ConstantExpr::getIntToPtr(ConstantInt::get(I32, A), Ptr); }
    bool inZone(uint32_t A) const { return A >= ZoneLo && A < ZoneEnd; }

    // ---- which values are real addresses

    bool isReal(const Value *V) const {
        while (auto *G = dyn_cast<GEPOperator>(V)) V = G->getPointerOperand();
        if (isa<AllocaInst>(V) || isa<GlobalValue>(V)) return true;
        if (auto *A = dyn_cast<Argument>(V)) return A->hasByValAttr();
        if (auto *I = dyn_cast<IntrinsicInst>(V)) return I->getIntrinsicID() == Intrinsic::stacksave;
        return false;
    }

    Value *toGuest(Value *V, Instruction *At) {
        if (!isReal(V)) return V;
        ++Escapes;
        IRBuilder<> B(At);
        return B.CreateIntToPtr(B.CreateSub(B.CreatePtrToInt(V, I32), Base), Ptr);
    }

    // The real address of a guest one, computed once, right after the value.
    Value *toReal(Value *V) {
        if (isReal(V)) return V;
        if (auto *K = dyn_cast<Constant>(V))
            return ConstantExpr::getIntToPtr(ConstantExpr::getAdd(ConstantExpr::getPtrToInt(K, I32), Base), Ptr);
        if (Value *R = Reals.lookup(V)) return R;
        Value *R;
        if (auto *G = dyn_cast<GetElementPtrInst>(V)) {
            // The offset stays apart: the CPU's addressing modes take it.
            Value *From = toReal(G->getPointerOperand());
            IRBuilder<> B(G->getNextNode());
            SmallVector<Value *, 4> Idx(G->indices());
            R = B.CreateGEP(G->getSourceElementType(), From, Idx);
        } else {
            BasicBlock::iterator At;
            if (auto *I = dyn_cast<Instruction>(V)) {
                auto P = I->getInsertionPointAfterDef();
                if (!P) report_fatal_error("guest32: no place after a pointer's definition");
                At = *P;
            } else {
                At = cast<Argument>(V)->getParent()->getEntryBlock().getFirstInsertionPt();
            }
            IRBuilder<> B(At->getParent(), At);
            R = B.CreateIntToPtr(B.CreateAdd(B.CreatePtrToInt(V, I32), Base), Ptr);
        }
        Reals[V] = R;
        return R;
    }

    // ---- the game's names

    struct Init { GlobalVariable *G; uint32_t At; };
    SmallVector<Init, 0> Inits;

    void placeSymbols() {
        for (GlobalVariable &G : make_early_inc_range(M.globals())) {
            if (&G == Zone || G.hasLocalLinkage()) continue;
            auto S = Syms.find(G.getName().str());
            if (S == Syms.end()) continue;
            if (!G.isDeclaration() && !inZone(S->second)) continue;
            G.replaceAllUsesWith(guestAddress(S->second));
            if (G.isDeclaration()) { G.eraseFromParent(); continue; }
            G.setName(G.getName() + ".revo_init");
            Inits.push_back({&G, S->second});
        }
        for (Function &F : M) {
            auto S = Syms.find(F.getName().str());
            if (S == Syms.end() || !inZone(S->second)) continue;
            Constant *K = guestAddress(S->second);
            F.replaceUsesWithIf(K, [&](Use &U) {
                auto *Call = dyn_cast<CallBase>(U.getUser());
                return !(Call && Call->isCallee(&U)) && !isa<BlockAddress>(U.getUser());
            });
        }
    }

    // ---- pointers in the C's own data: real at link time, made guest at start (revo_guest32_start)

    void staticPointers(Constant *K, GlobalVariable *G, SmallVectorImpl<Constant *> &Path) {
        if (isa<ConstantInt>(K) || isa<ConstantFP>(K) || isa<ConstantDataSequential>(K) ||
            isa<ConstantAggregateZero>(K) || isa<UndefValue>(K) || isa<ConstantPointerNull>(K))
            return;
        if (K->getType()->isAggregateType()) {
            for (unsigned N = 0; N < K->getNumOperands(); ++N) {
                Path.push_back(ConstantInt::get(I32, N));
                staticPointers(cast<Constant>(K->getOperand(N)), G, Path);
                Path.pop_back();
            }
            return;
        }
        bool Real = false;
        if (K->getType()->isPointerTy()) {
            Real = isReal(K);
        } else if (auto *E = dyn_cast<ConstantExpr>(K)) {
            if (E->getOpcode() == Instruction::PtrToInt) Real = isReal(E->getOperand(0));
            else report_fatal_error("guest32: an unexpected expression in a static value");
        }
        if (!Real) return;
        G->setConstant(false);
        Fixups.push_back(ConstantExpr::getInBoundsGetElementPtr(G->getValueType(), G, ArrayRef<Constant *>(Path)));
    }

    // ---- code

    void strip(Function &F) {
        static const Attribute::AttrKind Of[] = {
            Attribute::NonNull, Attribute::NoAlias, Attribute::Dereferenceable, Attribute::DereferenceableOrNull,
            Attribute::ReadOnly, Attribute::ReadNone, Attribute::WriteOnly, Attribute::Writable,
            Attribute::DeadOnUnwind, Attribute::Initializes, Attribute::Captures, Attribute::Returned};
        auto Do = [&](auto &X, unsigned Args) {
            for (auto K : Of) {
                X.removeRetAttr(K);
                for (unsigned N = 0; N < Args; ++N) X.removeParamAttr(N, K);
            }
            X.removeFnAttr(Attribute::Memory);
        };
        Do(F, F.arg_size());
        for (Instruction &I : instructions(F)) {
            if (auto *Call = dyn_cast<CallBase>(&I); Call && !isa<IntrinsicInst>(Call)) Do(*Call, Call->arg_size());
            if (auto *G = dyn_cast<GetElementPtrInst>(&I); G && !isReal(G)) G->setNoWrapFlags(GEPNoWrapFlags::none());
            I.setMetadata(LLVMContext::MD_noalias, nullptr);
            I.setMetadata(LLVMContext::MD_alias_scope, nullptr);
            I.setMetadata(LLVMContext::MD_nonnull, nullptr);
            I.setMetadata(LLVMContext::MD_dereferenceable, nullptr);
            I.setMetadata(LLVMContext::MD_dereferenceable_or_null, nullptr);
        }
    }

    void intrinsic(IntrinsicInst *I) {
        for (Use &U : I->args())
            if (U->getType()->isPointerTy()) U.set(toReal(U.get()));
        switch (I->getIntrinsicID()) {
        case Intrinsic::memcpy: case Intrinsic::memmove: case Intrinsic::memset: case Intrinsic::memcpy_inline:
        case Intrinsic::memset_inline: case Intrinsic::lifetime_start: case Intrinsic::lifetime_end:
        case Intrinsic::vaend: case Intrinsic::vacopy: case Intrinsic::stackrestore: case Intrinsic::stacksave:
            break;
        case Intrinsic::vastart: {
            // The compiler writes a real address in the va_list; the code that reads it takes a guest one.
            IRBuilder<> B(I->getNextNode());
            Value *At = I->getArgOperand(0);
            B.CreateStore(B.CreateSub(B.CreateLoad(I32, At), Base), At);
            break;
        }
        default:
            for (Use &U : I->args())
                if (U->getType()->isPointerTy())
                    report_fatal_error(Twine("guest32: intrinsic ") + I->getCalledFunction()->getName());
            if (I->getType()->isPointerTy())
                report_fatal_error(Twine("guest32: intrinsic ") + I->getCalledFunction()->getName());
        }
    }

    // A shift by a register: the PS2 (and x86) use the low bits of the count, ARM gives 0 from 32 up.
    void shift(BinaryOperator *I) {
        Value *N = I->getOperand(1);
        if (isa<Constant>(N) || !I->getType()->isIntegerTy()) return;
        unsigned Bits = I->getType()->getIntegerBitWidth() > 32 ? 64 : 32;
        IRBuilder<> B(I);
        // freeze: what the compiler had deduced from "the count is less than 32" must not remove the mask.
        I->setOperand(1, B.CreateAnd(B.CreateFreeze(N), ConstantInt::get(I->getType(), Bits - 1)));
        I->dropPoisonGeneratingFlags();
        ++Shifts;
    }

    void instruction(Instruction *I) {
        if (auto *O = dyn_cast<BinaryOperator>(I); O && O->isShift()) return shift(O);
        if (auto *L = dyn_cast<LoadInst>(I)) { L->setOperand(0, toReal(L->getPointerOperand())); ++Accesses; return; }
        if (auto *S = dyn_cast<StoreInst>(I)) {
            Value *V = S->getValueOperand();
            if (V->getType()->isPointerTy()) S->setOperand(0, toGuest(V, S));
            S->setOperand(1, toReal(S->getPointerOperand()));
            ++Accesses;
            return;
        }
        if (isa<AtomicRMWInst>(I) || isa<AtomicCmpXchgInst>(I) || isa<VAArgInst>(I))
            report_fatal_error("guest32: an atomic access or va_arg");
        if (isa<GetElementPtrInst>(I)) return;
        if (auto *II = dyn_cast<IntrinsicInst>(I)) return intrinsic(II);
        if (auto *Call = dyn_cast<CallBase>(I)) {
            for (unsigned N = 0; N < Call->arg_size(); ++N) {
                Value *V = Call->getArgOperand(N);
                if (!V->getType()->isPointerTy()) continue;
                if (Call->isInlineAsm()) report_fatal_error("guest32: a pointer given to assembly");
                Call->setArgOperand(N, Call->paramHasAttr(N, Attribute::ByVal) ? toReal(V) : toGuest(V, Call));
            }
            Value *To = Call->getCalledOperand();
            if (!Call->isInlineAsm() && !isa<Function>(To)) {
                IRBuilder<> B(Call);
                Call->setCalledOperand(B.CreateCall(Code, {toGuest(To, Call)}));
                ++Indirect;
            }
            if (auto *CI = dyn_cast<CallInst>(Call)) CI->setTailCallKind(CallInst::TCK_None);
            return;
        }
        if (auto *P = dyn_cast<PHINode>(I)) {
            if (!P->getType()->isPointerTy()) return;
            for (unsigned N = 0; N < P->getNumIncomingValues(); ++N) {
                // One value per block, even when it comes in twice (a switch).
                int First = P->getBasicBlockIndex(P->getIncomingBlock(N));
                if (First >= 0 && unsigned(First) < N) { P->setIncomingValue(N, P->getIncomingValue(First)); continue; }
                P->setIncomingValue(N, toGuest(P->getIncomingValue(N), P->getIncomingBlock(N)->getTerminator()));
            }
            return;
        }
        for (Use &U : I->operands())
            if (U->getType()->isPointerTy()) U.set(toGuest(U.get(), I));
    }

    void run() {
        placeSymbols();
        for (Function &F : M) {
            if (F.isDeclaration()) {
                if (!F.isIntrinsic()) strip(F);
                continue;
            }
            strip(F);
            Reals.clear();
            SmallVector<Instruction *, 0> All;
            for (Instruction &I : instructions(F)) All.push_back(&I);
            for (Instruction *I : All) instruction(I);
        }
        for (GlobalVariable &G : M.globals()) {
            if (G.isDeclaration() || G.getName().starts_with("llvm.")) continue;
            SmallVector<Constant *, 4> Path{ConstantInt::get(I32, 0)};
            staticPointers(G.getInitializer(), &G, Path);
        }
        emit("revo_fix", Fixups);
        SmallVector<Constant *, 0> Data;
        for (Init &I : Inits) {
            I.G->setLinkage(GlobalValue::InternalLinkage);
            Data.push_back(guestAddress(I.At));
            Data.push_back(I.G);
            Data.push_back(guestAddress(M.getDataLayout().getTypeAllocSize(I.G->getValueType())));
        }
        emit("revo_init", Data);
        errs() << "guest32: accesses " << Accesses << " indirect " << Indirect << " escapes " << Escapes << " shifts " << Shifts << " fixups "
               << Fixups.size() << " inits " << Inits.size() << "\n";
    }

    // Lists the start code walks (__start_revo_fix...).
    void emit(StringRef Section, ArrayRef<Constant *> Items) {
        if (Items.empty()) return;
        auto *T = ArrayType::get(Ptr, Items.size());
        auto *G = new GlobalVariable(M, T, false, GlobalValue::InternalLinkage, ConstantArray::get(T, Items),
                                     "__" + Section + "_list");
        G->setSection(Section);
        G->setAlignment(Align(4));
        appendToUsed(M, {G});
    }
};

struct Guest32Pass : PassInfoMixin<Guest32Pass> {
    PreservedAnalyses run(Module &M, ModuleAnalysisManager &) {
        Guest32(M).run();
        return PreservedAnalyses::none();
    }
    static bool isRequired() { return true; }
};

}  // namespace

extern "C" LLVM_ATTRIBUTE_WEAK PassPluginLibraryInfo llvmGetPassPluginInfo() {
    return {LLVM_PLUGIN_API_VERSION, "guest32", "1", [](PassBuilder &PB) {
        PB.registerPipelineParsingCallback([](StringRef Name, ModulePassManager &MPM, ArrayRef<PassBuilder::PipelineElement>) {
            if (Name != "guest32") return false;
            MPM.addPass(Guest32Pass());
            return true;
        });
    }};
}

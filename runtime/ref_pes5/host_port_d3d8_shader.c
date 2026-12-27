/* Traduction des shaders de sommets vs.1.1 de PES5 et des étages de texture de Direct3D 8.
 *
 * Le jeu donne ses shaders sous forme de jetons à CreateVertexShader. On en tire un texte
 * compilé par le pilote : GLSL 1.20 sur PC, Cg sur la Vita (compilateur libshacccg). Le
 * corps est le même : seules diffèrent les entêtes (voir V_HEAD_* et F_HEAD_*).
 *
 * Conventions :
 *  - chaque registre de Direct3D devient un vec4 (r0.., oPos, oD0.., oT0..) ;
 *  - les entrées D3DCOLOR sont rangées B, G, R, A en mémoire : relues en .zyxw ;
 *  - la position finale reçoit la même correction que le pipeline fixe du périphérique :
 *    x + w/largeur, -y + w/hauteur, 2z - w (demi-pixel, axe Y, profondeur 0..1 -> -1..1).
 * Un programme de pixels est produit pour chaque combinaison d'étages de texture : avec
 * un shader de sommets, le pipeline fixe de vitaGL ne s'applique plus. */
#include "host_port_d3d8_shader.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#if defined(__vita__)
#define HVS_CG 1
#else
#define HVS_CG 0
#endif

typedef struct { char *p; size_t left; int overflow; } Out;

static void o(Out *b, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b->p, b->left, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= b->left) { b->overflow = 1; return; }
    b->p += n;
    b->left -= (size_t)n;
}

/* ===================== Shaders de sommets ===================== */

typedef struct {
    HvsInfo *info;
    int max_c, relative;
    int writes_t0;
    char err[120];
} Ctx;

static const char *const COMP = "xyzw";

static void swizzle(char *out, uint32_t sw) {
    if (sw == 0xE4u) { out[0] = 0; return; }
    out[0] = '.';
    for (int i = 0; i < 4; i++) out[1 + i] = COMP[(sw >> (2 * i)) & 3u];
    out[5] = 0;
}

/* Registre source sans modificateur ni permutation, avec `add` ajouté à son numéro. */
static void src_reg(Ctx *c, uint32_t t, int add, char *out, size_t n) {
    int num = (int)(t & 0x7FFu) + add, type = (int)((t >> 28) & 7u);
    switch (type) {
    case 0: snprintf(out, n, "r%d", num); break;
    case 1:
        if (num < HVS_MAX_ATTR) c->info->attr[num].used = 1;
        snprintf(out, n, "V%d", num);
        break;
    case 2:
        if (t & (1u << 13)) { c->relative = 1; snprintf(out, n, "c[a0+%d]", num); }
        else { if (num > c->max_c) c->max_c = num; snprintf(out, n, "c[%d]", num); }
        break;
    default:
        snprintf(c->err, sizeof c->err, "registre source de type %d", type);
        snprintf(out, n, "r0");
    }
}

static void src_expr(Ctx *c, uint32_t t, char *out, size_t n) {
    char reg[32], sw[8];
    src_reg(c, t, 0, reg, sizeof reg);
    swizzle(sw, (t >> 16) & 0xFFu);
    uint32_t mod = (t >> 24) & 0xFu;
    if (mod > 1) snprintf(c->err, sizeof c->err, "modificateur de source %u", mod);
    snprintf(out, n, mod == 1 ? "(-%s%s)" : "%s%s", reg, sw);
}

/* Ligne « matrice » : dp4 ou dp3 du vecteur avec le registre constant décalé de `row`. */
static void mat_row(Ctx *c, const char *a, uint32_t m, int row, int three, char *out, size_t n) {
    char reg[32];
    src_reg(c, m, row, reg, sizeof reg);
    if (three) snprintf(out, n, "dot((%s).xyz,%s.xyz)", a, reg);
    else snprintf(out, n, "dot(%s,%s)", a, reg);
}

static void emit_dst(Ctx *c, Out *b, uint32_t d, uint32_t limit, const char *e) {
    int type = (int)((d >> 28) & 7u), num = (int)(d & 0x7FFu);
    uint32_t mask = ((d >> 16) & 0xFu) & limit;
    char name[16];
    switch (type) {
    case 0: snprintf(name, sizeof name, "r%d", num); break;
    case 3: o(b, "a0=int(floor((%s).x));\n", e); return;
    case 4:
        if (num == 1) { o(b, "oFog=(%s).x;\n", e); return; }
        if (num == 2) return;                                   /* taille des points : sans objet */
        snprintf(name, sizeof name, "oPos");
        break;
    case 5:
        if (num == 1) c->info->writes_d1 = 1;
        snprintf(name, sizeof name, "oD%d", num & 1);
        break;
    case 6:
        if (num == 0) c->writes_t0 = 1;
        else { snprintf(c->err, sizeof c->err, "sortie oT%d non gérée", num); return; }
        snprintf(name, sizeof name, "oT0");
        break;
    default:
        snprintf(c->err, sizeof c->err, "registre destination de type %d", type);
        return;
    }
    if (mask == 0xFu) { o(b, "%s=%s;\n", name, e); return; }
    char m[5];
    int k = 0;
    for (int i = 0; i < 4; i++) if (mask >> i & 1u) m[k++] = COMP[i];
    m[k] = 0;
    if (k) o(b, "%s.%s=(%s).%s;\n", name, m, e, m);
}

static int nargs(uint32_t op) {
    switch (op) {
    case 1: case 6: case 7: case 14: case 15: case 16: case 19: case 78: case 79: return 2;
    case 2: case 3: case 5: case 8: case 9: case 10: case 11: case 12: case 13: case 17:
    case 20: case 21: case 22: case 23: case 24: return 3;
    case 4: case 18: return 4;
    }
    return -1;
}

static void translate_op(Ctx *c, Out *b, uint32_t op, const uint32_t *p) {
    char a[48], s1[48], s2[48], e[300], r[4][96];
    uint32_t d = p[0];
    if (op != 0) src_expr(c, p[1], a, sizeof a);
    if (nargs(op) >= 3 && !(op >= 20 && op <= 24)) src_expr(c, p[2], s1, sizeof s1);
    if (nargs(op) >= 4) src_expr(c, p[3], s2, sizeof s2);
    uint32_t limit = 0xFu;
    switch (op) {
    case 1:  snprintf(e, sizeof e, "%s", a); break;
    case 2:  snprintf(e, sizeof e, "%s+%s", a, s1); break;
    case 3:  snprintf(e, sizeof e, "%s-%s", a, s1); break;
    case 4:  snprintf(e, sizeof e, "%s*%s+%s", a, s1, s2); break;
    case 5:  snprintf(e, sizeof e, "%s*%s", a, s1); break;
    case 6:  snprintf(e, sizeof e, "s4(1.0/(%s).w)", a); break;
    case 7:  snprintf(e, sizeof e, "s4(1.0/sqrt(abs((%s).w)))", a); break;
    case 8:  snprintf(e, sizeof e, "s4(dot((%s).xyz,(%s).xyz))", a, s1); break;
    case 9:  snprintf(e, sizeof e, "s4(dot(%s,%s))", a, s1); break;
    case 10: snprintf(e, sizeof e, "min(%s,%s)", a, s1); break;
    case 11: snprintf(e, sizeof e, "max(%s,%s)", a, s1); break;
    case 12: snprintf(e, sizeof e, "s4(1.0)-step(%s,%s)", s1, a); break;
    case 13: snprintf(e, sizeof e, "step(%s,%s)", s1, a); break;
    case 14: case 78: snprintf(e, sizeof e, "s4(pow(2.0,(%s).w))", a); break;
    case 15: case 79: snprintf(e, sizeof e, "s4(log2(abs((%s).w)))", a); break;
    case 16: snprintf(e, sizeof e, "hlit(%s)", a); break;
    case 17: snprintf(e, sizeof e, "vec4(1.0,(%s).y*(%s).y,(%s).z,(%s).w)", a, s1, a, s1); break;
    case 18: snprintf(e, sizeof e, "mix(%s,%s,%s)", s2, s1, a); break;
    case 19: snprintf(e, sizeof e, "fract(%s)", a); break;
    case 20: case 21: case 22: case 23: case 24: {
        int three = op >= 22, rows = op == 20 || op == 22 ? 4 : op == 24 ? 2 : 3;
        limit = rows == 4 ? 0xFu : rows == 3 ? 0x7u : 0x3u;
        for (int i = 0; i < 4; i++) {
            if (i < rows) mat_row(c, a, p[2], i, three, r[i], sizeof r[i]);
            else snprintf(r[i], sizeof r[i], "0.0");
        }
        snprintf(e, sizeof e, "vec4(%s,%s,%s,%s)", r[0], r[1], r[2], r[3]);
        break;
    }
    default:
        snprintf(c->err, sizeof c->err, "instruction %u non gérée", op);
        return;
    }
    emit_dst(c, b, d, limit, e);
}

static const char *attr_type(int t) {
    switch (t) {
    case HVS_FLOAT1: return "float";
    case HVS_FLOAT2: case HVS_SHORT2: return "vec2";
    case HVS_FLOAT3: return "vec3";
    }
    return "vec4";
}
static int attr_bytes(int t) {
    static const int s[8] = {4, 8, 12, 16, 4, 4, 4, 8};
    return s[t & 7];
}

static void parse_decl(const uint32_t *t, HvsInfo *info) {
    int stream = 0, off[16] = {0};
    for (; *t != 0xFFFFFFFFu; t++) {
        uint32_t kind = *t >> 29;
        if (kind == 1) stream = (int)(*t & 0xFu);
        else if (kind == 2) {
            if (*t & (1u << 28)) { off[stream] += 4 * (int)((*t >> 16) & 0xFu); continue; }
            int reg = (int)(*t & 0x1Fu), type = (int)((*t >> 16) & 0xFu) & 7;
            if (reg < HVS_MAX_ATTR) {
                HvsAttr *a = &info->attr[reg];
                a->present = 1; a->stream = (uint8_t)stream; a->type = (uint8_t)type; a->offset = (uint16_t)off[stream];
            }
            off[stream] += attr_bytes(type);
        } else if (kind == 4) {
            int cnt = (int)((*t >> 25) & 0xFu), start = (int)(*t & 0x7Fu);
            for (int i = 0; i < cnt; i++) {
                if (info->ndecl < HVS_NCONST && start + i < HVS_NCONST) {
                    info->decl[info->ndecl].reg = (uint16_t)(start + i);
                    memcpy(info->decl[info->ndecl++].v, t + 1 + 4 * i, 16);
                }
            }
            t += 4 * cnt;
        }
    }
}

int hvs_translate(const uint32_t *decl, const uint32_t *code, HvsInfo *info, char *src, size_t size,
                  char *err, size_t err_size) {
    static char body[32768];
    memset(info, 0, sizeof *info);
    err[0] = 0;
    if (!decl || !code) { snprintf(err, err_size, "shader sans déclaration ou sans code"); return -1; }
    if ((code[0] & 0xFFFF0000u) != 0xFFFE0000u) { snprintf(err, err_size, "version 0x%08X", code[0]); return -1; }
    parse_decl(decl, info);
    Ctx c;
    memset(&c, 0, sizeof c);
    c.info = info;
    c.max_c = -1;
    Out b = {body, sizeof body, 0};
    for (uint32_t i = 1; code[i] != 0x0000FFFFu;) {
        uint32_t t = code[i], op = t & 0xFFFFu;
        if (op == 0xFFFEu) { i += 1 + ((t >> 16) & 0x7FFFu); continue; }
        if (op == 0) { i++; continue; }
        int n = nargs(op);
        if (n < 0) { snprintf(err, err_size, "instruction %u non gérée", op); return -1; }
        translate_op(&c, &b, op, code + i + 1);
        if (c.err[0]) { snprintf(err, err_size, "%s", c.err); return -1; }
        i += 1 + (uint32_t)n;
    }
    info->nconst = c.relative ? HVS_NCONST : c.max_c + 1;
    if (info->nconst < 1) info->nconst = 1;

    Out h = {src, size, 0};
#if HVS_CG
    o(&h, "#define vec2 float2\n#define vec3 float3\n#define vec4 float4\n#define mix lerp\n#define fract frac\n");
#else
    o(&h, "#version 120\n#define saturate(x) clamp(x,0.0,1.0)\n");
#endif
    o(&h, "uniform vec4 c[%d];\nuniform vec2 hfix;\n", info->nconst);
    o(&h, "vec4 s4(float x){return vec4(x,x,x,x);}\n"
          "vec4 hlit(vec4 s){float d=max(s.x,0.0);float e=clamp(s.w,-128.0,128.0);"
          "float p=s.x>0.0?pow(max(s.y,0.0),e):0.0;return vec4(1.0,d,p,1.0);}\n");
#if HVS_CG
    o(&h, "void main(");
    for (int r = 0; r < HVS_MAX_ATTR; r++)
        if (info->attr[r].present && info->attr[r].used) o(&h, "%s v%d,\n", attr_type(info->attr[r].type), r);
    o(&h, "float4 out gl_Position:POSITION,float4 out vD0:COLOR0,%s"
          "float2 out vT0:TEXCOORD0,float out vFog:TEXCOORD1){\n", info->writes_d1 ? "float4 out vD1:COLOR1," : "");
#else
    for (int r = 0; r < HVS_MAX_ATTR; r++)
        if (info->attr[r].present && info->attr[r].used) o(&h, "attribute %s v%d;\n", attr_type(info->attr[r].type), r);
    o(&h, "varying vec4 vD0;\n%svarying vec2 vT0;\nvarying float vFog;\nvoid main(){\n",
      info->writes_d1 ? "varying vec4 vD1;\n" : "");
#endif
    for (int r = 0; r < HVS_MAX_ATTR; r++) {
        HvsAttr *a = &info->attr[r];
        if (!a->used) continue;
        if (!a->present) { o(&h, "vec4 V%d=vec4(0.0,0.0,0.0,1.0);\n", r); continue; }
        switch (a->type) {
        case HVS_FLOAT1: o(&h, "vec4 V%d=vec4(v%d,0.0,0.0,1.0);\n", r, r); break;
        case HVS_FLOAT2: case HVS_SHORT2: o(&h, "vec4 V%d=vec4(v%d,0.0,1.0);\n", r, r); break;
        case HVS_FLOAT3: o(&h, "vec4 V%d=vec4(v%d,1.0);\n", r, r); break;
        case HVS_COLOR: o(&h, "vec4 V%d=v%d.zyxw;\n", r, r); break;
        default: o(&h, "vec4 V%d=v%d;\n", r, r); break;
        }
    }
    for (int r = 0; r < 12; r++) o(&h, "vec4 r%d=vec4(0.0,0.0,0.0,0.0);\n", r);
    o(&h, "int a0=0;\nfloat oFog=1.0;\nvec4 oPos=vec4(0.0,0.0,0.0,1.0);\nvec4 oD0=vec4(1.0,1.0,1.0,1.0);\n"
          "vec4 oD1=vec4(0.0,0.0,0.0,0.0);\nvec4 oT0=vec4(0.0,0.0,0.0,1.0);\n");
    o(&h, "%s", body);
    o(&h, "gl_Position=vec4(oPos.x+oPos.w*hfix.x,-oPos.y+oPos.w*hfix.y,2.0*oPos.z-oPos.w,oPos.w);\n"
          "vD0=saturate(oD0);\nvT0=oT0.xy;\nvFog=oFog;\n");
    if (info->writes_d1) o(&h, "vD1=saturate(oD1);\n");
    o(&h, "}\n");
    if (b.overflow || h.overflow) { snprintf(err, err_size, "shader trop long"); return -1; }
    return 0;
}

/* ===================== Étages de texture ===================== */

/* Argument d'étage, `ch` valant "xyz" (couleur) ou "w" (alpha). */
static void stage_arg(char *out, size_t n, uint32_t arg, int s, int alpha, int spec_ok) {
    char base[16];
    switch (arg & 0xFu) {
    case 0: snprintf(base, sizeof base, "vD0"); break;
    case 1: snprintf(base, sizeof base, "cur"); break;
    case 2: snprintf(base, sizeof base, "tx%d", s); break;
    case 3: snprintf(base, sizeof base, "tf"); break;
    case 4: snprintf(base, sizeof base, spec_ok ? "vD1" : "zero"); break;
    default: snprintf(base, sizeof base, "tmp"); break;
    }
    const char *sel = alpha || (arg & 0x20u) ? (alpha ? "w" : "www") : "xyz";
    if (arg & 0x10u) snprintf(out, n, "(1.0-%s.%s)", base, sel);
    else snprintf(out, n, "%s.%s", base, sel);
}

static void stage_op(Out *b, const HfsStage *st, int s, int alpha, int spec_ok) {
    uint32_t op = alpha ? st->aop : st->cop;
    char a[32], x[32], y[32];
    stage_arg(x, sizeof x, alpha ? st->a1 : st->c1, s, alpha, spec_ok);
    stage_arg(y, sizeof y, alpha ? st->a2 : st->c2, s, alpha, spec_ok);
    stage_arg(a, sizeof a, alpha ? st->a0 : st->c0, s, alpha, spec_ok);
    const char *ch = alpha ? "w" : "xyz";
    o(b, "res.%s=", ch);
    switch (op) {
    case 1:  o(b, "cur.%s", ch); break;
    case 2:  o(b, "%s", x); break;
    case 3:  o(b, "%s", y); break;
    case 5:  o(b, "2.0*%s*%s", x, y); break;
    case 6:  o(b, "4.0*%s*%s", x, y); break;
    case 7:  o(b, "%s+%s", x, y); break;
    case 8:  o(b, "%s+%s-0.5", x, y); break;
    case 9:  o(b, "2.0*(%s+%s-0.5)", x, y); break;
    case 10: o(b, "%s-%s", x, y); break;
    case 11: o(b, "%s+%s-%s*%s", x, y, x, y); break;
    case 12: o(b, "mix(%s,%s,vD0.w)", y, x); break;
    case 13: o(b, "mix(%s,%s,tx%d.w)", y, x, s); break;
    case 14: o(b, "mix(%s,%s,tf.w)", y, x); break;
    case 15: o(b, "%s+%s*(1.0-tx%d.w)", x, y, s); break;
    case 16: o(b, "mix(%s,%s,cur.w)", y, x); break;
    case 24:
        if (alpha) o(b, "%s*%s", x, y);
        else o(b, "s3(4.0*dot(%s-0.5,%s-0.5))", x, y);
        break;
    case 25: o(b, "%s+%s*%s", a, x, y); break;
    case 26: o(b, "mix(%s,%s,%s)", y, x, a); break;
    default: o(b, "%s*%s", x, y); break;                        /* 4 MODULATE et opérations rares */
    }
    o(b, ";\n");
}

void hfs_generate(const HfsKey *k, char *src, size_t size) {
    Out b = {src, size, 0};
    int uses_t0 = 0;
    for (int s = 0; s < k->nstages; s++) if (k->s[s].has_tex && k->s[s].tci == 0) uses_t0 = 1;
#if HVS_CG
    o(&b, "#define vec2 float2\n#define vec3 float3\n#define vec4 float4\n#define mix lerp\n#define texture2D tex2D\n");
#else
    o(&b, "#version 120\n#define saturate(x) clamp(x,0.0,1.0)\n");
#endif
    o(&b, "uniform vec4 tf;\nuniform vec4 fogc;\nuniform float aref;\n");
    for (int s = 0; s < k->nstages; s++) if (k->s[s].has_tex) o(&b, "uniform sampler2D t%d;\n", s);
    o(&b, "vec3 s3(float x){return vec3(x,x,x);}\n");
#if HVS_CG
    o(&b, "float4 main(float4 vD0:COLOR0,%s%s%s):COLOR{\n", k->spec ? "float4 vD1:COLOR1," : "",
      uses_t0 ? "float2 vT0:TEXCOORD0," : "", "float vFog:TEXCOORD1");
#else
    o(&b, "varying vec4 vD0;\n%s%svarying float vFog;\nvoid main(){\n", k->spec ? "varying vec4 vD1;\n" : "",
      uses_t0 ? "varying vec2 vT0;\n" : "");
#endif
    o(&b, "vec4 cur=vD0;\nvec4 tmp=vec4(0.0,0.0,0.0,0.0);\nvec4 zero=vec4(0.0,0.0,0.0,0.0);\nvec4 res=cur;\n");
    for (int s = 0; s < k->nstages; s++) {
        const HfsStage *st = &k->s[s];
        if (st->has_tex) {
            if (st->tci == 0) o(&b, "vec4 tx%d=texture2D(t%d,vT0);\n", s, s);
            else o(&b, "vec4 tx%d=texture2D(t%d,vec2(0.0,0.0));\n", s, s);
        } else o(&b, "vec4 tx%d=cur;\n", s);    /* sans texture : passe la couleur courante */
        stage_op(&b, st, s, 0, k->spec);
        stage_op(&b, st, s, 1, k->spec);
        o(&b, "%s=saturate(res);\n", st->result == 5 ? "tmp" : "cur");
    }
    if (k->spec) o(&b, "cur.xyz=saturate(cur.xyz+vD1.xyz);\n");
    static const char *const CMP[9] = {"", "false", "cur.w<aref", "cur.w==aref", "cur.w<=aref",
                                       "cur.w>aref", "cur.w!=aref", "cur.w>=aref", "true"};
    if (k->atest >= 1 && k->atest <= 7) o(&b, "if(!(%s))discard;\n", CMP[k->atest]);
    if (k->fog) o(&b, "cur.xyz=mix(fogc.xyz,cur.xyz,saturate(vFog));\n");
#if HVS_CG
    o(&b, "return cur;\n}\n");
#else
    o(&b, "gl_FragColor=cur;\n}\n");
#endif
}

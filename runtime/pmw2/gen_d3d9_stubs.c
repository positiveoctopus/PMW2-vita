/* Généré par tools/pe2xrecomp/gen_com_stubs.py : ne pas modifier à la main. */
#include "host.h"

void host_com_stub_hit(const char *name, int nargs);

static void stub_IDirect3D9_QueryInterface(void) { host_com_stub_hit("IDirect3D9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3D9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3D9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3D9_RegisterSoftwareDevice(void) { host_com_stub_hit("IDirect3D9::RegisterSoftwareDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3D9_GetAdapterCount(void) { host_com_stub_hit("IDirect3D9::GetAdapterCount", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3D9_GetAdapterIdentifier(void) { host_com_stub_hit("IDirect3D9::GetAdapterIdentifier", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3D9_GetAdapterModeCount(void) { host_com_stub_hit("IDirect3D9::GetAdapterModeCount", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3D9_EnumAdapterModes(void) { host_com_stub_hit("IDirect3D9::EnumAdapterModes", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3D9_GetAdapterDisplayMode(void) { host_com_stub_hit("IDirect3D9::GetAdapterDisplayMode", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3D9_CheckDeviceType(void) { host_com_stub_hit("IDirect3D9::CheckDeviceType", 5); STDCALL_RET(6, 0x80004001u); }
static void stub_IDirect3D9_CheckDeviceFormat(void) { host_com_stub_hit("IDirect3D9::CheckDeviceFormat", 6); STDCALL_RET(7, 0x80004001u); }
static void stub_IDirect3D9_CheckDeviceMultiSampleType(void) { host_com_stub_hit("IDirect3D9::CheckDeviceMultiSampleType", 6); STDCALL_RET(7, 0x80004001u); }
static void stub_IDirect3D9_CheckDepthStencilMatch(void) { host_com_stub_hit("IDirect3D9::CheckDepthStencilMatch", 5); STDCALL_RET(6, 0x80004001u); }
static void stub_IDirect3D9_CheckDeviceFormatConversion(void) { host_com_stub_hit("IDirect3D9::CheckDeviceFormatConversion", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3D9_GetDeviceCaps(void) { host_com_stub_hit("IDirect3D9::GetDeviceCaps", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3D9_GetAdapterMonitor(void) { host_com_stub_hit("IDirect3D9::GetAdapterMonitor", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3D9_CreateDevice(void) { host_com_stub_hit("IDirect3D9::CreateDevice", 6); STDCALL_RET(7, 0x80004001u); }
const HostShim gen_stubs_IDirect3D9[] = {
    {"QueryInterface", stub_IDirect3D9_QueryInterface},
    {"AddRef", stub_IDirect3D9_AddRef},
    {"Release", stub_IDirect3D9_Release},
    {"RegisterSoftwareDevice", stub_IDirect3D9_RegisterSoftwareDevice},
    {"GetAdapterCount", stub_IDirect3D9_GetAdapterCount},
    {"GetAdapterIdentifier", stub_IDirect3D9_GetAdapterIdentifier},
    {"GetAdapterModeCount", stub_IDirect3D9_GetAdapterModeCount},
    {"EnumAdapterModes", stub_IDirect3D9_EnumAdapterModes},
    {"GetAdapterDisplayMode", stub_IDirect3D9_GetAdapterDisplayMode},
    {"CheckDeviceType", stub_IDirect3D9_CheckDeviceType},
    {"CheckDeviceFormat", stub_IDirect3D9_CheckDeviceFormat},
    {"CheckDeviceMultiSampleType", stub_IDirect3D9_CheckDeviceMultiSampleType},
    {"CheckDepthStencilMatch", stub_IDirect3D9_CheckDepthStencilMatch},
    {"CheckDeviceFormatConversion", stub_IDirect3D9_CheckDeviceFormatConversion},
    {"GetDeviceCaps", stub_IDirect3D9_GetDeviceCaps},
    {"GetAdapterMonitor", stub_IDirect3D9_GetAdapterMonitor},
    {"CreateDevice", stub_IDirect3D9_CreateDevice},
};
const int gen_stubs_IDirect3D9_count = 17;
const int gen_stubs_IDirect3D9_nargs[] = {2, 0, 0, 1, 0, 3, 2, 4, 2, 5, 6, 6, 5, 4, 3, 1, 6};

static void stub_IDirect3DDevice9_QueryInterface(void) { host_com_stub_hit("IDirect3DDevice9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DDevice9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DDevice9_TestCooperativeLevel(void) { host_com_stub_hit("IDirect3DDevice9::TestCooperativeLevel", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DDevice9_GetAvailableTextureMem(void) { host_com_stub_hit("IDirect3DDevice9::GetAvailableTextureMem", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DDevice9_EvictManagedResources(void) { host_com_stub_hit("IDirect3DDevice9::EvictManagedResources", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DDevice9_GetDirect3D(void) { host_com_stub_hit("IDirect3DDevice9::GetDirect3D", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetDeviceCaps(void) { host_com_stub_hit("IDirect3DDevice9::GetDeviceCaps", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetDisplayMode(void) { host_com_stub_hit("IDirect3DDevice9::GetDisplayMode", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetCreationParameters(void) { host_com_stub_hit("IDirect3DDevice9::GetCreationParameters", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_SetCursorProperties(void) { host_com_stub_hit("IDirect3DDevice9::SetCursorProperties", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_SetCursorPosition(void) { host_com_stub_hit("IDirect3DDevice9::SetCursorPosition", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_ShowCursor(void) { host_com_stub_hit("IDirect3DDevice9::ShowCursor", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateAdditionalSwapChain(void) { host_com_stub_hit("IDirect3DDevice9::CreateAdditionalSwapChain", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetSwapChain(void) { host_com_stub_hit("IDirect3DDevice9::GetSwapChain", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetNumberOfSwapChains(void) { host_com_stub_hit("IDirect3DDevice9::GetNumberOfSwapChains", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DDevice9_Reset(void) { host_com_stub_hit("IDirect3DDevice9::Reset", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_Present(void) { host_com_stub_hit("IDirect3DDevice9::Present", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DDevice9_GetBackBuffer(void) { host_com_stub_hit("IDirect3DDevice9::GetBackBuffer", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DDevice9_GetRasterStatus(void) { host_com_stub_hit("IDirect3DDevice9::GetRasterStatus", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_SetDialogBoxMode(void) { host_com_stub_hit("IDirect3DDevice9::SetDialogBoxMode", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_SetGammaRamp(void) { host_com_stub_hit("IDirect3DDevice9::SetGammaRamp", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_GetGammaRamp(void) { host_com_stub_hit("IDirect3DDevice9::GetGammaRamp", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateTexture(void) { host_com_stub_hit("IDirect3DDevice9::CreateTexture", 8); STDCALL_RET(9, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateVolumeTexture(void) { host_com_stub_hit("IDirect3DDevice9::CreateVolumeTexture", 9); STDCALL_RET(10, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateCubeTexture(void) { host_com_stub_hit("IDirect3DDevice9::CreateCubeTexture", 7); STDCALL_RET(8, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateVertexBuffer(void) { host_com_stub_hit("IDirect3DDevice9::CreateVertexBuffer", 6); STDCALL_RET(7, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateIndexBuffer(void) { host_com_stub_hit("IDirect3DDevice9::CreateIndexBuffer", 6); STDCALL_RET(7, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateRenderTarget(void) { host_com_stub_hit("IDirect3DDevice9::CreateRenderTarget", 8); STDCALL_RET(9, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateDepthStencilSurface(void) { host_com_stub_hit("IDirect3DDevice9::CreateDepthStencilSurface", 8); STDCALL_RET(9, 0x80004001u); }
static void stub_IDirect3DDevice9_UpdateSurface(void) { host_com_stub_hit("IDirect3DDevice9::UpdateSurface", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DDevice9_UpdateTexture(void) { host_com_stub_hit("IDirect3DDevice9::UpdateTexture", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetRenderTargetData(void) { host_com_stub_hit("IDirect3DDevice9::GetRenderTargetData", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetFrontBufferData(void) { host_com_stub_hit("IDirect3DDevice9::GetFrontBufferData", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_StretchRect(void) { host_com_stub_hit("IDirect3DDevice9::StretchRect", 5); STDCALL_RET(6, 0x80004001u); }
static void stub_IDirect3DDevice9_ColorFill(void) { host_com_stub_hit("IDirect3DDevice9::ColorFill", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateOffscreenPlainSurface(void) { host_com_stub_hit("IDirect3DDevice9::CreateOffscreenPlainSurface", 6); STDCALL_RET(7, 0x80004001u); }
static void stub_IDirect3DDevice9_SetRenderTarget(void) { host_com_stub_hit("IDirect3DDevice9::SetRenderTarget", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetRenderTarget(void) { host_com_stub_hit("IDirect3DDevice9::GetRenderTarget", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_SetDepthStencilSurface(void) { host_com_stub_hit("IDirect3DDevice9::SetDepthStencilSurface", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetDepthStencilSurface(void) { host_com_stub_hit("IDirect3DDevice9::GetDepthStencilSurface", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_BeginScene(void) { host_com_stub_hit("IDirect3DDevice9::BeginScene", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DDevice9_EndScene(void) { host_com_stub_hit("IDirect3DDevice9::EndScene", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DDevice9_Clear(void) { host_com_stub_hit("IDirect3DDevice9::Clear", 6); STDCALL_RET(7, 0x80004001u); }
static void stub_IDirect3DDevice9_SetTransform(void) { host_com_stub_hit("IDirect3DDevice9::SetTransform", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetTransform(void) { host_com_stub_hit("IDirect3DDevice9::GetTransform", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_MultiplyTransform(void) { host_com_stub_hit("IDirect3DDevice9::MultiplyTransform", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_SetViewport(void) { host_com_stub_hit("IDirect3DDevice9::SetViewport", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetViewport(void) { host_com_stub_hit("IDirect3DDevice9::GetViewport", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_SetMaterial(void) { host_com_stub_hit("IDirect3DDevice9::SetMaterial", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetMaterial(void) { host_com_stub_hit("IDirect3DDevice9::GetMaterial", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_SetLight(void) { host_com_stub_hit("IDirect3DDevice9::SetLight", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetLight(void) { host_com_stub_hit("IDirect3DDevice9::GetLight", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_LightEnable(void) { host_com_stub_hit("IDirect3DDevice9::LightEnable", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetLightEnable(void) { host_com_stub_hit("IDirect3DDevice9::GetLightEnable", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_SetClipPlane(void) { host_com_stub_hit("IDirect3DDevice9::SetClipPlane", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetClipPlane(void) { host_com_stub_hit("IDirect3DDevice9::GetClipPlane", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_SetRenderState(void) { host_com_stub_hit("IDirect3DDevice9::SetRenderState", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetRenderState(void) { host_com_stub_hit("IDirect3DDevice9::GetRenderState", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateStateBlock(void) { host_com_stub_hit("IDirect3DDevice9::CreateStateBlock", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_BeginStateBlock(void) { host_com_stub_hit("IDirect3DDevice9::BeginStateBlock", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DDevice9_EndStateBlock(void) { host_com_stub_hit("IDirect3DDevice9::EndStateBlock", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_SetClipStatus(void) { host_com_stub_hit("IDirect3DDevice9::SetClipStatus", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetClipStatus(void) { host_com_stub_hit("IDirect3DDevice9::GetClipStatus", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetTexture(void) { host_com_stub_hit("IDirect3DDevice9::GetTexture", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_SetTexture(void) { host_com_stub_hit("IDirect3DDevice9::SetTexture", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetTextureStageState(void) { host_com_stub_hit("IDirect3DDevice9::GetTextureStageState", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_SetTextureStageState(void) { host_com_stub_hit("IDirect3DDevice9::SetTextureStageState", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_GetSamplerState(void) { host_com_stub_hit("IDirect3DDevice9::GetSamplerState", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_SetSamplerState(void) { host_com_stub_hit("IDirect3DDevice9::SetSamplerState", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_ValidateDevice(void) { host_com_stub_hit("IDirect3DDevice9::ValidateDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_SetPaletteEntries(void) { host_com_stub_hit("IDirect3DDevice9::SetPaletteEntries", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetPaletteEntries(void) { host_com_stub_hit("IDirect3DDevice9::GetPaletteEntries", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_SetCurrentTexturePalette(void) { host_com_stub_hit("IDirect3DDevice9::SetCurrentTexturePalette", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetCurrentTexturePalette(void) { host_com_stub_hit("IDirect3DDevice9::GetCurrentTexturePalette", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_SetScissorRect(void) { host_com_stub_hit("IDirect3DDevice9::SetScissorRect", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetScissorRect(void) { host_com_stub_hit("IDirect3DDevice9::GetScissorRect", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_SetSoftwareVertexProcessing(void) { host_com_stub_hit("IDirect3DDevice9::SetSoftwareVertexProcessing", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetSoftwareVertexProcessing(void) { host_com_stub_hit("IDirect3DDevice9::GetSoftwareVertexProcessing", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DDevice9_SetNPatchMode(void) { host_com_stub_hit("IDirect3DDevice9::SetNPatchMode", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetNPatchMode(void) { host_com_stub_hit("IDirect3DDevice9::GetNPatchMode", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DDevice9_DrawPrimitive(void) { host_com_stub_hit("IDirect3DDevice9::DrawPrimitive", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_DrawIndexedPrimitive(void) { host_com_stub_hit("IDirect3DDevice9::DrawIndexedPrimitive", 6); STDCALL_RET(7, 0x80004001u); }
static void stub_IDirect3DDevice9_DrawPrimitiveUP(void) { host_com_stub_hit("IDirect3DDevice9::DrawPrimitiveUP", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DDevice9_DrawIndexedPrimitiveUP(void) { host_com_stub_hit("IDirect3DDevice9::DrawIndexedPrimitiveUP", 8); STDCALL_RET(9, 0x80004001u); }
static void stub_IDirect3DDevice9_ProcessVertices(void) { host_com_stub_hit("IDirect3DDevice9::ProcessVertices", 6); STDCALL_RET(7, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateVertexDeclaration(void) { host_com_stub_hit("IDirect3DDevice9::CreateVertexDeclaration", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_SetVertexDeclaration(void) { host_com_stub_hit("IDirect3DDevice9::SetVertexDeclaration", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetVertexDeclaration(void) { host_com_stub_hit("IDirect3DDevice9::GetVertexDeclaration", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_SetFVF(void) { host_com_stub_hit("IDirect3DDevice9::SetFVF", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetFVF(void) { host_com_stub_hit("IDirect3DDevice9::GetFVF", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateVertexShader(void) { host_com_stub_hit("IDirect3DDevice9::CreateVertexShader", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_SetVertexShader(void) { host_com_stub_hit("IDirect3DDevice9::SetVertexShader", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetVertexShader(void) { host_com_stub_hit("IDirect3DDevice9::GetVertexShader", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_SetVertexShaderConstantF(void) { host_com_stub_hit("IDirect3DDevice9::SetVertexShaderConstantF", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_GetVertexShaderConstantF(void) { host_com_stub_hit("IDirect3DDevice9::GetVertexShaderConstantF", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_SetVertexShaderConstantI(void) { host_com_stub_hit("IDirect3DDevice9::SetVertexShaderConstantI", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_GetVertexShaderConstantI(void) { host_com_stub_hit("IDirect3DDevice9::GetVertexShaderConstantI", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_SetVertexShaderConstantB(void) { host_com_stub_hit("IDirect3DDevice9::SetVertexShaderConstantB", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_GetVertexShaderConstantB(void) { host_com_stub_hit("IDirect3DDevice9::GetVertexShaderConstantB", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_SetStreamSource(void) { host_com_stub_hit("IDirect3DDevice9::SetStreamSource", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DDevice9_GetStreamSource(void) { host_com_stub_hit("IDirect3DDevice9::GetStreamSource", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DDevice9_SetStreamSourceFreq(void) { host_com_stub_hit("IDirect3DDevice9::SetStreamSourceFreq", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_GetStreamSourceFreq(void) { host_com_stub_hit("IDirect3DDevice9::GetStreamSourceFreq", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_SetIndices(void) { host_com_stub_hit("IDirect3DDevice9::SetIndices", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetIndices(void) { host_com_stub_hit("IDirect3DDevice9::GetIndices", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_CreatePixelShader(void) { host_com_stub_hit("IDirect3DDevice9::CreatePixelShader", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DDevice9_SetPixelShader(void) { host_com_stub_hit("IDirect3DDevice9::SetPixelShader", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_GetPixelShader(void) { host_com_stub_hit("IDirect3DDevice9::GetPixelShader", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_SetPixelShaderConstantF(void) { host_com_stub_hit("IDirect3DDevice9::SetPixelShaderConstantF", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_GetPixelShaderConstantF(void) { host_com_stub_hit("IDirect3DDevice9::GetPixelShaderConstantF", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_SetPixelShaderConstantI(void) { host_com_stub_hit("IDirect3DDevice9::SetPixelShaderConstantI", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_GetPixelShaderConstantI(void) { host_com_stub_hit("IDirect3DDevice9::GetPixelShaderConstantI", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_SetPixelShaderConstantB(void) { host_com_stub_hit("IDirect3DDevice9::SetPixelShaderConstantB", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_GetPixelShaderConstantB(void) { host_com_stub_hit("IDirect3DDevice9::GetPixelShaderConstantB", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_DrawRectPatch(void) { host_com_stub_hit("IDirect3DDevice9::DrawRectPatch", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_DrawTriPatch(void) { host_com_stub_hit("IDirect3DDevice9::DrawTriPatch", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DDevice9_DeletePatch(void) { host_com_stub_hit("IDirect3DDevice9::DeletePatch", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DDevice9_CreateQuery(void) { host_com_stub_hit("IDirect3DDevice9::CreateQuery", 2); STDCALL_RET(3, 0x80004001u); }
const HostShim gen_stubs_IDirect3DDevice9[] = {
    {"QueryInterface", stub_IDirect3DDevice9_QueryInterface},
    {"AddRef", stub_IDirect3DDevice9_AddRef},
    {"Release", stub_IDirect3DDevice9_Release},
    {"TestCooperativeLevel", stub_IDirect3DDevice9_TestCooperativeLevel},
    {"GetAvailableTextureMem", stub_IDirect3DDevice9_GetAvailableTextureMem},
    {"EvictManagedResources", stub_IDirect3DDevice9_EvictManagedResources},
    {"GetDirect3D", stub_IDirect3DDevice9_GetDirect3D},
    {"GetDeviceCaps", stub_IDirect3DDevice9_GetDeviceCaps},
    {"GetDisplayMode", stub_IDirect3DDevice9_GetDisplayMode},
    {"GetCreationParameters", stub_IDirect3DDevice9_GetCreationParameters},
    {"SetCursorProperties", stub_IDirect3DDevice9_SetCursorProperties},
    {"SetCursorPosition", stub_IDirect3DDevice9_SetCursorPosition},
    {"ShowCursor", stub_IDirect3DDevice9_ShowCursor},
    {"CreateAdditionalSwapChain", stub_IDirect3DDevice9_CreateAdditionalSwapChain},
    {"GetSwapChain", stub_IDirect3DDevice9_GetSwapChain},
    {"GetNumberOfSwapChains", stub_IDirect3DDevice9_GetNumberOfSwapChains},
    {"Reset", stub_IDirect3DDevice9_Reset},
    {"Present", stub_IDirect3DDevice9_Present},
    {"GetBackBuffer", stub_IDirect3DDevice9_GetBackBuffer},
    {"GetRasterStatus", stub_IDirect3DDevice9_GetRasterStatus},
    {"SetDialogBoxMode", stub_IDirect3DDevice9_SetDialogBoxMode},
    {"SetGammaRamp", stub_IDirect3DDevice9_SetGammaRamp},
    {"GetGammaRamp", stub_IDirect3DDevice9_GetGammaRamp},
    {"CreateTexture", stub_IDirect3DDevice9_CreateTexture},
    {"CreateVolumeTexture", stub_IDirect3DDevice9_CreateVolumeTexture},
    {"CreateCubeTexture", stub_IDirect3DDevice9_CreateCubeTexture},
    {"CreateVertexBuffer", stub_IDirect3DDevice9_CreateVertexBuffer},
    {"CreateIndexBuffer", stub_IDirect3DDevice9_CreateIndexBuffer},
    {"CreateRenderTarget", stub_IDirect3DDevice9_CreateRenderTarget},
    {"CreateDepthStencilSurface", stub_IDirect3DDevice9_CreateDepthStencilSurface},
    {"UpdateSurface", stub_IDirect3DDevice9_UpdateSurface},
    {"UpdateTexture", stub_IDirect3DDevice9_UpdateTexture},
    {"GetRenderTargetData", stub_IDirect3DDevice9_GetRenderTargetData},
    {"GetFrontBufferData", stub_IDirect3DDevice9_GetFrontBufferData},
    {"StretchRect", stub_IDirect3DDevice9_StretchRect},
    {"ColorFill", stub_IDirect3DDevice9_ColorFill},
    {"CreateOffscreenPlainSurface", stub_IDirect3DDevice9_CreateOffscreenPlainSurface},
    {"SetRenderTarget", stub_IDirect3DDevice9_SetRenderTarget},
    {"GetRenderTarget", stub_IDirect3DDevice9_GetRenderTarget},
    {"SetDepthStencilSurface", stub_IDirect3DDevice9_SetDepthStencilSurface},
    {"GetDepthStencilSurface", stub_IDirect3DDevice9_GetDepthStencilSurface},
    {"BeginScene", stub_IDirect3DDevice9_BeginScene},
    {"EndScene", stub_IDirect3DDevice9_EndScene},
    {"Clear", stub_IDirect3DDevice9_Clear},
    {"SetTransform", stub_IDirect3DDevice9_SetTransform},
    {"GetTransform", stub_IDirect3DDevice9_GetTransform},
    {"MultiplyTransform", stub_IDirect3DDevice9_MultiplyTransform},
    {"SetViewport", stub_IDirect3DDevice9_SetViewport},
    {"GetViewport", stub_IDirect3DDevice9_GetViewport},
    {"SetMaterial", stub_IDirect3DDevice9_SetMaterial},
    {"GetMaterial", stub_IDirect3DDevice9_GetMaterial},
    {"SetLight", stub_IDirect3DDevice9_SetLight},
    {"GetLight", stub_IDirect3DDevice9_GetLight},
    {"LightEnable", stub_IDirect3DDevice9_LightEnable},
    {"GetLightEnable", stub_IDirect3DDevice9_GetLightEnable},
    {"SetClipPlane", stub_IDirect3DDevice9_SetClipPlane},
    {"GetClipPlane", stub_IDirect3DDevice9_GetClipPlane},
    {"SetRenderState", stub_IDirect3DDevice9_SetRenderState},
    {"GetRenderState", stub_IDirect3DDevice9_GetRenderState},
    {"CreateStateBlock", stub_IDirect3DDevice9_CreateStateBlock},
    {"BeginStateBlock", stub_IDirect3DDevice9_BeginStateBlock},
    {"EndStateBlock", stub_IDirect3DDevice9_EndStateBlock},
    {"SetClipStatus", stub_IDirect3DDevice9_SetClipStatus},
    {"GetClipStatus", stub_IDirect3DDevice9_GetClipStatus},
    {"GetTexture", stub_IDirect3DDevice9_GetTexture},
    {"SetTexture", stub_IDirect3DDevice9_SetTexture},
    {"GetTextureStageState", stub_IDirect3DDevice9_GetTextureStageState},
    {"SetTextureStageState", stub_IDirect3DDevice9_SetTextureStageState},
    {"GetSamplerState", stub_IDirect3DDevice9_GetSamplerState},
    {"SetSamplerState", stub_IDirect3DDevice9_SetSamplerState},
    {"ValidateDevice", stub_IDirect3DDevice9_ValidateDevice},
    {"SetPaletteEntries", stub_IDirect3DDevice9_SetPaletteEntries},
    {"GetPaletteEntries", stub_IDirect3DDevice9_GetPaletteEntries},
    {"SetCurrentTexturePalette", stub_IDirect3DDevice9_SetCurrentTexturePalette},
    {"GetCurrentTexturePalette", stub_IDirect3DDevice9_GetCurrentTexturePalette},
    {"SetScissorRect", stub_IDirect3DDevice9_SetScissorRect},
    {"GetScissorRect", stub_IDirect3DDevice9_GetScissorRect},
    {"SetSoftwareVertexProcessing", stub_IDirect3DDevice9_SetSoftwareVertexProcessing},
    {"GetSoftwareVertexProcessing", stub_IDirect3DDevice9_GetSoftwareVertexProcessing},
    {"SetNPatchMode", stub_IDirect3DDevice9_SetNPatchMode},
    {"GetNPatchMode", stub_IDirect3DDevice9_GetNPatchMode},
    {"DrawPrimitive", stub_IDirect3DDevice9_DrawPrimitive},
    {"DrawIndexedPrimitive", stub_IDirect3DDevice9_DrawIndexedPrimitive},
    {"DrawPrimitiveUP", stub_IDirect3DDevice9_DrawPrimitiveUP},
    {"DrawIndexedPrimitiveUP", stub_IDirect3DDevice9_DrawIndexedPrimitiveUP},
    {"ProcessVertices", stub_IDirect3DDevice9_ProcessVertices},
    {"CreateVertexDeclaration", stub_IDirect3DDevice9_CreateVertexDeclaration},
    {"SetVertexDeclaration", stub_IDirect3DDevice9_SetVertexDeclaration},
    {"GetVertexDeclaration", stub_IDirect3DDevice9_GetVertexDeclaration},
    {"SetFVF", stub_IDirect3DDevice9_SetFVF},
    {"GetFVF", stub_IDirect3DDevice9_GetFVF},
    {"CreateVertexShader", stub_IDirect3DDevice9_CreateVertexShader},
    {"SetVertexShader", stub_IDirect3DDevice9_SetVertexShader},
    {"GetVertexShader", stub_IDirect3DDevice9_GetVertexShader},
    {"SetVertexShaderConstantF", stub_IDirect3DDevice9_SetVertexShaderConstantF},
    {"GetVertexShaderConstantF", stub_IDirect3DDevice9_GetVertexShaderConstantF},
    {"SetVertexShaderConstantI", stub_IDirect3DDevice9_SetVertexShaderConstantI},
    {"GetVertexShaderConstantI", stub_IDirect3DDevice9_GetVertexShaderConstantI},
    {"SetVertexShaderConstantB", stub_IDirect3DDevice9_SetVertexShaderConstantB},
    {"GetVertexShaderConstantB", stub_IDirect3DDevice9_GetVertexShaderConstantB},
    {"SetStreamSource", stub_IDirect3DDevice9_SetStreamSource},
    {"GetStreamSource", stub_IDirect3DDevice9_GetStreamSource},
    {"SetStreamSourceFreq", stub_IDirect3DDevice9_SetStreamSourceFreq},
    {"GetStreamSourceFreq", stub_IDirect3DDevice9_GetStreamSourceFreq},
    {"SetIndices", stub_IDirect3DDevice9_SetIndices},
    {"GetIndices", stub_IDirect3DDevice9_GetIndices},
    {"CreatePixelShader", stub_IDirect3DDevice9_CreatePixelShader},
    {"SetPixelShader", stub_IDirect3DDevice9_SetPixelShader},
    {"GetPixelShader", stub_IDirect3DDevice9_GetPixelShader},
    {"SetPixelShaderConstantF", stub_IDirect3DDevice9_SetPixelShaderConstantF},
    {"GetPixelShaderConstantF", stub_IDirect3DDevice9_GetPixelShaderConstantF},
    {"SetPixelShaderConstantI", stub_IDirect3DDevice9_SetPixelShaderConstantI},
    {"GetPixelShaderConstantI", stub_IDirect3DDevice9_GetPixelShaderConstantI},
    {"SetPixelShaderConstantB", stub_IDirect3DDevice9_SetPixelShaderConstantB},
    {"GetPixelShaderConstantB", stub_IDirect3DDevice9_GetPixelShaderConstantB},
    {"DrawRectPatch", stub_IDirect3DDevice9_DrawRectPatch},
    {"DrawTriPatch", stub_IDirect3DDevice9_DrawTriPatch},
    {"DeletePatch", stub_IDirect3DDevice9_DeletePatch},
    {"CreateQuery", stub_IDirect3DDevice9_CreateQuery},
};
const int gen_stubs_IDirect3DDevice9_count = 119;
const int gen_stubs_IDirect3DDevice9_nargs[] = {2, 0, 0, 0, 0, 0, 1, 1, 2, 1, 3, 3, 1, 2, 2, 0, 1, 4, 4, 2, 1, 3, 2, 8, 9, 7, 6, 6, 8, 8, 4, 2, 2, 2, 5, 3, 6, 2, 2, 1, 1, 0, 0, 6, 2, 2, 2, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 0, 1, 1, 1, 2, 2, 3, 3, 3, 3, 1, 2, 2, 1, 1, 1, 1, 1, 0, 1, 0, 3, 6, 4, 8, 6, 2, 1, 1, 1, 1, 2, 1, 1, 3, 3, 3, 3, 3, 3, 4, 4, 2, 2, 1, 1, 2, 1, 1, 3, 3, 3, 3, 3, 3, 3, 3, 1, 2};

static void stub_IDirect3DTexture9_QueryInterface(void) { host_com_stub_hit("IDirect3DTexture9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DTexture9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DTexture9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DTexture9_GetDevice(void) { host_com_stub_hit("IDirect3DTexture9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DTexture9_SetPrivateData(void) { host_com_stub_hit("IDirect3DTexture9::SetPrivateData", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DTexture9_GetPrivateData(void) { host_com_stub_hit("IDirect3DTexture9::GetPrivateData", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DTexture9_FreePrivateData(void) { host_com_stub_hit("IDirect3DTexture9::FreePrivateData", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DTexture9_SetPriority(void) { host_com_stub_hit("IDirect3DTexture9::SetPriority", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DTexture9_GetPriority(void) { host_com_stub_hit("IDirect3DTexture9::GetPriority", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DTexture9_PreLoad(void) { host_com_stub_hit("IDirect3DTexture9::PreLoad", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DTexture9_GetType(void) { host_com_stub_hit("IDirect3DTexture9::GetType", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DTexture9_SetLOD(void) { host_com_stub_hit("IDirect3DTexture9::SetLOD", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DTexture9_GetLOD(void) { host_com_stub_hit("IDirect3DTexture9::GetLOD", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DTexture9_GetLevelCount(void) { host_com_stub_hit("IDirect3DTexture9::GetLevelCount", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DTexture9_SetAutoGenFilterType(void) { host_com_stub_hit("IDirect3DTexture9::SetAutoGenFilterType", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DTexture9_GetAutoGenFilterType(void) { host_com_stub_hit("IDirect3DTexture9::GetAutoGenFilterType", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DTexture9_GenerateMipSubLevels(void) { host_com_stub_hit("IDirect3DTexture9::GenerateMipSubLevels", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DTexture9_GetLevelDesc(void) { host_com_stub_hit("IDirect3DTexture9::GetLevelDesc", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DTexture9_GetSurfaceLevel(void) { host_com_stub_hit("IDirect3DTexture9::GetSurfaceLevel", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DTexture9_LockRect(void) { host_com_stub_hit("IDirect3DTexture9::LockRect", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DTexture9_UnlockRect(void) { host_com_stub_hit("IDirect3DTexture9::UnlockRect", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DTexture9_AddDirtyRect(void) { host_com_stub_hit("IDirect3DTexture9::AddDirtyRect", 1); STDCALL_RET(2, 0x80004001u); }
const HostShim gen_stubs_IDirect3DTexture9[] = {
    {"QueryInterface", stub_IDirect3DTexture9_QueryInterface},
    {"AddRef", stub_IDirect3DTexture9_AddRef},
    {"Release", stub_IDirect3DTexture9_Release},
    {"GetDevice", stub_IDirect3DTexture9_GetDevice},
    {"SetPrivateData", stub_IDirect3DTexture9_SetPrivateData},
    {"GetPrivateData", stub_IDirect3DTexture9_GetPrivateData},
    {"FreePrivateData", stub_IDirect3DTexture9_FreePrivateData},
    {"SetPriority", stub_IDirect3DTexture9_SetPriority},
    {"GetPriority", stub_IDirect3DTexture9_GetPriority},
    {"PreLoad", stub_IDirect3DTexture9_PreLoad},
    {"GetType", stub_IDirect3DTexture9_GetType},
    {"SetLOD", stub_IDirect3DTexture9_SetLOD},
    {"GetLOD", stub_IDirect3DTexture9_GetLOD},
    {"GetLevelCount", stub_IDirect3DTexture9_GetLevelCount},
    {"SetAutoGenFilterType", stub_IDirect3DTexture9_SetAutoGenFilterType},
    {"GetAutoGenFilterType", stub_IDirect3DTexture9_GetAutoGenFilterType},
    {"GenerateMipSubLevels", stub_IDirect3DTexture9_GenerateMipSubLevels},
    {"GetLevelDesc", stub_IDirect3DTexture9_GetLevelDesc},
    {"GetSurfaceLevel", stub_IDirect3DTexture9_GetSurfaceLevel},
    {"LockRect", stub_IDirect3DTexture9_LockRect},
    {"UnlockRect", stub_IDirect3DTexture9_UnlockRect},
    {"AddDirtyRect", stub_IDirect3DTexture9_AddDirtyRect},
};
const int gen_stubs_IDirect3DTexture9_count = 22;
const int gen_stubs_IDirect3DTexture9_nargs[] = {2, 0, 0, 1, 4, 3, 1, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 2, 2, 4, 1, 1};

static void stub_IDirect3DCubeTexture9_QueryInterface(void) { host_com_stub_hit("IDirect3DCubeTexture9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DCubeTexture9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DCubeTexture9_GetDevice(void) { host_com_stub_hit("IDirect3DCubeTexture9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_SetPrivateData(void) { host_com_stub_hit("IDirect3DCubeTexture9::SetPrivateData", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_GetPrivateData(void) { host_com_stub_hit("IDirect3DCubeTexture9::GetPrivateData", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_FreePrivateData(void) { host_com_stub_hit("IDirect3DCubeTexture9::FreePrivateData", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_SetPriority(void) { host_com_stub_hit("IDirect3DCubeTexture9::SetPriority", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_GetPriority(void) { host_com_stub_hit("IDirect3DCubeTexture9::GetPriority", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_PreLoad(void) { host_com_stub_hit("IDirect3DCubeTexture9::PreLoad", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_GetType(void) { host_com_stub_hit("IDirect3DCubeTexture9::GetType", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_SetLOD(void) { host_com_stub_hit("IDirect3DCubeTexture9::SetLOD", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_GetLOD(void) { host_com_stub_hit("IDirect3DCubeTexture9::GetLOD", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_GetLevelCount(void) { host_com_stub_hit("IDirect3DCubeTexture9::GetLevelCount", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_SetAutoGenFilterType(void) { host_com_stub_hit("IDirect3DCubeTexture9::SetAutoGenFilterType", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_GetAutoGenFilterType(void) { host_com_stub_hit("IDirect3DCubeTexture9::GetAutoGenFilterType", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_GenerateMipSubLevels(void) { host_com_stub_hit("IDirect3DCubeTexture9::GenerateMipSubLevels", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_GetLevelDesc(void) { host_com_stub_hit("IDirect3DCubeTexture9::GetLevelDesc", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_GetCubeMapSurface(void) { host_com_stub_hit("IDirect3DCubeTexture9::GetCubeMapSurface", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_LockRect(void) { host_com_stub_hit("IDirect3DCubeTexture9::LockRect", 5); STDCALL_RET(6, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_UnlockRect(void) { host_com_stub_hit("IDirect3DCubeTexture9::UnlockRect", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DCubeTexture9_AddDirtyRect(void) { host_com_stub_hit("IDirect3DCubeTexture9::AddDirtyRect", 2); STDCALL_RET(3, 0x80004001u); }
const HostShim gen_stubs_IDirect3DCubeTexture9[] = {
    {"QueryInterface", stub_IDirect3DCubeTexture9_QueryInterface},
    {"AddRef", stub_IDirect3DCubeTexture9_AddRef},
    {"Release", stub_IDirect3DCubeTexture9_Release},
    {"GetDevice", stub_IDirect3DCubeTexture9_GetDevice},
    {"SetPrivateData", stub_IDirect3DCubeTexture9_SetPrivateData},
    {"GetPrivateData", stub_IDirect3DCubeTexture9_GetPrivateData},
    {"FreePrivateData", stub_IDirect3DCubeTexture9_FreePrivateData},
    {"SetPriority", stub_IDirect3DCubeTexture9_SetPriority},
    {"GetPriority", stub_IDirect3DCubeTexture9_GetPriority},
    {"PreLoad", stub_IDirect3DCubeTexture9_PreLoad},
    {"GetType", stub_IDirect3DCubeTexture9_GetType},
    {"SetLOD", stub_IDirect3DCubeTexture9_SetLOD},
    {"GetLOD", stub_IDirect3DCubeTexture9_GetLOD},
    {"GetLevelCount", stub_IDirect3DCubeTexture9_GetLevelCount},
    {"SetAutoGenFilterType", stub_IDirect3DCubeTexture9_SetAutoGenFilterType},
    {"GetAutoGenFilterType", stub_IDirect3DCubeTexture9_GetAutoGenFilterType},
    {"GenerateMipSubLevels", stub_IDirect3DCubeTexture9_GenerateMipSubLevels},
    {"GetLevelDesc", stub_IDirect3DCubeTexture9_GetLevelDesc},
    {"GetCubeMapSurface", stub_IDirect3DCubeTexture9_GetCubeMapSurface},
    {"LockRect", stub_IDirect3DCubeTexture9_LockRect},
    {"UnlockRect", stub_IDirect3DCubeTexture9_UnlockRect},
    {"AddDirtyRect", stub_IDirect3DCubeTexture9_AddDirtyRect},
};
const int gen_stubs_IDirect3DCubeTexture9_count = 22;
const int gen_stubs_IDirect3DCubeTexture9_nargs[] = {2, 0, 0, 1, 4, 3, 1, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 2, 3, 5, 2, 2};

static void stub_IDirect3DVolumeTexture9_QueryInterface(void) { host_com_stub_hit("IDirect3DVolumeTexture9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DVolumeTexture9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DVolumeTexture9_GetDevice(void) { host_com_stub_hit("IDirect3DVolumeTexture9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_SetPrivateData(void) { host_com_stub_hit("IDirect3DVolumeTexture9::SetPrivateData", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_GetPrivateData(void) { host_com_stub_hit("IDirect3DVolumeTexture9::GetPrivateData", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_FreePrivateData(void) { host_com_stub_hit("IDirect3DVolumeTexture9::FreePrivateData", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_SetPriority(void) { host_com_stub_hit("IDirect3DVolumeTexture9::SetPriority", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_GetPriority(void) { host_com_stub_hit("IDirect3DVolumeTexture9::GetPriority", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_PreLoad(void) { host_com_stub_hit("IDirect3DVolumeTexture9::PreLoad", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_GetType(void) { host_com_stub_hit("IDirect3DVolumeTexture9::GetType", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_SetLOD(void) { host_com_stub_hit("IDirect3DVolumeTexture9::SetLOD", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_GetLOD(void) { host_com_stub_hit("IDirect3DVolumeTexture9::GetLOD", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_GetLevelCount(void) { host_com_stub_hit("IDirect3DVolumeTexture9::GetLevelCount", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_SetAutoGenFilterType(void) { host_com_stub_hit("IDirect3DVolumeTexture9::SetAutoGenFilterType", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_GetAutoGenFilterType(void) { host_com_stub_hit("IDirect3DVolumeTexture9::GetAutoGenFilterType", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_GenerateMipSubLevels(void) { host_com_stub_hit("IDirect3DVolumeTexture9::GenerateMipSubLevels", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_GetLevelDesc(void) { host_com_stub_hit("IDirect3DVolumeTexture9::GetLevelDesc", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_GetVolumeLevel(void) { host_com_stub_hit("IDirect3DVolumeTexture9::GetVolumeLevel", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_LockBox(void) { host_com_stub_hit("IDirect3DVolumeTexture9::LockBox", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_UnlockBox(void) { host_com_stub_hit("IDirect3DVolumeTexture9::UnlockBox", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVolumeTexture9_AddDirtyBox(void) { host_com_stub_hit("IDirect3DVolumeTexture9::AddDirtyBox", 1); STDCALL_RET(2, 0x80004001u); }
const HostShim gen_stubs_IDirect3DVolumeTexture9[] = {
    {"QueryInterface", stub_IDirect3DVolumeTexture9_QueryInterface},
    {"AddRef", stub_IDirect3DVolumeTexture9_AddRef},
    {"Release", stub_IDirect3DVolumeTexture9_Release},
    {"GetDevice", stub_IDirect3DVolumeTexture9_GetDevice},
    {"SetPrivateData", stub_IDirect3DVolumeTexture9_SetPrivateData},
    {"GetPrivateData", stub_IDirect3DVolumeTexture9_GetPrivateData},
    {"FreePrivateData", stub_IDirect3DVolumeTexture9_FreePrivateData},
    {"SetPriority", stub_IDirect3DVolumeTexture9_SetPriority},
    {"GetPriority", stub_IDirect3DVolumeTexture9_GetPriority},
    {"PreLoad", stub_IDirect3DVolumeTexture9_PreLoad},
    {"GetType", stub_IDirect3DVolumeTexture9_GetType},
    {"SetLOD", stub_IDirect3DVolumeTexture9_SetLOD},
    {"GetLOD", stub_IDirect3DVolumeTexture9_GetLOD},
    {"GetLevelCount", stub_IDirect3DVolumeTexture9_GetLevelCount},
    {"SetAutoGenFilterType", stub_IDirect3DVolumeTexture9_SetAutoGenFilterType},
    {"GetAutoGenFilterType", stub_IDirect3DVolumeTexture9_GetAutoGenFilterType},
    {"GenerateMipSubLevels", stub_IDirect3DVolumeTexture9_GenerateMipSubLevels},
    {"GetLevelDesc", stub_IDirect3DVolumeTexture9_GetLevelDesc},
    {"GetVolumeLevel", stub_IDirect3DVolumeTexture9_GetVolumeLevel},
    {"LockBox", stub_IDirect3DVolumeTexture9_LockBox},
    {"UnlockBox", stub_IDirect3DVolumeTexture9_UnlockBox},
    {"AddDirtyBox", stub_IDirect3DVolumeTexture9_AddDirtyBox},
};
const int gen_stubs_IDirect3DVolumeTexture9_count = 22;
const int gen_stubs_IDirect3DVolumeTexture9_nargs[] = {2, 0, 0, 1, 4, 3, 1, 1, 0, 0, 0, 1, 0, 0, 1, 0, 0, 2, 2, 4, 1, 1};

static void stub_IDirect3DSurface9_QueryInterface(void) { host_com_stub_hit("IDirect3DSurface9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DSurface9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DSurface9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DSurface9_GetDevice(void) { host_com_stub_hit("IDirect3DSurface9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DSurface9_SetPrivateData(void) { host_com_stub_hit("IDirect3DSurface9::SetPrivateData", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DSurface9_GetPrivateData(void) { host_com_stub_hit("IDirect3DSurface9::GetPrivateData", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DSurface9_FreePrivateData(void) { host_com_stub_hit("IDirect3DSurface9::FreePrivateData", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DSurface9_SetPriority(void) { host_com_stub_hit("IDirect3DSurface9::SetPriority", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DSurface9_GetPriority(void) { host_com_stub_hit("IDirect3DSurface9::GetPriority", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DSurface9_PreLoad(void) { host_com_stub_hit("IDirect3DSurface9::PreLoad", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DSurface9_GetType(void) { host_com_stub_hit("IDirect3DSurface9::GetType", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DSurface9_GetContainer(void) { host_com_stub_hit("IDirect3DSurface9::GetContainer", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DSurface9_GetDesc(void) { host_com_stub_hit("IDirect3DSurface9::GetDesc", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DSurface9_LockRect(void) { host_com_stub_hit("IDirect3DSurface9::LockRect", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DSurface9_UnlockRect(void) { host_com_stub_hit("IDirect3DSurface9::UnlockRect", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DSurface9_GetDC(void) { host_com_stub_hit("IDirect3DSurface9::GetDC", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DSurface9_ReleaseDC(void) { host_com_stub_hit("IDirect3DSurface9::ReleaseDC", 1); STDCALL_RET(2, 0x80004001u); }
const HostShim gen_stubs_IDirect3DSurface9[] = {
    {"QueryInterface", stub_IDirect3DSurface9_QueryInterface},
    {"AddRef", stub_IDirect3DSurface9_AddRef},
    {"Release", stub_IDirect3DSurface9_Release},
    {"GetDevice", stub_IDirect3DSurface9_GetDevice},
    {"SetPrivateData", stub_IDirect3DSurface9_SetPrivateData},
    {"GetPrivateData", stub_IDirect3DSurface9_GetPrivateData},
    {"FreePrivateData", stub_IDirect3DSurface9_FreePrivateData},
    {"SetPriority", stub_IDirect3DSurface9_SetPriority},
    {"GetPriority", stub_IDirect3DSurface9_GetPriority},
    {"PreLoad", stub_IDirect3DSurface9_PreLoad},
    {"GetType", stub_IDirect3DSurface9_GetType},
    {"GetContainer", stub_IDirect3DSurface9_GetContainer},
    {"GetDesc", stub_IDirect3DSurface9_GetDesc},
    {"LockRect", stub_IDirect3DSurface9_LockRect},
    {"UnlockRect", stub_IDirect3DSurface9_UnlockRect},
    {"GetDC", stub_IDirect3DSurface9_GetDC},
    {"ReleaseDC", stub_IDirect3DSurface9_ReleaseDC},
};
const int gen_stubs_IDirect3DSurface9_count = 17;
const int gen_stubs_IDirect3DSurface9_nargs[] = {2, 0, 0, 1, 4, 3, 1, 1, 0, 0, 0, 2, 1, 3, 0, 1, 1};

static void stub_IDirect3DVolume9_QueryInterface(void) { host_com_stub_hit("IDirect3DVolume9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DVolume9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DVolume9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DVolume9_GetDevice(void) { host_com_stub_hit("IDirect3DVolume9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVolume9_SetPrivateData(void) { host_com_stub_hit("IDirect3DVolume9::SetPrivateData", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DVolume9_GetPrivateData(void) { host_com_stub_hit("IDirect3DVolume9::GetPrivateData", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DVolume9_FreePrivateData(void) { host_com_stub_hit("IDirect3DVolume9::FreePrivateData", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVolume9_GetContainer(void) { host_com_stub_hit("IDirect3DVolume9::GetContainer", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DVolume9_GetDesc(void) { host_com_stub_hit("IDirect3DVolume9::GetDesc", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVolume9_LockBox(void) { host_com_stub_hit("IDirect3DVolume9::LockBox", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DVolume9_UnlockBox(void) { host_com_stub_hit("IDirect3DVolume9::UnlockBox", 0); STDCALL_RET(1, 0x80004001u); }
const HostShim gen_stubs_IDirect3DVolume9[] = {
    {"QueryInterface", stub_IDirect3DVolume9_QueryInterface},
    {"AddRef", stub_IDirect3DVolume9_AddRef},
    {"Release", stub_IDirect3DVolume9_Release},
    {"GetDevice", stub_IDirect3DVolume9_GetDevice},
    {"SetPrivateData", stub_IDirect3DVolume9_SetPrivateData},
    {"GetPrivateData", stub_IDirect3DVolume9_GetPrivateData},
    {"FreePrivateData", stub_IDirect3DVolume9_FreePrivateData},
    {"GetContainer", stub_IDirect3DVolume9_GetContainer},
    {"GetDesc", stub_IDirect3DVolume9_GetDesc},
    {"LockBox", stub_IDirect3DVolume9_LockBox},
    {"UnlockBox", stub_IDirect3DVolume9_UnlockBox},
};
const int gen_stubs_IDirect3DVolume9_count = 11;
const int gen_stubs_IDirect3DVolume9_nargs[] = {2, 0, 0, 1, 4, 3, 1, 2, 1, 3, 0};

static void stub_IDirect3DVertexBuffer9_QueryInterface(void) { host_com_stub_hit("IDirect3DVertexBuffer9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DVertexBuffer9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DVertexBuffer9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DVertexBuffer9_GetDevice(void) { host_com_stub_hit("IDirect3DVertexBuffer9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVertexBuffer9_SetPrivateData(void) { host_com_stub_hit("IDirect3DVertexBuffer9::SetPrivateData", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DVertexBuffer9_GetPrivateData(void) { host_com_stub_hit("IDirect3DVertexBuffer9::GetPrivateData", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DVertexBuffer9_FreePrivateData(void) { host_com_stub_hit("IDirect3DVertexBuffer9::FreePrivateData", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVertexBuffer9_SetPriority(void) { host_com_stub_hit("IDirect3DVertexBuffer9::SetPriority", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVertexBuffer9_GetPriority(void) { host_com_stub_hit("IDirect3DVertexBuffer9::GetPriority", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DVertexBuffer9_PreLoad(void) { host_com_stub_hit("IDirect3DVertexBuffer9::PreLoad", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DVertexBuffer9_GetType(void) { host_com_stub_hit("IDirect3DVertexBuffer9::GetType", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DVertexBuffer9_Lock(void) { host_com_stub_hit("IDirect3DVertexBuffer9::Lock", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DVertexBuffer9_Unlock(void) { host_com_stub_hit("IDirect3DVertexBuffer9::Unlock", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DVertexBuffer9_GetDesc(void) { host_com_stub_hit("IDirect3DVertexBuffer9::GetDesc", 1); STDCALL_RET(2, 0x80004001u); }
const HostShim gen_stubs_IDirect3DVertexBuffer9[] = {
    {"QueryInterface", stub_IDirect3DVertexBuffer9_QueryInterface},
    {"AddRef", stub_IDirect3DVertexBuffer9_AddRef},
    {"Release", stub_IDirect3DVertexBuffer9_Release},
    {"GetDevice", stub_IDirect3DVertexBuffer9_GetDevice},
    {"SetPrivateData", stub_IDirect3DVertexBuffer9_SetPrivateData},
    {"GetPrivateData", stub_IDirect3DVertexBuffer9_GetPrivateData},
    {"FreePrivateData", stub_IDirect3DVertexBuffer9_FreePrivateData},
    {"SetPriority", stub_IDirect3DVertexBuffer9_SetPriority},
    {"GetPriority", stub_IDirect3DVertexBuffer9_GetPriority},
    {"PreLoad", stub_IDirect3DVertexBuffer9_PreLoad},
    {"GetType", stub_IDirect3DVertexBuffer9_GetType},
    {"Lock", stub_IDirect3DVertexBuffer9_Lock},
    {"Unlock", stub_IDirect3DVertexBuffer9_Unlock},
    {"GetDesc", stub_IDirect3DVertexBuffer9_GetDesc},
};
const int gen_stubs_IDirect3DVertexBuffer9_count = 14;
const int gen_stubs_IDirect3DVertexBuffer9_nargs[] = {2, 0, 0, 1, 4, 3, 1, 1, 0, 0, 0, 4, 0, 1};

static void stub_IDirect3DIndexBuffer9_QueryInterface(void) { host_com_stub_hit("IDirect3DIndexBuffer9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DIndexBuffer9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DIndexBuffer9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DIndexBuffer9_GetDevice(void) { host_com_stub_hit("IDirect3DIndexBuffer9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DIndexBuffer9_SetPrivateData(void) { host_com_stub_hit("IDirect3DIndexBuffer9::SetPrivateData", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DIndexBuffer9_GetPrivateData(void) { host_com_stub_hit("IDirect3DIndexBuffer9::GetPrivateData", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DIndexBuffer9_FreePrivateData(void) { host_com_stub_hit("IDirect3DIndexBuffer9::FreePrivateData", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DIndexBuffer9_SetPriority(void) { host_com_stub_hit("IDirect3DIndexBuffer9::SetPriority", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DIndexBuffer9_GetPriority(void) { host_com_stub_hit("IDirect3DIndexBuffer9::GetPriority", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DIndexBuffer9_PreLoad(void) { host_com_stub_hit("IDirect3DIndexBuffer9::PreLoad", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DIndexBuffer9_GetType(void) { host_com_stub_hit("IDirect3DIndexBuffer9::GetType", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DIndexBuffer9_Lock(void) { host_com_stub_hit("IDirect3DIndexBuffer9::Lock", 4); STDCALL_RET(5, 0x80004001u); }
static void stub_IDirect3DIndexBuffer9_Unlock(void) { host_com_stub_hit("IDirect3DIndexBuffer9::Unlock", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DIndexBuffer9_GetDesc(void) { host_com_stub_hit("IDirect3DIndexBuffer9::GetDesc", 1); STDCALL_RET(2, 0x80004001u); }
const HostShim gen_stubs_IDirect3DIndexBuffer9[] = {
    {"QueryInterface", stub_IDirect3DIndexBuffer9_QueryInterface},
    {"AddRef", stub_IDirect3DIndexBuffer9_AddRef},
    {"Release", stub_IDirect3DIndexBuffer9_Release},
    {"GetDevice", stub_IDirect3DIndexBuffer9_GetDevice},
    {"SetPrivateData", stub_IDirect3DIndexBuffer9_SetPrivateData},
    {"GetPrivateData", stub_IDirect3DIndexBuffer9_GetPrivateData},
    {"FreePrivateData", stub_IDirect3DIndexBuffer9_FreePrivateData},
    {"SetPriority", stub_IDirect3DIndexBuffer9_SetPriority},
    {"GetPriority", stub_IDirect3DIndexBuffer9_GetPriority},
    {"PreLoad", stub_IDirect3DIndexBuffer9_PreLoad},
    {"GetType", stub_IDirect3DIndexBuffer9_GetType},
    {"Lock", stub_IDirect3DIndexBuffer9_Lock},
    {"Unlock", stub_IDirect3DIndexBuffer9_Unlock},
    {"GetDesc", stub_IDirect3DIndexBuffer9_GetDesc},
};
const int gen_stubs_IDirect3DIndexBuffer9_count = 14;
const int gen_stubs_IDirect3DIndexBuffer9_nargs[] = {2, 0, 0, 1, 4, 3, 1, 1, 0, 0, 0, 4, 0, 1};

static void stub_IDirect3DSwapChain9_QueryInterface(void) { host_com_stub_hit("IDirect3DSwapChain9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DSwapChain9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DSwapChain9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DSwapChain9_Present(void) { host_com_stub_hit("IDirect3DSwapChain9::Present", 5); STDCALL_RET(6, 0x80004001u); }
static void stub_IDirect3DSwapChain9_GetFrontBufferData(void) { host_com_stub_hit("IDirect3DSwapChain9::GetFrontBufferData", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DSwapChain9_GetBackBuffer(void) { host_com_stub_hit("IDirect3DSwapChain9::GetBackBuffer", 3); STDCALL_RET(4, 0x80004001u); }
static void stub_IDirect3DSwapChain9_GetRasterStatus(void) { host_com_stub_hit("IDirect3DSwapChain9::GetRasterStatus", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DSwapChain9_GetDisplayMode(void) { host_com_stub_hit("IDirect3DSwapChain9::GetDisplayMode", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DSwapChain9_GetDevice(void) { host_com_stub_hit("IDirect3DSwapChain9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DSwapChain9_GetPresentParameters(void) { host_com_stub_hit("IDirect3DSwapChain9::GetPresentParameters", 1); STDCALL_RET(2, 0x80004001u); }
const HostShim gen_stubs_IDirect3DSwapChain9[] = {
    {"QueryInterface", stub_IDirect3DSwapChain9_QueryInterface},
    {"AddRef", stub_IDirect3DSwapChain9_AddRef},
    {"Release", stub_IDirect3DSwapChain9_Release},
    {"Present", stub_IDirect3DSwapChain9_Present},
    {"GetFrontBufferData", stub_IDirect3DSwapChain9_GetFrontBufferData},
    {"GetBackBuffer", stub_IDirect3DSwapChain9_GetBackBuffer},
    {"GetRasterStatus", stub_IDirect3DSwapChain9_GetRasterStatus},
    {"GetDisplayMode", stub_IDirect3DSwapChain9_GetDisplayMode},
    {"GetDevice", stub_IDirect3DSwapChain9_GetDevice},
    {"GetPresentParameters", stub_IDirect3DSwapChain9_GetPresentParameters},
};
const int gen_stubs_IDirect3DSwapChain9_count = 10;
const int gen_stubs_IDirect3DSwapChain9_nargs[] = {2, 0, 0, 5, 1, 3, 1, 1, 1, 1};

static void stub_IDirect3DVertexShader9_QueryInterface(void) { host_com_stub_hit("IDirect3DVertexShader9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DVertexShader9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DVertexShader9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DVertexShader9_GetDevice(void) { host_com_stub_hit("IDirect3DVertexShader9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVertexShader9_GetFunction(void) { host_com_stub_hit("IDirect3DVertexShader9::GetFunction", 2); STDCALL_RET(3, 0x80004001u); }
const HostShim gen_stubs_IDirect3DVertexShader9[] = {
    {"QueryInterface", stub_IDirect3DVertexShader9_QueryInterface},
    {"AddRef", stub_IDirect3DVertexShader9_AddRef},
    {"Release", stub_IDirect3DVertexShader9_Release},
    {"GetDevice", stub_IDirect3DVertexShader9_GetDevice},
    {"GetFunction", stub_IDirect3DVertexShader9_GetFunction},
};
const int gen_stubs_IDirect3DVertexShader9_count = 5;
const int gen_stubs_IDirect3DVertexShader9_nargs[] = {2, 0, 0, 1, 2};

static void stub_IDirect3DPixelShader9_QueryInterface(void) { host_com_stub_hit("IDirect3DPixelShader9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DPixelShader9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DPixelShader9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DPixelShader9_GetDevice(void) { host_com_stub_hit("IDirect3DPixelShader9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DPixelShader9_GetFunction(void) { host_com_stub_hit("IDirect3DPixelShader9::GetFunction", 2); STDCALL_RET(3, 0x80004001u); }
const HostShim gen_stubs_IDirect3DPixelShader9[] = {
    {"QueryInterface", stub_IDirect3DPixelShader9_QueryInterface},
    {"AddRef", stub_IDirect3DPixelShader9_AddRef},
    {"Release", stub_IDirect3DPixelShader9_Release},
    {"GetDevice", stub_IDirect3DPixelShader9_GetDevice},
    {"GetFunction", stub_IDirect3DPixelShader9_GetFunction},
};
const int gen_stubs_IDirect3DPixelShader9_count = 5;
const int gen_stubs_IDirect3DPixelShader9_nargs[] = {2, 0, 0, 1, 2};

static void stub_IDirect3DVertexDeclaration9_QueryInterface(void) { host_com_stub_hit("IDirect3DVertexDeclaration9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DVertexDeclaration9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DVertexDeclaration9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DVertexDeclaration9_GetDevice(void) { host_com_stub_hit("IDirect3DVertexDeclaration9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DVertexDeclaration9_GetDeclaration(void) { host_com_stub_hit("IDirect3DVertexDeclaration9::GetDeclaration", 2); STDCALL_RET(3, 0x80004001u); }
const HostShim gen_stubs_IDirect3DVertexDeclaration9[] = {
    {"QueryInterface", stub_IDirect3DVertexDeclaration9_QueryInterface},
    {"AddRef", stub_IDirect3DVertexDeclaration9_AddRef},
    {"Release", stub_IDirect3DVertexDeclaration9_Release},
    {"GetDevice", stub_IDirect3DVertexDeclaration9_GetDevice},
    {"GetDeclaration", stub_IDirect3DVertexDeclaration9_GetDeclaration},
};
const int gen_stubs_IDirect3DVertexDeclaration9_count = 5;
const int gen_stubs_IDirect3DVertexDeclaration9_nargs[] = {2, 0, 0, 1, 2};

static void stub_IDirect3DStateBlock9_QueryInterface(void) { host_com_stub_hit("IDirect3DStateBlock9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DStateBlock9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DStateBlock9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DStateBlock9_GetDevice(void) { host_com_stub_hit("IDirect3DStateBlock9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DStateBlock9_Capture(void) { host_com_stub_hit("IDirect3DStateBlock9::Capture", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DStateBlock9_Apply(void) { host_com_stub_hit("IDirect3DStateBlock9::Apply", 0); STDCALL_RET(1, 0x80004001u); }
const HostShim gen_stubs_IDirect3DStateBlock9[] = {
    {"QueryInterface", stub_IDirect3DStateBlock9_QueryInterface},
    {"AddRef", stub_IDirect3DStateBlock9_AddRef},
    {"Release", stub_IDirect3DStateBlock9_Release},
    {"GetDevice", stub_IDirect3DStateBlock9_GetDevice},
    {"Capture", stub_IDirect3DStateBlock9_Capture},
    {"Apply", stub_IDirect3DStateBlock9_Apply},
};
const int gen_stubs_IDirect3DStateBlock9_count = 6;
const int gen_stubs_IDirect3DStateBlock9_nargs[] = {2, 0, 0, 1, 0, 0};

static void stub_IDirect3DQuery9_QueryInterface(void) { host_com_stub_hit("IDirect3DQuery9::QueryInterface", 2); STDCALL_RET(3, 0x80004001u); }
static void stub_IDirect3DQuery9_AddRef(void) { STDCALL_RET(1, 1); }
static void stub_IDirect3DQuery9_Release(void) { STDCALL_RET(1, 0); }
static void stub_IDirect3DQuery9_GetDevice(void) { host_com_stub_hit("IDirect3DQuery9::GetDevice", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DQuery9_GetType(void) { host_com_stub_hit("IDirect3DQuery9::GetType", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DQuery9_GetDataSize(void) { host_com_stub_hit("IDirect3DQuery9::GetDataSize", 0); STDCALL_RET(1, 0x80004001u); }
static void stub_IDirect3DQuery9_Issue(void) { host_com_stub_hit("IDirect3DQuery9::Issue", 1); STDCALL_RET(2, 0x80004001u); }
static void stub_IDirect3DQuery9_GetData(void) { host_com_stub_hit("IDirect3DQuery9::GetData", 3); STDCALL_RET(4, 0x80004001u); }
const HostShim gen_stubs_IDirect3DQuery9[] = {
    {"QueryInterface", stub_IDirect3DQuery9_QueryInterface},
    {"AddRef", stub_IDirect3DQuery9_AddRef},
    {"Release", stub_IDirect3DQuery9_Release},
    {"GetDevice", stub_IDirect3DQuery9_GetDevice},
    {"GetType", stub_IDirect3DQuery9_GetType},
    {"GetDataSize", stub_IDirect3DQuery9_GetDataSize},
    {"Issue", stub_IDirect3DQuery9_Issue},
    {"GetData", stub_IDirect3DQuery9_GetData},
};
const int gen_stubs_IDirect3DQuery9_count = 8;
const int gen_stubs_IDirect3DQuery9_nargs[] = {2, 0, 0, 1, 0, 0, 1, 3};


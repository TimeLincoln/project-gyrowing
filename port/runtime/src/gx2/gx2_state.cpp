// GX2 fixed-function state: blend, depth/stencil, rasterizer, viewport, etc.
// Register packing follows the GX2 SDK (as documented by Cemu's GX2_State.cpp).
#include "gx2_cmd.h"
#include "gx2_regs.h"
#include "runtime.h"

using namespace Latte;

namespace gx2 {
static float fa(Cpu* c, int i) { return (float)c->f[1 + i].ps0; }  // i-th float argument
}  // namespace gx2

using gx2::fa;
using gx2::set_reg;

// ---------------------------------------------------------------- alpha test
// Argument i of a call, those past r10 from the stack. The GX2Init*Reg calls take the register
// block first and then the arguments of the matching GX2Set* call, so both share one encoder.
static uint32_t uarg(Cpu* c, int i) { return i < 8 ? arg(c, i) : ld32(c->r[1] + 8 + 4 * (i - 8)); }

static void enc_AlphaTest(Cpu* c, int k, uint32_t* out) {
    LATTE_SX_ALPHA_TEST_CONTROL ctrl;
    ctrl.set_ALPHA_FUNC((LATTE_SX_ALPHA_TEST_CONTROL::E_ALPHA_FUNC)uarg(c, 1 + k));
    ctrl.set_ALPHA_TEST_ENABLE(uarg(c, 0 + k) != 0);
    LATTE_SX_ALPHA_REF ref;
    ref.set_ALPHA_TEST_REF(fa(c, 0));
    out[0] = ctrl.getRawValue();
    out[1] = ref.getRawValue();
}
HLE(gx2, GX2SetAlphaTest) {
    uint32_t v[2];
    enc_AlphaTest(c, 0, v);
    set_reg(REGADDR::SX_ALPHA_TEST_CONTROL, v[0]);
    set_reg(REGADDR::SX_ALPHA_REF, v[1]);
}
HLE(gx2, GX2InitAlphaTestReg) {
    uint32_t v[2];
    enc_AlphaTest(c, 1, v);
    for (int i = 0; i < 2; i++) st32(arg(c, 0) + 4 * i, v[i]);
}
HLE(gx2, GX2SetAlphaTestReg) {
    set_reg(REGADDR::SX_ALPHA_TEST_CONTROL, ld32(arg(c, 0)));
    set_reg(REGADDR::SX_ALPHA_REF, ld32(arg(c, 0) + 4));
}
HLE(gx2, GX2SetAlphaToMask) {
    // (enable, GX2AlphaToMaskMode) -> DB_ALPHA_TO_MASK
    uint32 enable = arg(c, 0) & 1, mode = arg(c, 1);
    static const uint32 offsets[] = {0xAA, 0x78, 0xB4, 0x1E, 0x00};  // dither patterns per mode
    uint32 v = enable | ((mode < 5 ? offsets[mode] : 0) << 8);
    set_reg(mmDB_ALPHA_TO_MASK, v);
}

// ---------------------------------------------------------------- color / blend
static void enc_ColorControl(Cpu* c, int k, uint32_t* out) {
    LATTE_CB_COLOR_CONTROL r;
    r.set_MULTIWRITE_ENABLE(uarg(c, 2 + k) != 0);
    r.set_SPECIAL_OP(uarg(c, 3 + k) == 0 ? LATTE_CB_COLOR_CONTROL::E_SPECIALOP::DISABLE : LATTE_CB_COLOR_CONTROL::E_SPECIALOP::NORMAL);
    r.set_BLEND_MASK(uarg(c, 1 + k));
    r.set_ROP((LATTE_CB_COLOR_CONTROL::E_LOGICOP)uarg(c, 0 + k));
    out[0] = r.getRawValue();
}
HLE(gx2, GX2SetColorControl) {
    uint32_t v[1];
    enc_ColorControl(c, 0, v);
    set_reg(REGADDR::CB_COLOR_CONTROL, v[0]);
}
HLE(gx2, GX2InitColorControlReg) {
    uint32_t v[1];
    enc_ColorControl(c, 1, v);
    for (int i = 0; i < 1; i++) st32(arg(c, 0) + 4 * i, v[i]);
}
HLE(gx2, GX2SetColorControlReg) { set_reg(REGADDR::CB_COLOR_CONTROL, ld32(arg(c, 0))); }

static void enc_BlendControl(Cpu* c, int k, uint32_t* out) {
    LATTE_CB_BLENDN_CONTROL r;
    using BF = LATTE_CB_BLENDN_CONTROL::E_BLENDFACTOR;
    using CF = LATTE_CB_BLENDN_CONTROL::E_COMBINEFUNC;
    r.set_COLOR_SRCBLEND((BF)uarg(c, 1 + k));
    r.set_COLOR_DSTBLEND((BF)uarg(c, 2 + k));
    r.set_COLOR_COMB_FCN((CF)uarg(c, 3 + k));
    r.set_SEPARATE_ALPHA_BLEND(uarg(c, 4 + k) != 0);
    r.set_ALPHA_SRCBLEND((BF)uarg(c, 5 + k));
    r.set_ALPHA_DSTBLEND((BF)uarg(c, 6 + k));
    r.set_ALPHA_COMB_FCN((CF)uarg(c, 7 + k));
    out[0] = uarg(c, 0 + k) & 7;
    out[1] = r.getRawValue();
}
HLE(gx2, GX2SetBlendControl) {
    uint32_t v[2];
    enc_BlendControl(c, 0, v);
    set_reg(REGADDR::CB_BLEND0_CONTROL + v[0], v[1]);
}
HLE(gx2, GX2InitBlendControlReg) {
    uint32_t v[2];
    enc_BlendControl(c, 1, v);
    for (int i = 0; i < 2; i++) st32(arg(c, 0) + 4 * i, v[i]);
}
HLE(gx2, GX2SetBlendControlReg) { set_reg(REGADDR::CB_BLEND0_CONTROL + (ld32(arg(c, 0)) & 7), ld32(arg(c, 0) + 4)); }

HLE(gx2, GX2SetBlendConstantColor) {
    for (int i = 0; i < 4; i++) set_reg(REGADDR::CB_BLEND_RED + i, gx2::fbits(fa(c, i)));
}
HLE(gx2, GX2SetBlendConstantColorReg) {
    for (int i = 0; i < 4; i++) set_reg(REGADDR::CB_BLEND_RED + i, ld32(arg(c, 0) + 4 * i));
}

static void enc_TargetChannelMasks(Cpu* c, int k, uint32_t* out) {
    uint32 m = 0;
    for (int i = 0; i < 8; i++) m |= (uarg(c, i + k) & 0xF) << (4 * i);
    out[0] = m;
}
HLE(gx2, GX2SetStencilMaskReg) {
    set_reg(REGADDR::DB_STENCILREFMASK, ld32(arg(c, 0)));
    set_reg(REGADDR::DB_STENCILREFMASK_BF, ld32(arg(c, 0) + 4));
}
HLE(gx2, GX2SetTargetChannelMasksReg) { set_reg(REGADDR::CB_TARGET_MASK, ld32(arg(c, 0))); }
HLE(gx2, GX2SetTargetChannelMasks) {
    uint32_t v[1];
    enc_TargetChannelMasks(c, 0, v);
    set_reg(REGADDR::CB_TARGET_MASK, v[0]);
}
HLE(gx2, GX2InitTargetChannelMasksReg) {
    uint32_t v[1];
    enc_TargetChannelMasks(c, 1, v);
    for (int i = 0; i < 1; i++) st32(arg(c, 0) + 4 * i, v[i]);
}

// ---------------------------------------------------------------- depth / stencil
static void enc_DepthStencilControl(Cpu* c, int k, uint32_t* out) {
    // (depthTest, depthWrite, depthFunc, stencilTest, backStencilTest, frontFunc, frontZPass, frontZFail,
    //  frontFail, backFunc, backZPass, backZFail, backFail) - args past r10 are on the stack
    uint32 a[13];
    for (int i = 0; i < 13; i++) a[i] = uarg(c, i + k);
    using SF = LATTE_DB_DEPTH_CONTROL::E_STENCILFUNC;
    using SA = LATTE_DB_DEPTH_CONTROL::E_STENCILACTION;
    LATTE_DB_DEPTH_CONTROL r;
    r.set_Z_ENABLE(a[0] != 0).set_Z_WRITE_ENABLE(a[1] != 0).set_Z_FUNC((LATTE_DB_DEPTH_CONTROL::E_ZFUNC)a[2]);
    r.set_STENCIL_ENABLE(a[3] != 0).set_BACK_STENCIL_ENABLE(a[4] != 0);
    r.set_STENCIL_FUNC_F((SF)a[5]).set_STENCIL_ZPASS_F((SA)a[6]).set_STENCIL_ZFAIL_F((SA)a[7]).set_STENCIL_FAIL_F((SA)a[8]);
    r.set_STENCIL_FUNC_B((SF)a[9]).set_STENCIL_ZPASS_B((SA)a[10]).set_STENCIL_ZFAIL_B((SA)a[11]).set_STENCIL_FAIL_B((SA)a[12]);
    out[0] = r.getRawValue();
}
HLE(gx2, GX2SetDepthStencilControl) {
    uint32_t v[1];
    enc_DepthStencilControl(c, 0, v);
    set_reg(REGADDR::DB_DEPTH_CONTROL, v[0]);
}
HLE(gx2, GX2InitDepthStencilControlReg) {
    uint32_t v[1];
    enc_DepthStencilControl(c, 1, v);
    for (int i = 0; i < 1; i++) st32(arg(c, 0) + 4 * i, v[i]);
}
HLE(gx2, GX2SetDepthStencilControlReg) { set_reg(REGADDR::DB_DEPTH_CONTROL, ld32(arg(c, 0))); }

static void enc_StencilMask(Cpu* c, int k, uint32_t* out) {
    LATTE_DB_STENCILREFMASK f;
    f.set_STENCILREF_F(uarg(c, 2 + k) & 0xFF).set_STENCILMASK_F(uarg(c, 0 + k) & 0xFF).set_STENCILWRITEMASK_F(uarg(c, 1 + k) & 0xFF);
    LATTE_DB_STENCILREFMASK_BF b;
    b.set_STENCILREF_B(uarg(c, 5 + k) & 0xFF).set_STENCILMASK_B(uarg(c, 3 + k) & 0xFF).set_STENCILWRITEMASK_B(uarg(c, 4 + k) & 0xFF);
    out[0] = f.getRawValue();
    out[1] = b.getRawValue();
}
HLE(gx2, GX2SetStencilMask) {
    uint32_t v[2];
    enc_StencilMask(c, 0, v);
    set_reg(REGADDR::DB_STENCILREFMASK, v[0]);
    set_reg(REGADDR::DB_STENCILREFMASK_BF, v[1]);
}
HLE(gx2, GX2InitStencilMaskReg) {
    uint32_t v[2];
    enc_StencilMask(c, 1, v);
    for (int i = 0; i < 2; i++) st32(arg(c, 0) + 4 * i, v[i]);
}

// ---------------------------------------------------------------- rasterizer
static void enc_PolygonControl(Cpu* c, int k, uint32_t* out) {
    LATTE_PA_SU_SC_MODE_CNTL v;
    v.set_FRONT_FACE((LATTE_PA_SU_SC_MODE_CNTL::E_FRONTFACE)uarg(c, 0 + k));
    v.set_CULL_FRONT((uarg(c, 1 + k) & 1) != 0);
    v.set_CULL_BACK((uarg(c, 2 + k) & 1) != 0);
    v.set_POLYGON_MODE((LATTE_PA_SU_SC_MODE_CNTL::E_POLYGONMODE)uarg(c, 3 + k));
    v.set_FRONT_POLY_MODE((LATTE_PA_SU_SC_MODE_CNTL::E_PTYPE)uarg(c, 4 + k));
    v.set_BACK_POLY_MODE((LATTE_PA_SU_SC_MODE_CNTL::E_PTYPE)uarg(c, 5 + k));
    v.set_OFFSET_FRONT_ENABLED((uarg(c, 6 + k) & 1) != 0);
    v.set_OFFSET_BACK_ENABLED((uarg(c, 7 + k) & 1) != 0);
    v.set_OFFSET_PARA_ENABLED((uarg(c, 8 + k) & 1) != 0);  // 9th argument
    out[0] = v.getRawValue();
}
HLE(gx2, GX2SetPolygonControl) {
    uint32_t v[1];
    enc_PolygonControl(c, 0, v);
    set_reg(REGADDR::PA_SU_SC_MODE_CNTL, v[0]);
}
HLE(gx2, GX2InitPolygonControlReg) {
    uint32_t v[1];
    enc_PolygonControl(c, 1, v);
    for (int i = 0; i < 1; i++) st32(arg(c, 0) + 4 * i, v[i]);
}
HLE(gx2, GX2SetPolygonControlReg) { set_reg(REGADDR::PA_SU_SC_MODE_CNTL, ld32(arg(c, 0))); }

HLE(gx2, GX2SetPolygonOffsetReg) {
    uint32 r = arg(c, 0);
    for (int i = 0; i < 4; i++) set_reg(REGADDR::PA_SU_POLY_OFFSET_FRONT_SCALE + i, ld32(r + 4 * i));
    set_reg(REGADDR::PA_SU_POLY_OFFSET_CLAMP, ld32(r + 16));
}

HLE(gx2, GX2SetRasterizerClipControlEx) {  // (rasterizer, zclip, halfZ)
    LATTE_PA_CL_CLIP_CNTL r;
    bool raster = arg(c, 0) & 1, zclip = arg(c, 1) & 1;
    r.set_ZCLIP_NEAR_DISABLE(!zclip).set_ZCLIP_FAR_DISABLE(!zclip);
    r.set_DX_RASTERIZATION_KILL(!raster);
    r.set_DX_CLIP_SPACE_DEF((arg(c, 2) & 1) != 0);
    r.set_DX_LINEAR_ATTR_CLIP_ENA(true);
    set_reg(REGADDR::PA_CL_CLIP_CNTL, r.getRawValue());
}
HLE(gx2, GX2SetRasterizerClipControl) {
    LATTE_PA_CL_CLIP_CNTL r;
    bool raster = arg(c, 0) & 1, zclip = arg(c, 1) & 1;
    r.set_ZCLIP_NEAR_DISABLE(!zclip).set_ZCLIP_FAR_DISABLE(!zclip);
    r.set_DX_RASTERIZATION_KILL(!raster);
    r.set_DX_CLIP_SPACE_DEF(false);
    r.set_DX_LINEAR_ATTR_CLIP_ENA(true);
    set_reg(REGADDR::PA_CL_CLIP_CNTL, r.getRawValue());
}

HLE(gx2, GX2SetViewport) {
    float x = fa(c, 0), y = fa(c, 1), w = fa(c, 2), h = fa(c, 3), n = fa(c, 4), f = fa(c, 5);
    set_reg(REGADDR::PA_CL_VPORT_XSCALE, gx2::fbits(w * 0.5f));
    set_reg(REGADDR::PA_CL_VPORT_XOFFSET, gx2::fbits(x + w * 0.5f));
    set_reg(REGADDR::PA_CL_VPORT_YSCALE, gx2::fbits(h * -0.5f));
    set_reg(REGADDR::PA_CL_VPORT_YOFFSET, gx2::fbits(y + h * 0.5f));
    set_reg(REGADDR::PA_CL_VPORT_ZSCALE, gx2::fbits((f - n) * 0.5f));
    set_reg(REGADDR::PA_CL_VPORT_ZOFFSET, gx2::fbits((n + f) * 0.5f));
}

HLE(gx2, GX2SetScissor) {
    uint32 x = arg(c, 0), y = arg(c, 1), w = arg(c, 2), h = arg(c, 3);
    uint32 tlx = std::min(x, 8192u), tly = std::min(y, 8192u), brx = std::min(x + w, 8192u), bry = std::min(y + h, 8192u);
    LATTE_PA_SC_GENERIC_SCISSOR_TL tl;
    tl.set_TL_X(tlx).set_TL_Y(tly).set_WINDOW_OFFSET_DISABLE(true);
    LATTE_PA_SC_GENERIC_SCISSOR_BR br;
    br.set_BR_X(brx).set_BR_Y(bry);
    set_reg(REGADDR::PA_SC_GENERIC_SCISSOR_TL, tl.getRawValue());
    set_reg(REGADDR::PA_SC_GENERIC_SCISSOR_BR, br.getRawValue());
}

HLE(gx2, GX2SetPointSize) {
    uint32 w = std::min<uint32>((uint32)(fa(c, 0) * 8.0f), 0xFFFF), h = std::min<uint32>((uint32)(fa(c, 1) * 8.0f), 0xFFFF);
    set_reg(REGADDR::PA_SU_POINT_SIZE, LATTE_PA_SU_POINT_SIZE().set_WIDTH(w).set_HEIGHT(h).getRawValue());
}

HLE(gx2, GX2SetLineWidth) {
    uint32 w = std::min<uint32>((uint32)(fa(c, 0) * 8.0f), 0xFFFF);
    set_reg(mmPA_SU_LINE_CNTL, w);
}

// ---------------------------------------------------------------- shader mode
HLE(gx2, GX2SetShaderModeEx) {
    // (mode, gprsVS, stackVS, gprsGS, stackGS, gprsPS, stackPS)
    uint32 mode = arg(c, 0);
    bool geometry = mode == 2;
    if (!geometry) set_reg(REGADDR::VGT_GS_MODE, 0);
    LATTE_SQ_CONFIG sq;
    sq.set_DX9_CONSTS(mode == 0).set_ALU_INST_PREFER_VECTOR(true).set_PS_PRIO(3).set_VS_PRIO(2).set_GS_PRIO(1).set_ES_PRIO(0);
    set_reg(REGADDR::SQ_CONFIG, sq.getRawValue());
}

// ---------------------------------------------------------------- Super Mario 3D World additions
// GX2SetPolygonOffset(frontOffset, frontScale, backOffset, backScale, clamp): the float form of
// ...OffsetReg. The slope scale register holds the scale times 16 (the renderer divides it back).
static void enc_PolygonOffset(Cpu* c, int k, uint32_t* out) {
    out[0] = gx2::fbits(fa(c, 1) * 16.0f);
    out[1] = gx2::fbits(fa(c, 0));
    out[2] = gx2::fbits(fa(c, 3) * 16.0f);
    out[3] = gx2::fbits(fa(c, 2));
    out[4] = gx2::fbits(fa(c, 4));
}
HLE(gx2, GX2SetPolygonOffset) {
    uint32_t v[5];
    enc_PolygonOffset(c, 0, v);
    for (int i = 0; i < 4; i++) set_reg(REGADDR::PA_SU_POLY_OFFSET_FRONT_SCALE + i, v[i]);
    set_reg(REGADDR::PA_SU_POLY_OFFSET_CLAMP, v[4]);
}
HLE(gx2, GX2InitPolygonOffsetReg) {
    uint32_t v[5];
    enc_PolygonOffset(c, 1, v);
    for (int i = 0; i < 5; i++) st32(arg(c, 0) + 4 * i, v[i]);
}
HLE(gx2, GX2SetPrimitiveRestartIndex) { set_reg(REGADDR::VGT_MULTI_PRIM_IB_RESET_INDX, arg(c, 0)); }
// point size limits, tessellation and stream-out are not used by the game's draws: accepted, not drawn
HLE(gx2, GX2SetPointLimits) {}
HLE(gx2, GX2SetTessellation) {}
HLE(gx2, GX2SetMinTessellationLevel) {}
HLE(gx2, GX2SetMaxTessellationLevel) {}
HLE(gx2, GX2SetStreamOutEnable) {}
HLE(gx2, GX2SetStreamOutBuffer) {}
HLE(gx2, GX2SetStreamOutContext) {}
HLE(gx2, GX2SaveStreamOutContext) {}
HLE(gx2, GX2GetDisplayListWriteStatus) { ret(c, 0); }
HLE(gx2, GX2GetSystemTVAspectRatio) { ret(c, 1); }  // GX2_ASPECT_RATIO_16_9
HLE(gx2, GX2GetSystemTVScanMode) { ret(c, 5); }     // GX2_TV_SCAN_MODE_720P
HLE(gx2, GX2SetTVGamma) {}
HLE(gx2, GX2SetDRCGamma) {}
HLE(gx2, GX2Shutdown) {}
// depth-only passes (shadow maps): GX2SetDepthOnlyControl(depthTest, depthWrite, depthFunc), no stencil;
// GX2SetCullOnlyControl(frontFace, cullFront, cullBack), no polygon mode or offset
HLE(gx2, GX2SetDepthOnlyControl) {
    LATTE_DB_DEPTH_CONTROL r;
    r.set_Z_ENABLE(arg(c, 0) != 0).set_Z_WRITE_ENABLE(arg(c, 1) != 0).set_Z_FUNC((LATTE_DB_DEPTH_CONTROL::E_ZFUNC)arg(c, 2));
    set_reg(REGADDR::DB_DEPTH_CONTROL, r.getRawValue());
}
HLE(gx2, GX2SetCullOnlyControl) {
    LATTE_PA_SU_SC_MODE_CNTL v;
    v.set_FRONT_FACE((LATTE_PA_SU_SC_MODE_CNTL::E_FRONTFACE)arg(c, 0));
    v.set_CULL_FRONT((arg(c, 1) & 1) != 0);
    v.set_CULL_BACK((arg(c, 2) & 1) != 0);
    set_reg(REGADDR::PA_SU_SC_MODE_CNTL, v.getRawValue());
}

// GX2 tiling apertures: a window through which the CPU reads or writes a tiled surface as plain
// rows. Here it is a linear copy in guest memory, filled from the surface when the window is
// opened and written back, tiled, when it is closed. Level 0 of color surfaces only.
#ifdef WWHD_GAME_SFZ  // the other games get the stubs in hle/sm3dw_system.cpp
#include <map>
#include <mutex>

#include "../runtime.h"
#include "../../third_party/cemu/Cafe/OS/libs/gx2/GX2_Surface.h"
#include "../../third_party/cemu/Cafe/HW/Latte/LatteAddrLib/LatteAddrLib.h"

namespace {
struct Aperture {
    uint32_t image, linear, size, slice, swizzle, pitch, height, slices, bpp;
    Latte::E_HWTILEMODE mode;
    bool open;
};
std::mutex g_mutex;
std::map<uint32_t, Aperture> g_apertures;  // by handle; kept and reused (guest memory is not freed)
uint32_t g_next = 1;

void copy(const Aperture& a, bool toLinear) {
    const uint32_t bytes = a.bpp / 8, pipe = (a.swizzle >> 8) & 1, bank = (a.swizzle >> 9) & 3;
    uint8_t* tiled = mem::ptr(a.image);
    uint8_t* linear = mem::ptr(a.linear);
    const bool macro = Latte::TM_IsMacroTiled(a.mode);
    LatteAddrLib::CachedSurfaceAddrInfo ci;
    if (macro) LatteAddrLib::SetupCachedSurfaceAddrInfo(&ci, a.slice, 0, a.bpp, a.pitch, a.height, a.slices, 1, a.mode, false, pipe, bank);
    for (uint32_t y = 0; y < a.height; y++)
        for (uint32_t x = 0; x < a.pitch; x++) {
            uint32_t off;
            if (a.mode == Latte::E_HWTILEMODE::TM_LINEAR_GENERAL || a.mode == Latte::E_HWTILEMODE::TM_LINEAR_ALIGNED)
                off = LatteAddrLib::ComputeSurfaceAddrFromCoordLinear(x, y, a.slice, 0, a.bpp, a.pitch, a.height, a.slices);
            else if (!macro)
                off = LatteAddrLib::ComputeSurfaceAddrFromCoordMicroTiled(x, y, a.slice, a.bpp, a.pitch, a.height, a.mode, false);
            else
                off = LatteAddrLib::ComputeSurfaceAddrFromCoordMacroTiledCached(x, y, &ci);
            uint8_t* l = linear + (size_t)(y * a.pitch + x) * bytes;
            if (toLinear) memcpy(l, tiled + off, bytes);
            else memcpy(tiled + off, l, bytes);
        }
}
}  // namespace

// (surface, level, slice, endian swap, handle*, address*)
HLE(gx2, GX2AllocateTilingApertureEx) {
    const GX2Surface* s = reinterpret_cast<const GX2Surface*>(mem::ptr(arg(c, 0)));
    const uint32_t level = arg(c, 1), slice = arg(c, 2), handleOut = arg(c, 4), addressOut = arg(c, 5);
    if (level != 0) fatal("tiling aperture on mip level %u", level);
    LatteAddrLib::AddrSurfaceInfo_OUT info{};
    LatteAddrLib::GX2CalculateSurfaceInfo(s->format.value(), s->width, s->height, s->depth, s->dim.value(),
                                          Latte::MakeGX2TileMode((Latte::E_HWTILEMODE)s->tileMode.value()), 0, 0, &info);
    Aperture want{s->imagePtr, 0, 0, slice, s->swizzle, info.pitch, info.height, info.depth, info.bpp,
                  (Latte::E_HWTILEMODE)info.hwTileMode, true};
    want.size = want.pitch * want.height * (want.bpp / 8);
    std::lock_guard<std::mutex> lk(g_mutex);
    uint32_t handle = 0;
    for (auto& [h, a] : g_apertures)
        if (!a.open && a.size >= want.size) { handle = h; want.linear = a.linear; want.size = a.size; break; }
    if (!handle) {
        handle = g_next++;
        want.linear = mem::runtime_alloc(want.size, 0x100);
    }
    g_apertures[handle] = want;
    copy(want, true);
    st32(handleOut, handle);
    st32(addressOut, want.linear);
}

HLE(gx2, GX2FreeTilingAperture) {
    std::lock_guard<std::mutex> lk(g_mutex);
    auto it = g_apertures.find(arg(c, 0));
    if (it == g_apertures.end() || !it->second.open) return;
    copy(it->second, false);
    it->second.open = false;
}
#endif

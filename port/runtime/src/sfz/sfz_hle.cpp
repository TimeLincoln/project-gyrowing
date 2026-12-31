// System calls Star Fox Zero makes that the other two games do not, where answering 0 (the
// default for a missing handler) would be wrong. tools/missing.py lists what is still without one.
#include "../runtime.h"

extern "C" void imp_gx2_GX2CopySurface(Cpu* c);
extern "C" void imp_coreinit_OSInitEvent(Cpu* c);
extern "C" void imp_coreinit_FSWriteFile(Cpu* c);

namespace {
// The answer of an asynchronous file call, whose ninth argument (on the stack) is FSAsyncData
// {callback, context, message queue}: callback(client, block, status, context).
void reply(Cpu* c, uint32_t client, uint32_t block, uint32_t status) {
    const uint32_t async = ld32(c->r[1] + 8);
    if (!ld32(async)) LOG("[sfz] async file call answered through a message queue: not implemented");
    threads::post_guest_call(ld32(async), client, block, status, ld32(async + 4));
}
}  // namespace

// (address*, size*): foreground bucket memory the application's heap does not use; the game puts
// its scan buffers there. Here: a region of its own above the bucket.
HLE(coreinit, OSGetForegroundBucketFreeArea) {
    if (arg(c, 0)) st32(arg(c, 0), 0xE4000000);
    if (arg(c, 1)) st32(arg(c, 1), 0x01000000);
    ret(c, 1);
}
// (event, value, mode, name)
HLE(coreinit, OSInitEventEx) { imp_coreinit_OSInitEvent(c); }

// (src, level, slice, dst, level, slice, rects, ...): the game copies whole surfaces with it
HLE(gx2, GX2CopySurfaceEx) { imp_gx2_GX2CopySurface(c); }
// (depth buffer, texture surface, level, slice); a depth buffer begins with its surface
HLE(gx2, GX2ConvertDepthBufferToTextureSurface) {
    const uint32_t dst = arg(c, 1), level = arg(c, 2), slice = arg(c, 3);
    c->r[4] = 0;
    c->r[5] = 0;
    c->r[6] = dst;
    c->r[7] = level;
    c->r[8] = slice;
    imp_gx2_GX2CopySurface(c);
}
// Occlusion queries are not measured: everything asked about counts as visible
HLE(gx2, GX2QueryBegin) {}
HLE(gx2, GX2QueryEnd) {}
HLE(gx2, GX2QueryGetOcclusionResult) {
    st32(arg(c, 1), 0);
    st32(arg(c, 1) + 4, 1);
    ret(c, 1);
}
HLE(snd_core, AXGetDRCVSMode) {
    st32(arg(c, 0), 0);  // no virtual surround on the GamePad
    ret(c, 0);
}
HLE(snd_core, AXCheckVoiceOffsets) { ret(c, 1); }

// The save of another title (Star Fox Guard) is never there
HLE(nn_save, SAVEGetStatOtherNormalApplicationVariationAsync) {
    reply(c, arg(c, 0), arg(c, 1), static_cast<uint32_t>(-6));  // FS_STATUS_NOT_FOUND
    ret(c, 0);
}
HLE(coreinit, FSWriteFileAsync) {
    const uint32_t client = arg(c, 0), block = arg(c, 1);
    imp_coreinit_FSWriteFile(c);
    reply(c, client, block, c->r[3]);
    ret(c, 0);
}

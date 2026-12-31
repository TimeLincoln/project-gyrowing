// coreinit locked cache: 16 KiB of fast scratch memory per core, filled and emptied by DMA in
// 32-byte blocks. Here it is ordinary guest memory and a transfer is a copy that finishes at once.
// It must sit where the console has it: the game tells locked cache pointers from others by
// address (>= 0xFF000000). Each core gets its own region, as each thread here sees all memory.
#include <cstring>

#include "../runtime.h"

namespace {
constexpr uint32_t kSize = 0x4000, kCores = 3;
constexpr uint32_t kBase = 0xFFC00000, kStride = 0x10000;
struct Cache { uint32_t base = 0, used = 0; };
Cache g_cache[kCores];  // each core's thread touches only its own

Cache& cache(Cpu* c) {
    const uint32_t core = c->core < kCores ? c->core : 0;
    Cache& lc = g_cache[core];
    lc.base = kBase + core * kStride;
    return lc;
}

// (dst, src, blocks): a block is 32 bytes, and 0 blocks means 128
void dma(Cpu* c) {
    const uint32_t blocks = arg(c, 2) ? arg(c, 2) : 128;
    memcpy(mem::ptr(arg(c, 0)), mem::ptr(arg(c, 1)), blocks * 32);
}
}  // namespace

HLE(coreinit, LCEnableDMA) { ret(c, 1); }
HLE(coreinit, LCDisableDMA) {}
HLE(coreinit, LCGetAllocatableSize) { ret(c, kSize - cache(c).used); }
HLE(coreinit, LCAlloc) {
    Cache& lc = cache(c);
    const uint32_t size = (arg(c, 0) + 0x1FF) & ~0x1FFu;
    if (size > kSize - lc.used) { ret(c, 0); return; }
    ret(c, lc.base + lc.used);
    lc.used += size;
}
// blocks come back in the reverse order of allocation: freeing one also frees those after it
HLE(coreinit, LCDealloc) {
    Cache& lc = cache(c);
    const uint32_t at = arg(c, 0);
    if (at >= lc.base && at - lc.base < lc.used) lc.used = at - lc.base;
}
HLE(coreinit, LCLoadDMABlocks) { dma(c); }
HLE(coreinit, LCStoreDMABlocks) { dma(c); }
HLE(coreinit, LCWaitDMAQueue) {}

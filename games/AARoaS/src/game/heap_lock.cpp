// One lock over the game's allocator (its FMalloc at 0x5A4928, a dlmalloc with no lock of its own; these three are the
// only ways into it) and one over the read buffers its archives share (the pool at 0x62B89C). On the console's one CPU
// the game's threads only met there by an unlucky switch; here they run side by side. The thread that copies files to
// Z: (0x301B00) and the main thread were caught in it together: one in Free, the other in Malloc, both crashing on
// broken free lists (2026-12-22, one start in 44 with Z: empty). Blocks broken this way without a crash at once would
// come out later and anywhere; GitHub issue 8 (a level's data bad in a restart after a death) may be one.
#include <atomic>
#include <cstdint>
#include <mutex>

#include "core/log.h"
#include "xdk/hle.h"

namespace {

// a recursive lock (Realloc calls Malloc and Free) that notes when two threads met at it
class Shared {
public:
    explicit Shared(const char* what) : what_(what) {}
    void lock() {
        if (lock_.try_lock()) return;
        uint32_t n = ++met_;
        lock_.lock();
        if (n <= 3 || (n & (n - 1)) == 0) LOGR("%s: two threads at once, held apart (%u times)", what_, n);
    }
    void unlock() { lock_.unlock(); }

private:
    std::recursive_mutex lock_;
    std::atomic<uint32_t> met_{0};
    const char* what_;
};

Shared g_heap("game heap");
Shared g_buffers("read buffers");

}  // namespace

#define LOCKED(address, by)                      \
    X86_EXTERN_FUNC(__imp__sub_##address);       \
    X86_FUNC(sub_##address) {                    \
        std::lock_guard<Shared> lock(by);        \
        __imp__sub_##address(ctx, base);         \
    }

LOCKED(00301090, g_heap)     // Malloc
LOCKED(003010B0, g_heap)     // Realloc
LOCKED(003010A0, g_heap)     // Free
LOCKED(000D1DC0, g_buffers)  // an archive takes a buffer
LOCKED(000D1C70, g_buffers)  // an archive joins the pool
LOCKED(000D1C90, g_buffers)  // and leaves it, its buffers back

// uncompress(dest, dest length, source, source length), cdecl: a block of a level's .lin file. Its reader goes through
// the file in order and does not look at the answer: a block gone wrong comes out as a crash somewhere in the level,
// so it is said here first.
X86_EXTERN_FUNC(__imp__sub_0025D410);
X86_FUNC(sub_0025D410) {
    uint32_t length_at = X86_MEM32(ctx.esp + 8), source = X86_MEM32(ctx.esp + 12), size = X86_MEM32(ctx.esp + 16);
    uint32_t first = size >= 4 ? X86_MEM32(source) : 0;
    __imp__sub_0025D410(ctx, base);
    if (!ctx.eax) return;
    static std::atomic<uint32_t> told{0};
    if (told++ < 8)
        LOGR("packed block bad: error %d, %u bytes in (first %08X), %u out", int32_t(ctx.eax), size, first, X86_MEM32(length_at));
}

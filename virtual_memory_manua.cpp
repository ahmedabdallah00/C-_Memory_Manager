// Virtual Memory Manual — types, size units (KIB), and ALIGN_UP
// Run: cmake --build build && ./build/virtual_memory_manual

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

// -----------------------------------------------------------------------------
// 1) Typed aliases (uxx style) — fixed-width, portable across platforms
// -----------------------------------------------------------------------------
// Old style (avoid): unsigned char, unsigned short — size can vary by platform.
// New style (prefer): u8, u16, u32, u64 — always the same number of bits.

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

using i32 = std::int32_t;
using i64 = std::int64_t;

// usize = index / size in bytes (like Rust or Zig); matches size_t on this machine.
using usize = std::size_t;

// -----------------------------------------------------------------------------
// 2) KIB / MIB / GIB — binary size units (powers of two)
// -----------------------------------------------------------------------------
// KIB(n) = n * 1024 bytes   (kibibyte, "KiB")
// MIB(n) = n * 1024^2 bytes (mebibyte, "MiB")
// GIB(n) = n * 1024^3 bytes (gibibyte, "GiB")
//
// Why << 10 instead of * 1024?
//   1024 = 2^10, so multiply by shifting left 10 bits (fast on CPU).

#define KIB(n) ((usize)(n) << 10)
#define MIB(n) ((usize)(n) << 20)
#define GIB(n) ((usize)(n) << 30)

// Page size is often 4 KiB on Linux/Windows.
#define PAGE_SIZE_4K KIB(4)

// -----------------------------------------------------------------------------
// 3) ALIGN_UP — round a value UP to a boundary (power of two)
// -----------------------------------------------------------------------------
// ALIGN_UP(value, alignment) rounds `value` to the next multiple of `alignment`.
//
// Example: object size 78, alignment 32  →  96
//   78 in binary ends messy; 96 is the next clean 32-byte boundary.
//
// Formula: (value + alignment - 1) & ~(alignment - 1)
//   Works only when alignment is a power of two (2, 4, 8, 16, 32, 4096, ...).

#define ALIGN_UP(value, alignment) \
    (((usize)(value) + (usize)(alignment) - 1) & ~((usize)(alignment) - 1))

// Same idea, named like HybridArena / MemoryPool code:
constexpr usize align_up(usize value, usize alignment) noexcept {
    const usize mask = alignment - 1;
    return (value + mask) & ~mask;
}

// -----------------------------------------------------------------------------
// 4) How this connects to HybridArena (virtual memory)
// -----------------------------------------------------------------------------
// Reserve:  GIB(1)     → 1 GB address space (not all RAM yet)
// Page:     KIB(4)     → commit RAM in 4 KB steps
// Cursor:   ALIGN_UP   → each allocation starts on 16/32-byte boundary
// Pool:     ALIGN_UP(78, 32) → slice size 96 bytes

[[nodiscard]] usize query_page_size() {
#if defined(_WIN32)
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    return static_cast<usize>(info.dwPageSize);
#else
    const long pagesize = sysconf(_SC_PAGESIZE);
    return pagesize > 0 ? static_cast<usize>(pagesize) : PAGE_SIZE_4K;
#endif
}

void print_types_demo() {
    std::printf("\n=== 1) Typed aliases (u8, u16, u32, u64, usize) ===\n");
    std::printf("u8  size: %zu byte\n", sizeof(u8));
    std::printf("u16 size: %zu bytes\n", sizeof(u16));
    std::printf("u32 size: %zu bytes\n", sizeof(u32));
    std::printf("u64 size: %zu bytes\n", sizeof(u64));
    std::printf("usize size: %zu bytes (pointer/index size on this CPU)\n", sizeof(usize));

    const u32 bullets_alive = 1000;
    const u64 bytes_tracked = static_cast<u64>(bullets_alive) * 64u;
    std::printf("Example: %u bullets * 64 bytes = %llu bytes tracked\n",
                bullets_alive,
                static_cast<unsigned long long>(bytes_tracked));
}

void print_kib_demo() {
    std::printf("\n=== 2) KIB / MIB / GIB (binary size units) ===\n");
    std::printf("KIB(1)  = %zu bytes  (1 KiB)\n", KIB(1));
    std::printf("KIB(4)  = %zu bytes  (one 4 KiB page)\n", KIB(4));
    std::printf("MIB(1)  = %zu bytes  (1 MiB)\n", MIB(1));
    std::printf("GIB(1)  = %zu bytes  (1 GiB — HybridArena default reserve)\n", GIB(1));

    std::printf("\nWhy use KIB for pages?\n");
    std::printf("  OS commits memory in page chunks. If page = 4 KiB,\n");
    std::printf("  reserving GIB(1) means up to 1 GiB virtual range,\n");
    std::printf("  but you only pay RAM for pages you actually touch.\n");
}

void print_align_up_demo() {
    std::printf("\n=== 3) ALIGN_UP (round up to alignment boundary) ===\n");

    const usize examples[] = {1, 15, 16, 17, 78, 100, 64};
    constexpr usize alignment = 32;

    std::printf("Aligning to %zu-byte boundary:\n", alignment);
    std::printf("  request -> aligned (waste inside slot)\n");

    for (usize request : examples) {
        const usize aligned_macro = ALIGN_UP(request, alignment);
        const usize aligned_fn = align_up(request, alignment);
        const usize waste = aligned_macro - request;

        std::printf("  %3zu -> %3zu", request, aligned_macro);
        if (waste > 0) {
            std::printf("  (+%zu padding)", waste);
        }
        std::printf("  [macro==fn: %s]\n", aligned_macro == aligned_fn ? "yes" : "no");
    }

    std::printf("\nVisual (78-byte object, 32-byte align):\n");
    std::printf("  [ object 78 bytes ][ waste 18 ][ next object starts at 96 ]\n");
    std::printf("Benefit: CPU/GPU/SIMD reads aligned addresses — faster, no crash.\n");
}

void print_virtual_memory_connection() {
    std::printf("\n=== 4) Tie-in to HybridArena ===\n");

    const usize reserve = GIB(1);
    const usize page = query_page_size();
    const usize object_size = 78;
    const usize slice = align_up(object_size, 32);
    const usize reserve_aligned = align_up(reserve, page);

    std::printf("Virtual reserve (raw):     GIB(1) = %zu bytes\n", reserve);
    std::printf("Virtual reserve (aligned): ALIGN_UP(reserve, page=%zu) = %zu bytes\n",
                page,
                reserve_aligned);
    std::printf("Pool object 78 bytes -> slice %zu bytes (ALIGN_UP to 32)\n", slice);
    std::printf("\nHybridArena uses:\n");
    std::printf("  - GIB/KIB for big reserve + page commit\n");
    std::printf("  - ALIGN_UP for cursor and pool slice sizes\n");
    std::printf("  - u64/usize for stats without overflow on large counts\n");
}

int main() {
    std::printf("Virtual Memory Manual — KIB, ALIGN_UP, and uxx types\n");
    std::printf("====================================================\n");

    print_types_demo();
    print_kib_demo();
    print_align_up_demo();
    print_virtual_memory_connection();

    std::printf("\nDone.\n");
    return 0;
}


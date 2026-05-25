# Hybrid Memory Manager

**Repository:** [https://github.com/ahmedabdallah00/C-_Memory_Manager](https://github.com/ahmedabdallah00/C-_Memory_Manager)

A C++20 console project that implements a **hybrid memory management system** for high-performance, game-engine-style workloads. It combines:

- **`HybridArena`** — monotonic bump allocator with virtual-memory reserve/commit
- **`MemoryPool`** — fixed-size pool allocator with 32-byte aligned slices and an intrusive free list
- **`DebugHeap`** — Chapter 7 debug allocator with headers, guard markers, and leak bookmarks (`#ifdef` Debug/Release)
- **`std::pmr::memory_resource`** — modern C++ integration for containers and custom allocators

---

## Build

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

### Run the console demo

```bash
./build/hybrid_memory_manager
./build/debug_heap_demo
```

### Run benchmarks

```bash
./build/allocation_benchmark
./build/allocator_comparison_benchmark
```

The comparison benchmark prints a table for **malloc vs HybridArena vs MemoryPool vs DebugHeap**.

### Optional AddressSanitizer build

```bash
cmake -S . -B build-asan -DMEMORY_MANAGER_ENABLE_ASAN=ON
cmake --build build-asan
ctest --test-dir build-asan --output-on-failure
```

---

## I. Theory & Architecture

### RAII / resource control

Both allocators follow **RAII**:

- **Acquisition:** constructor reserves or allocates backing storage
- **Release:** destructor returns memory to the OS or frees the backing block
- **No leaks** when allocator objects go out of scope

`HybridArena` owns virtual address space. `MemoryPool` owns page-aligned blocks of fixed slices.

### Hybrid design

| Allocator | Lifetime | Free model | Best for |
|-----------|----------|------------|----------|
| `HybridArena` | frame / task | `reset()` reclaims all temp data | scratch buffers, PMR vectors/strings, AI/pathfinding temp |
| `MemoryPool` | object lifetime | O(1) individual `Free()` | bullets, particles, events, fixed-size components |
| `DebugHeap` | any (tracked) | individual `deallocate()` | development, leak detection, overflow guards |

```text
Hybrid Memory Manager
├── HybridArena      temporary, monotonic
├── MemoryPool       long-lived, fixed-size
└── DebugHeap        development tracking (Debug build only)
```

### Virtual address space reservation

`HybridArena` uses OS virtual memory:

| Platform | Reserve | Commit |
|----------|---------|--------|
| Linux | `mmap(..., PROT_NONE)` | `mprotect(..., PROT_READ \| PROT_WRITE)` |
| Windows | `VirtualAlloc(..., MEM_RESERVE)` | `VirtualAlloc(..., MEM_COMMIT)` |

Benefits:

- large contiguous address range (default **1 GB** reserved)
- physical RAM committed **page by page** only as the cursor advances
- useful for asset streaming and graphics-style memory budgeting: reserve big, pay incrementally

### PMR integration

Both allocators inherit from `std::pmr::memory_resource`.

That allows:

```cpp
std::pmr::vector<int> scratch{&frame_arena};
std::pmr::string name{&frame_arena};
```

Low-level pointer bump logic stays inside the allocator; high-level containers stay standard.

**Note:** fixed-size pools are for **single objects**, not growing containers like `std::pmr::vector`, because vectors reallocate larger buffers over time.

### Data-oriented / cache efficiency

- **Arena:** objects allocated sequentially in one block → strong cache locality
- **Pool:** uniform slice size → predictable layout, no variable-size heap holes
- **Alignment:** arena enforces minimum 16-byte alignment; pool slices are rounded to **32-byte** boundaries for SIMD-friendly addresses

### Fragmentation model

| Pattern | External fragmentation | Internal fragmentation |
|---------|------------------------|------------------------|
| `malloc/free` | high (variable-size holes) | medium |
| `HybridArena` | very low (single bump block) | small alignment padding |
| `MemoryPool` | very low for fixed size | slice padding (example: 78 → 96 bytes) |

---

## II. Performance Comparison

Benchmark command:

```bash
./build/allocation_benchmark
```

Environment: **HP OMEN Gaming Laptop 16**, Linux, GCC 13.3.0, **100,000 allocations** of **64 bytes** each.

### Allocation speed (verified run)

| Backend | Time (ms) | vs `malloc` |
|---------|-----------|-------------|
| `std::malloc/free` | 14.89 | 1.0x |
| `HybridArena` bump + `reset()` | 4.87 | **3.1x faster** |
| `MemoryPool` alloc/free | 13.08 | 1.1x faster |
| `DebugHeap` alloc/free | slower in Debug (headers/guards) | development only |

Observations:

- Arena wins because allocation is a pointer bump (`O(1)`) with no per-object system bookkeeping
- Pool is competitive and becomes more valuable when object size is fixed and reuse is high
- Absolute numbers vary by CPU/OS/libc; rerun the benchmark locally for your machine

### Deallocation speed (verified run)

| Backend | Time (ms) | vs individual `free` |
|---------|-----------|----------------------|
| `std::free` (100k individual frees) | 2.48 | 1.0x |
| `HybridArena reset()` | 0.00017 | **~14,800x faster** |
| `MemoryPool` free (100k) | 2.31 | similar to `free` |

Observations:

- Arena reset is essentially assigning the cursor back to the base address
- Individual pool free remains `O(1)` but still pays pointer bookkeeping cost
- Arena is ideal for **frame-scoped** memory; pool is ideal when objects die independently

### Cache locality

Contiguous bump allocation keeps temporaries close in memory:

```text
[ obj A ][ obj B ][ obj C ][ free... ]
```

This reduces cache misses compared with scattered heap blocks returned by a general allocator.

---

## III. Test Results & Methodology

### Automated tests

```bash
ctest --test-dir build --output-on-failure
```

Current suite:

| Test target | What it validates |
|-------------|-------------------|
| `arena_tests` | bump cursor, alignment, reset, PMR vector, OOM |
| `hybrid_arena_tests` | virtual commit, over-aligned types, polymorphic clone, OOM |
| `memory_pool_tests` | 32-byte slices, reuse, growth, class-specific `new` |

Result: **3/3 passing** (also verified with AddressSanitizer build: **3/3 passing**)

```text
Test project .../build
    Start 1: arena_tests ................ Passed
    Start 2: hybrid_arena_tests ......... Passed
    Start 3: memory_pool_tests .......... Passed
100% tests passed, 0 tests failed out of 3
```

### Alignment test

- `HybridArena` aligns allocations to at least **16 bytes**
- Over-aligned types tested with `alignas(64)` (`WideSensorPacket`, `SimdPacket`)
- `MemoryPool` rounds object size up to **32-byte slices** (example: 78 → 96)

### Out-of-memory (OOM) test

When an arena exceeds reserved capacity, allocation throws `std::bad_alloc` instead of corrupting memory.

### Polymorphic safety test

Virtual `clone()` pattern tested with `Behavior` / `DroneBehavior` so derived objects copied into the arena preserve dynamic behavior (no object slicing).

### AddressSanitizer methodology

Build with ASan enabled:

```bash
cmake -S . -B build-asan -DMEMORY_MANAGER_ENABLE_ASAN=ON
cmake --build build-asan
ctest --test-dir build-asan --output-on-failure
```

ASan helps validate that:

- bump pointer arithmetic stays inside mapped/committed regions
- no use-after-free when objects are destroyed before `reset()`
- no buffer overflows in test scenarios

---

## Project layout

```text
include/memory_manager/
  arena_resource.hpp          Simple teaching arena
  hybrid_arena.hpp              Virtual-memory bump arena
  memory_pool.hpp               Fixed-size pool allocator
  memory_pool_macros.hpp        MEMPOOL_DECLARE / MEMPOOL_IMPLEMENT
  detail/alignment.hpp          Shared alignment helpers

src/
  arena_resource.cpp
  hybrid_arena.cpp
  memory_pool.cpp
  alignment.cpp

examples/
  hybrid_memory_manager.cpp     Main console demo
  hybrid_arena_demo.cpp
  arena_demo.cpp

benchmarks/
  allocation_benchmark.cpp

tests/
  arena_tests.cpp
  hybrid_arena_tests.cpp
  memory_pool_tests.cpp
```

---

## Mentor talking points

1. **Hybrid architecture is implemented:** arena for temp data, pool for fixed-size live objects
2. **Virtual memory reserve/commit is implemented** in `HybridArena`
3. **PMR bridge is implemented** for modern C++ containers on arena-backed memory
4. **Evidence exists:** benchmark executable + test suite
5. **Next optional upgrades:** debug `AllocHeader` layer, leak bookmarks, hierarchical heap reporting

---

## Commands (full paths)

Project directory:

```bash
cd "/home/ahmed/Mentor/C++ For Gamming"
```

Build and test:

```bash
cmake -S "/home/ahmed/Mentor/C++ For Gamming" -B "/home/ahmed/Mentor/C++ For Gamming/build"
cmake --build "/home/ahmed/Mentor/C++ For Gamming/build"
ctest --test-dir "/home/ahmed/Mentor/C++ For Gamming/build" --output-on-failure
```

Run demo and benchmark:

```bash
"/home/ahmed/Mentor/C++ For Gamming/build/hybrid_memory_manager"
"/home/ahmed/Mentor/C++ For Gamming/build/allocation_benchmark"
```

AddressSanitizer build:

```bash
cmake -S "/home/ahmed/Mentor/C++ For Gamming" -B "/home/ahmed/Mentor/C++ For Gamming/build-asan" -DMEMORY_MANAGER_ENABLE_ASAN=ON
cmake --build "/home/ahmed/Mentor/C++ For Gamming/build-asan"
ctest --test-dir "/home/ahmed/Mentor/C++ For Gamming/build-asan" --output-on-failure
```

### Verified console demo output

```text
Hybrid Memory Manager Console Demo
[Arena] frame scratch for temporary PMR containers
  Polymorphic clone tick values: 42, 42
[Pool] long-lived fixed-size bullets
  Bullet speeds: 120, 240
[Virtual Memory]
  Arena used bytes after reset: 0
  Arena committed bytes: 4096
All subsystems exercised successfully.
```

### Verified virtual memory demo (`hybrid_arena_demo`)

```text
Used bytes: 256
Committed bytes: 4096
Reserved bytes: 1073741824    # 1 GB virtual address space
After reset used bytes: 0
```

---

## References

- Chapter 7 — Memory Allocation (*C++ for Game Programmers*)
- C++17 `std::pmr::memory_resource`
- Project learning pack: `MENTOR_WEEK_PACK.md`

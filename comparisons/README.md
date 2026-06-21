# Language comparisons — Hybrid Memory Manager

Side-by-side implementations of the same allocator design from *C++ for Game Programmers* (Chapter 7).

| Component | C++ (`/`) | Rust (`comparisons/rust/memory_manager`) |
|-----------|-----------|------------------------------------------|
| Bump arena | `ArenaResource` | `ArenaResource` |
| Virtual arena | `HybridArena` (mmap / VirtualAlloc) | `HybridArena` |
| Fixed-size pool | `MemoryPool` (32-byte slices) | `MemoryPool` |
| Debug tracking | `DebugHeap` + `AllocHeader` | `DebugHeap` + `AllocHeader` (40 B) |
| PMR interface | `std::pmr::memory_resource` | `MemoryResource` trait |
| Class pool macro | `MEMPOOL_DECLARE` / `IMPLEMENT` | `mempool_declare!` |
| Manual demo | `virtual_memory_manua.cpp` | `examples/virtual_memory_manual.rs` |
| Benchmark | `allocator_comparison_benchmark` | `benches/allocator_comparison.rs` |

## Build & run (Rust)

```bash
cd comparisons/rust
cargo test -p memory_manager
cargo run -p memory_manager --example virtual_memory_manual
cargo run --release -p memory_manager --bin allocator_comparison
```

Release build disables debug headers (like C++ `NDEBUG`):

```bash
cargo test --release -p memory_manager
cargo run --release -p memory_manager --example virtual_memory_manual
```

Force debug tracking in release (parity with `MEMORY_MANAGER_FORCE_DEBUG`):

```bash
cargo test -p memory_manager --features force-debug --release
```

## Build & run (C++)

```bash
cmake -S . -B build && cmake --build build
ctest --test-dir build --output-on-failure
./build/allocator_comparison_benchmark
./build/virtual_memory_manual
```

## What Rust changes (same design, different safety)

| Impact | C++ | Rust port |
|--------|-----|-----------|
| Use-after-free in safe code | Possible | Prevented by ownership / lifetimes |
| `HybridArena` / mmap | Native C++ | `unsafe` libc `mmap` / `mprotect` (same OS behavior) |
| `DebugHeap` guards | Runtime abort | Same — `abort()` on bad signature / overrun |
| `MemoryPool` free list | Raw pointers | Raw pointers in `unsafe` blocks inside owned blocks |
| Polymorphic `clone` in arena | Manual vtable + placement new | Use traits / `Box` in app code; arena offers `create` / `destroy` |
| PMR containers | `std::pmr::vector` | App uses `MemoryResource` or arena `create` |

Rust does **not** remove the need for arenas in games — it makes incorrect **safe** Rust harder. The hot path (`HybridArena::allocate`, pool bump) still matches your C++ logic for fair benchmarks.

## Compare benchmark numbers

Run both benchmarks on the same machine and compare tables:

1. C++: `./build/allocator_comparison_benchmark`
2. Rust: `cargo run --release --bin allocator_comparison` (from `memory_manager` crate; bench has `harness = false` so it is a binary)

Typical pattern (your earlier C++ runs): **HybridArena** faster alloc than malloc; **reset()** orders of magnitude faster than 100k frees.

## Project layout

```
comparisons/
  README.md
  rust/
    Cargo.toml          # workspace
    memory_manager/
      src/              # library
      tests/            # (inline #[cfg(test)] in modules)
      examples/
      benches/
```

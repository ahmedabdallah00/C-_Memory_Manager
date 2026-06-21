//! Parity with C++ `benchmarks/allocator_comparison_benchmark.cpp`.

use std::time::Instant;

use memory_manager::{
    debug_heap_tracking_enabled, DebugHeap, HybridArena, MemoryPool, MemoryResource,
    DEFAULT_SLICES_PER_BLOCK,
};

const ITERATIONS: usize = 100_000;
const OBJECT_SIZE: usize = 64;

fn measure_ms<F: FnMut()>(mut f: F) -> f64 {
    let start = Instant::now();
    f();
    start.elapsed().as_secs_f64() * 1000.0
}

fn main() {
    println!("Hybrid Memory Manager — Allocator Comparison (Rust)");
    println!("===================================================\n");
    println!("Iterations: {ITERATIONS}, object size: {OBJECT_SIZE} bytes");
    println!(
        "DebugHeap tracking: {}",
        if debug_heap_tracking_enabled() {
            "ON (headers + guards)"
        } else {
            "OFF (Release malloc)"
        }
    );
    println!();

    compare_allocation_speed();
    compare_individual_free_speed();
    compare_overhead_and_use_cases();
}

fn compare_allocation_speed() {
    println!("1) Allocation + release (full cycle)");
    println!("{}", "-".repeat(60));

    let malloc_ms = measure_ms(|| {
        let mut pointers = Vec::with_capacity(ITERATIONS);
        for _ in 0..ITERATIONS {
            let layout = std::alloc::Layout::from_size_align(OBJECT_SIZE, 8).unwrap();
            let ptr = unsafe { std::alloc::alloc(layout) };
            pointers.push(ptr);
        }
        for ptr in pointers {
            let layout = std::alloc::Layout::from_size_align(OBJECT_SIZE, 8).unwrap();
            unsafe { std::alloc::dealloc(ptr, layout) };
        }
    });

    let mut arena = HybridArena::new(OBJECT_SIZE * ITERATIONS + 4096).unwrap();
    let arena_ms = measure_ms(|| {
        for _ in 0..ITERATIONS {
            let _ = arena.allocate(OBJECT_SIZE, 16).unwrap();
        }
        arena.reset();
    });

    let mut pool = MemoryPool::new(OBJECT_SIZE, DEFAULT_SLICES_PER_BLOCK).unwrap();
    let pool_ms = measure_ms(|| {
        let mut pointers = Vec::with_capacity(ITERATIONS);
        for _ in 0..ITERATIONS {
            pointers.push(pool.allocate(OBJECT_SIZE, 16).unwrap());
        }
        for ptr in pointers {
            pool.deallocate(ptr, OBJECT_SIZE, 16);
        }
    });

    let mut debug_heap = DebugHeap::new("BenchmarkHeap");
    let debug_ms = measure_ms(|| {
        let mut pointers = Vec::with_capacity(ITERATIONS);
        for _ in 0..ITERATIONS {
            pointers.push(debug_heap.allocate(OBJECT_SIZE, 16).unwrap());
        }
        for ptr in pointers {
            debug_heap.deallocate(ptr.as_ptr());
        }
    });

    print_table("Allocator", "Time (ms)", "vs malloc", &[
        ("std::alloc/dealloc", malloc_ms, 1.0),
        ("HybridArena", arena_ms, malloc_ms / arena_ms),
        ("MemoryPool", pool_ms, malloc_ms / pool_ms),
        ("DebugHeap", debug_ms, malloc_ms / debug_ms),
    ]);
    println!();
}

fn compare_individual_free_speed() {
    println!("2) Individual deallocation only (after {ITERATIONS} allocs)");
    println!("{}", "-".repeat(60));

    let mut malloc_pointers = Vec::with_capacity(ITERATIONS);
    for _ in 0..ITERATIONS {
        let layout = std::alloc::Layout::from_size_align(OBJECT_SIZE, 8).unwrap();
        malloc_pointers.push(unsafe { std::alloc::alloc(layout) });
    }
    let malloc_free_ms = measure_ms(|| {
        let layout = std::alloc::Layout::from_size_align(OBJECT_SIZE, 8).unwrap();
        for ptr in &malloc_pointers {
            unsafe { std::alloc::dealloc(*ptr, layout) };
        }
    });

    let mut arena = HybridArena::new(OBJECT_SIZE * ITERATIONS + 4096).unwrap();
    for _ in 0..ITERATIONS {
        let _ = arena.allocate(OBJECT_SIZE, 16).unwrap();
    }
    let arena_reset_ms = measure_ms(|| arena.reset());

    let mut pool = MemoryPool::new(OBJECT_SIZE, DEFAULT_SLICES_PER_BLOCK).unwrap();
    let mut pool_pointers = Vec::with_capacity(ITERATIONS);
    for _ in 0..ITERATIONS {
        pool_pointers.push(pool.allocate(OBJECT_SIZE, 16).unwrap());
    }
    let pool_free_ms = measure_ms(|| {
        for ptr in &pool_pointers {
            pool.deallocate(*ptr, OBJECT_SIZE, 16);
        }
    });

    let mut debug_heap = DebugHeap::new("BenchmarkHeap");
    let mut debug_pointers = Vec::with_capacity(ITERATIONS);
    for _ in 0..ITERATIONS {
        debug_pointers.push(debug_heap.allocate(OBJECT_SIZE, 16).unwrap());
    }
    let debug_free_ms = measure_ms(|| {
        for ptr in &debug_pointers {
            debug_heap.deallocate(ptr.as_ptr());
        }
    });

    print_table("Deallocation", "Time (ms)", "vs malloc free", &[
        ("std::dealloc", malloc_free_ms, 1.0),
        ("Arena reset()", arena_reset_ms, malloc_free_ms / arena_reset_ms),
        ("Pool free", pool_free_ms, malloc_free_ms / pool_free_ms),
        ("DebugHeap free", debug_free_ms, malloc_free_ms / debug_free_ms),
    ]);
    println!();
}

fn compare_overhead_and_use_cases() {
    println!("3) Overhead and recommended use");
    println!("{}", "-".repeat(60));

    let pool = MemoryPool::new(OBJECT_SIZE, DEFAULT_SLICES_PER_BLOCK).unwrap();

    println!("Per-allocation overhead (approx):");
    println!("  malloc:     system dependent");
    println!("  HybridArena: alignment padding only");
    println!(
        "  MemoryPool:  {} bytes internal (slice {} vs object {})",
        pool.internal_waste_per_slice(),
        pool.slice_size(),
        pool.object_size()
    );

    if debug_heap_tracking_enabled() {
        println!(
            "  DebugHeap:   {} byte header + {} byte guard = {} bytes extra per object",
            memory_manager::K_HEADER_SIZE,
            memory_manager::K_GUARD_SIZE,
            memory_manager::K_HEADER_SIZE + memory_manager::K_GUARD_SIZE
        );
    } else {
        println!("  DebugHeap:   0 bytes extra (Release uses plain malloc)");
    }

    println!("\nWhen to use which allocator:");
    println!("  HybridArena  → frame/temp data, reset() each frame");
    println!("  MemoryPool   → many same-size objects (bullets, particles)");
    println!("  DebugHeap    → development: leaks, overruns, heap stats");
    println!("  malloc       → general purpose / third-party libraries");
}

fn print_table(
    col1: &str,
    col2: &str,
    col3: &str,
    rows: &[(&str, f64, f64)],
) {
    println!("| {col1:<16} | {col2:>9} | {col3:>10} |");
    println!("|------------------|-----------|------------|");
    for (name, ms, ratio) in rows {
        println!("| {name:<16} | {ms:9.3} | {ratio:9.2}x |");
    }
}

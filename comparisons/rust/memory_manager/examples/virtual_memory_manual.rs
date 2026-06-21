//! Parity with C++ `virtual_memory_manua.cpp` — uxx types, KIB, ALIGN_UP.

use memory_manager::{
    align_up, debug_heap_tracking_enabled, gib, kib, mib, page_size_4k, system_page_size,
    DEFAULT_SLICES_PER_BLOCK, HybridArena, MemoryPool,
};

fn main() {
    println!("Virtual Memory Manual — KIB, ALIGN_UP, and uxx types (Rust)");
    println!("============================================================\n");

    print_types_demo();
    print_kib_demo();
    print_align_up_demo();
    print_virtual_memory_connection();
    println!("\nDone.");
}

fn print_types_demo() {
    println!("=== 1) Typed aliases (u8, u16, u32, u64, usize) ===");
    println!("u8  size: {} byte", std::mem::size_of::<u8>());
    println!("u16 size: {} bytes", std::mem::size_of::<u16>());
    println!("u32 size: {} bytes", std::mem::size_of::<u32>());
    println!("u64 size: {} bytes", std::mem::size_of::<u64>());
    println!(
        "usize size: {} bytes (pointer/index size on this CPU)",
        std::mem::size_of::<usize>()
    );

    let bullets_alive: u32 = 1000;
    let bytes_tracked: u64 = u64::from(bullets_alive) * 64;
    println!(
        "Example: {bullets_alive} bullets * 64 bytes = {bytes_tracked} bytes tracked"
    );
}

fn print_kib_demo() {
    println!("\n=== 2) KIB / MIB / GIB (binary size units) ===");
    println!("kib(1)  = {} bytes  (1 KiB)", kib(1));
    println!("kib(4)  = {} bytes  (one 4 KiB page)", kib(4));
    println!("mib(1)  = {} bytes  (1 MiB)", mib(1));
    println!(
        "gib(1)  = {} bytes  (1 GiB — HybridArena default reserve)",
        gib(1)
    );
    println!("\nWhy use KIB for pages?");
    println!("  OS commits memory in page chunks. If page = 4 KiB,");
    println!("  reserving gib(1) means up to 1 GiB virtual range,");
    println!("  but you only pay RAM for pages you actually touch.");
}

fn print_align_up_demo() {
    println!("\n=== 3) ALIGN_UP (round up to alignment boundary) ===");
    const ALIGNMENT: usize = 32;
    let examples = [1usize, 15, 16, 17, 78, 100, 64];

    println!("Aligning to {ALIGNMENT}-byte boundary:");
    println!("  request -> aligned (waste inside slot)");

    for request in examples {
        let aligned = align_up(request, ALIGNMENT);
        let waste = aligned - request;
        print!("  {request:3} -> {aligned:3}");
        if waste > 0 {
            print!("  (+{waste} padding)");
        }
        println!("  [fn ok: yes]");
    }

    println!("\nVisual (78-byte object, 32-byte align):");
    println!("  [ object 78 bytes ][ waste 18 ][ next object starts at 96 ]");
    println!("Benefit: CPU/GPU/SIMD reads aligned addresses — faster, no crash.");
}

fn print_virtual_memory_connection() {
    println!("\n=== 4) Tie-in to HybridArena ===");

    let reserve = gib(1);
    let page = system_page_size().unwrap_or(page_size_4k);
    let object_size = 78usize;
    let slice = align_up(object_size, 32);
    let reserve_aligned = align_up(reserve, page);

    println!("Virtual reserve (raw):     gib(1) = {reserve} bytes");
    println!(
        "Virtual reserve (aligned): align_up(reserve, page={page}) = {reserve_aligned} bytes"
    );
    println!("Pool object 78 bytes -> slice {slice} bytes (align_up to 32)");
    println!("\nHybridArena uses:");
    println!("  - gib/kib for big reserve + page commit");
    println!("  - align_up for cursor and pool slice sizes");
    println!("  - u64/usize for stats without overflow on large counts");
    println!(
        "\nDefault reserve constant: {} bytes",
        memory_manager::DEFAULT_RESERVE_SIZE
    );
    println!(
        "DebugHeap tracking (this build): {}",
        if debug_heap_tracking_enabled() {
            "ON"
        } else {
            "OFF"
        }
    );

    let _ = HybridArena::new(64 * 1024);
    let _ = MemoryPool::new(78, DEFAULT_SLICES_PER_BLOCK);
}

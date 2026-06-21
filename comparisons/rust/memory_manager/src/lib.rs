//! Rust port of the C++ Hybrid Memory Manager (Chapter 7 / game frame allocators).
//!
//! Parity: `ArenaResource`, `HybridArena`, `MemoryPool`, `DebugHeap`, PMR-style [`MemoryResource`].

pub mod alignment;
pub mod arena_resource;
pub mod debug_config;
pub mod debug_heap;
pub mod error;
pub mod hybrid_arena;
pub mod memory_pool;
pub mod memory_resource;
pub mod types;

pub use alignment::{align_forward, align_up, is_power_of_two, round_up, system_page_size};
pub use arena_resource::{ArenaResource, ArenaStats};
pub use debug_config::debug_heap_tracking_enabled;
pub use debug_heap::{
    get_memory_bookmark, report_memory_leaks, DebugHeap, DebugHeapStats, DebugMemoryResource,
    K_GUARD_SIZE, K_HEADER_SIZE, K_SIGNATURE,
};
pub use error::AllocError;
pub use hybrid_arena::{HybridArena, HybridArenaStats, DEFAULT_RESERVE_SIZE, MINIMUM_ALIGNMENT};
pub use memory_pool::{
    MemoryPool, MemoryPoolStats, DEFAULT_SLICES_PER_BLOCK, SLICE_ALIGNMENT,
};
pub use memory_resource::MemoryResource;
pub use types::{gib, kib, mib, U8, U16, U32, U64, I32, I64};
pub use types::PAGE_SIZE_4K as page_size_4k;

#[macro_export]
macro_rules! mempool_declare {
    ($ty:ty) => {
        impl $ty {
            fn pool() -> &'static std::sync::Mutex<$crate::MemoryPool> {
                static POOL: std::sync::OnceLock<std::sync::Mutex<$crate::MemoryPool>> =
                    std::sync::OnceLock::new();
                POOL.get_or_init(|| {
                    std::sync::Mutex::new($crate::MemoryPool::new(
                        std::mem::size_of::<$ty>(),
                        $crate::DEFAULT_SLICES_PER_BLOCK,
                    ).expect("MemoryPool::new"))
                })
            }

            pub fn allocate_in_pool() -> *mut Self {
                let mut pool = Self::pool().lock().expect("MemoryPool mutex poisoned");
                let ptr = pool
                    .allocate(std::mem::size_of::<Self>(), std::mem::align_of::<Self>())
                    .expect("MemoryPool allocate");
                ptr.as_ptr() as *mut Self
            }

            pub unsafe fn deallocate_in_pool(ptr: *mut Self) {
                if ptr.is_null() {
                    return;
                }
                let mut pool = Self::pool().lock().expect("MemoryPool mutex poisoned");
                pool.deallocate(
                    std::ptr::NonNull::new_unchecked(ptr as *mut u8),
                    std::mem::size_of::<Self>(),
                    std::mem::align_of::<Self>(),
                );
            }
        }
    };
}

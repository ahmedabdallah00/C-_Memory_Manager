use std::alloc::Layout;
use std::ptr::NonNull;

use crate::error::AllocError;

/// PMR-style allocator interface (parity with `std::pmr::memory_resource`).
pub trait MemoryResource {
    fn allocate(&mut self, bytes: usize, alignment: usize) -> Result<NonNull<u8>, AllocError>;

    fn deallocate(&mut self, ptr: NonNull<u8>, bytes: usize, alignment: usize);

    fn is_equal(&self, other: &dyn MemoryResource) -> bool;

    /// Convenience matching C++ `memory_resource::allocate` with `Layout`.
    fn allocate_layout(&mut self, layout: Layout) -> Result<NonNull<u8>, AllocError> {
        self.allocate(layout.size(), layout.align())
    }

    fn deallocate_layout(&mut self, ptr: NonNull<u8>, layout: Layout) {
        self.deallocate(ptr, layout.size(), layout.align());
    }
}

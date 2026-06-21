use std::alloc::Layout;
use std::ptr::NonNull;

use crate::alignment::{align_forward, is_power_of_two};
use crate::error::AllocError;
use crate::memory_resource::MemoryResource;

#[derive(Debug, Default, Clone, Copy)]
pub struct ArenaStats {
    pub allocation_count: u64,
    pub bytes_requested: u64,
    pub peak_used_bytes: u64,
}

pub struct ArenaResource {
    storage: Box<[u8]>,
    base: usize,
    cursor: usize,
    end: usize,
    stats: ArenaStats,
}

impl ArenaResource {
    pub fn new(capacity_bytes: usize) -> Result<Self, AllocError> {
        if capacity_bytes == 0 {
            return Err(AllocError::InvalidArgument);
        }
        let storage = vec![0u8; capacity_bytes].into_boxed_slice();
        let base = storage.as_ptr() as usize;
        Ok(Self {
            storage,
            base,
            cursor: base,
            end: base + capacity_bytes,
            stats: ArenaStats::default(),
        })
    }

    pub fn reset(&mut self) {
        self.cursor = self.base;
    }

    pub fn capacity(&self) -> usize {
        self.storage.len()
    }

    pub fn used(&self) -> usize {
        self.cursor - self.base
    }

    pub fn remaining(&self) -> usize {
        self.end - self.cursor
    }

    pub fn stats(&self) -> &ArenaStats {
        &self.stats
    }

    pub fn create<T>(&mut self, value: T) -> Result<&mut T, AllocError> {
        let layout = Layout::new::<T>();
        let ptr = self.allocate(layout.size(), layout.align())?;
        unsafe {
            (ptr.as_ptr() as *mut T).write(value);
            Ok(&mut *ptr.as_ptr().cast::<T>())
        }
    }

    pub unsafe fn destroy<T>(&mut self, object: *mut T) {
        if !object.is_null() {
            object.drop_in_place();
        }
    }
}

impl MemoryResource for ArenaResource {
    fn allocate(&mut self, bytes: usize, alignment: usize) -> Result<NonNull<u8>, AllocError> {
        if bytes == 0 {
            return Ok(NonNull::new(self.cursor as *mut u8).unwrap());
        }

        if !is_power_of_two(alignment) {
            return Err(AllocError::InvalidAlignment);
        }

        let aligned = align_forward(self.cursor, alignment);
        let padding = aligned - self.cursor;

        if padding > self.remaining() || bytes > self.remaining() - padding {
            return Err(AllocError::OutOfMemory);
        }

        let result = aligned;
        self.cursor = result + bytes;

        self.stats.allocation_count += 1;
        self.stats.bytes_requested += bytes as u64;
        self.stats.peak_used_bytes = self.stats.peak_used_bytes.max(self.used() as u64);

        NonNull::new(result as *mut u8).ok_or(AllocError::OutOfMemory)
    }

    fn deallocate(&mut self, _ptr: NonNull<u8>, _bytes: usize, _alignment: usize) {
        // Monotonic arena: release via reset() or Drop.
    }

    fn is_equal(&self, other: &dyn MemoryResource) -> bool {
        std::ptr::eq(self as &dyn MemoryResource, other)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn is_aligned(ptr: *const u8, alignment: usize) -> bool {
        (ptr as usize) % alignment == 0
    }

    #[test]
    fn allocation_bumps_cursor() {
        let mut arena = ArenaResource::new(256).unwrap();
        let first = arena.allocate(16, 8).unwrap();
        let second = arena.allocate(32, 16).unwrap();
        assert_ne!(first, second);
        assert!(is_aligned(first.as_ptr(), 8));
        assert!(is_aligned(second.as_ptr(), 16));
        assert!(arena.used() >= 48);
        assert_eq!(arena.stats().allocation_count, 2);
        assert_eq!(arena.stats().bytes_requested, 48);
    }

    #[test]
    fn reset_rewinds_cursor() {
        let mut arena = ArenaResource::new(128).unwrap();
        let first = arena.allocate(32, 8).unwrap();
        assert!(arena.used() >= 32);
        arena.reset();
        assert_eq!(arena.used(), 0);
        let after = arena.allocate(32, 8).unwrap();
        assert_eq!(first, after);
    }

    #[test]
    fn exhaustion_returns_error() {
        let mut arena = ArenaResource::new(32).unwrap();
        arena.allocate(32, 8).unwrap();
        assert!(matches!(
            arena.allocate(1, 8),
            Err(AllocError::OutOfMemory)
        ));
    }
}

use std::alloc::Layout;
use std::mem::{align_of, size_of};
use std::ptr::NonNull;

use crate::alignment::{align_forward, is_power_of_two, round_up, system_page_size};
use crate::error::AllocError;
use crate::memory_resource::MemoryResource;

pub const SLICE_ALIGNMENT: usize = 32;
pub const DEFAULT_SLICES_PER_BLOCK: usize = 512;

#[derive(Debug, Default, Clone, Copy)]
pub struct MemoryPoolStats {
    pub allocation_count: u64,
    pub deallocation_count: u64,
    pub block_count: u64,
    pub internal_waste_bytes: u64,
}

struct FreeNode {
    next: *mut FreeNode,
}

pub struct MemoryPool {
    object_size: usize,
    slice_size: usize,
    slices_per_block: usize,
    page_size: usize,
    free_list: *mut FreeNode,
    live_count: usize,
    total_slots: usize,
    stats: MemoryPoolStats,
    /// Owns page-aligned slabs; free-list nodes point into these buffers.
    blocks: Vec<Box<[u8]>>,
}

// SAFETY: free list nodes only point within owned block storage.
unsafe impl Send for MemoryPool {}
unsafe impl Sync for MemoryPool {}

impl MemoryPool {
    pub fn new(object_size: usize, slices_per_block: usize) -> Result<Self, AllocError> {
        if object_size == 0 || slices_per_block == 0 {
            return Err(AllocError::InvalidArgument);
        }
        let page_size = system_page_size()?;
        let slice_size = round_up(object_size, SLICE_ALIGNMENT);
        let mut pool = Self {
            object_size,
            slice_size,
            slices_per_block,
            page_size,
            free_list: std::ptr::null_mut(),
            live_count: 0,
            total_slots: 0,
            stats: MemoryPoolStats {
                internal_waste_bytes: (slice_size - object_size) as u64,
                ..Default::default()
            },
            blocks: Vec::new(),
        };
        pool.grow_block()?;
        Ok(pool)
    }

    pub fn object_size(&self) -> usize {
        self.object_size
    }

    pub fn slice_size(&self) -> usize {
        self.slice_size
    }

    pub fn live_count(&self) -> usize {
        self.live_count
    }

    pub fn free_count(&self) -> usize {
        self.total_slots - self.live_count
    }

    pub fn capacity(&self) -> usize {
        self.total_slots
    }

    pub fn internal_waste_per_slice(&self) -> usize {
        self.slice_size - self.object_size
    }

    pub fn stats(&self) -> &MemoryPoolStats {
        &self.stats
    }

    /// Total bytes reserved across all pool blocks (backing storage).
    pub fn reserved_bytes(&self) -> usize {
        self.blocks.iter().map(|block| block.len()).sum()
    }

    pub fn create<T>(&mut self, value: T) -> Result<&mut T, AllocError> {
        let layout = Layout::new::<T>();
        if layout.size() > self.object_size || layout.align() > SLICE_ALIGNMENT {
            return Err(AllocError::OutOfMemory);
        }
        let ptr = self.allocate(layout.size(), layout.align())?;
        unsafe {
            (ptr.as_ptr() as *mut T).write(value);
            Ok(&mut *ptr.as_ptr().cast::<T>())
        }
    }

    pub unsafe fn destroy<T>(&mut self, object: *mut T) {
        if object.is_null() {
            return;
        }
        object.drop_in_place();
        self.deallocate(
            NonNull::new_unchecked(object as *mut u8),
            size_of::<T>(),
            align_of::<T>(),
        );
    }

    fn grow_block(&mut self) -> Result<(), AllocError> {
        let raw_block_bytes = self.slice_size * self.slices_per_block;
        let block_bytes = round_up(raw_block_bytes, self.page_size);
        let allocation_bytes = block_bytes + SLICE_ALIGNMENT - 1;

        let allocation = vec![0u8; allocation_bytes].into_boxed_slice();
        let alloc_ptr = allocation.as_ptr() as usize;
        let base = align_forward(alloc_ptr, SLICE_ALIGNMENT);
        let usable_bytes = allocation_bytes - (base - alloc_ptr);
        let slots_in_block = usable_bytes / self.slice_size;

        let mut free_list = self.free_list;
        for slot in 0..slots_in_block {
            let node_ptr = (base + slot * self.slice_size) as *mut FreeNode;
            unsafe {
                (*node_ptr).next = free_list;
            }
            free_list = node_ptr;
        }
        self.free_list = free_list;
        self.total_slots += slots_in_block;
        self.stats.block_count += 1;
        self.blocks.push(allocation);
        Ok(())
    }
}

impl MemoryResource for MemoryPool {
    fn allocate(&mut self, bytes: usize, alignment: usize) -> Result<NonNull<u8>, AllocError> {
        if bytes == 0 {
            return Ok(NonNull::dangling());
        }

        if bytes > self.object_size
            || alignment > SLICE_ALIGNMENT
            || !is_power_of_two(alignment)
        {
            return Err(AllocError::OutOfMemory);
        }

        if self.free_list.is_null() {
            self.grow_block()?;
        }

        let node = self.free_list;
        unsafe {
            self.free_list = (*node).next;
        }

        self.live_count += 1;
        self.stats.allocation_count += 1;

        NonNull::new(node as *mut u8).ok_or(AllocError::OutOfMemory)
    }

    fn deallocate(&mut self, ptr: NonNull<u8>, bytes: usize, alignment: usize) {
        if bytes > self.object_size || alignment > SLICE_ALIGNMENT {
            return;
        }
        let node = ptr.as_ptr() as *mut FreeNode;
        unsafe {
            (*node).next = self.free_list;
        }
        self.free_list = node;
        self.live_count -= 1;
        self.stats.deallocation_count += 1;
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

    struct Bullet {
        id: i32,
    }

    crate::mempool_declare!(Bullet);

    #[test]
    fn slices_are_32_byte_aligned() {
        let mut pool = MemoryPool::new(78, DEFAULT_SLICES_PER_BLOCK).unwrap();
        assert_eq!(pool.slice_size(), 96);
        let first = pool.allocate(78, 32).unwrap();
        let second = pool.allocate(78, 32).unwrap();
        assert!(is_aligned(first.as_ptr(), SLICE_ALIGNMENT));
        assert!(is_aligned(second.as_ptr(), SLICE_ALIGNMENT));
        pool.deallocate(first, 78, 32);
        pool.deallocate(second, 78, 32);
    }

    #[test]
    fn alloc_and_free_reuse_slices() {
        let mut pool = MemoryPool::new(32, DEFAULT_SLICES_PER_BLOCK).unwrap();
        let first = pool.allocate(32, 16).unwrap();
        pool.deallocate(first, 32, 16);
        let reused = pool.allocate(32, 16).unwrap();
        assert_eq!(first, reused);
        assert_eq!(pool.live_count(), 1);
        pool.deallocate(reused, 32, 16);
        assert_eq!(pool.live_count(), 0);
    }

    #[test]
    fn grows_when_exhausted() {
        let mut pool = MemoryPool::new(16, 4).unwrap();
        let initial = pool.capacity();
        let mut pointers = Vec::new();
        for _ in 0..=initial {
            pointers.push(pool.allocate(16, 16).unwrap());
        }
        assert!(pool.capacity() > initial);
        assert_eq!(pool.live_count(), initial + 1);
        assert!(pool.stats().block_count >= 2);
        for ptr in pointers {
            pool.deallocate(ptr, 16, 16);
        }
    }

    #[test]
    fn create_and_destroy_objects() {
        let mut pool = MemoryPool::new(size_of::<i32>(), DEFAULT_SLICES_PER_BLOCK).unwrap();
        let value = pool.create(42i32).unwrap();
        assert_eq!(*value, 42);
        let ptr = value as *mut i32;
        unsafe { pool.destroy(ptr) };
        assert_eq!(pool.live_count(), 0);
    }

    #[test]
    fn class_specific_pool_macro() {
        let bullet = Bullet::allocate_in_pool();
        unsafe {
            (*bullet).id = 7;
            assert_eq!((*bullet).id, 7);
            Bullet::deallocate_in_pool(bullet);
        }
    }
}

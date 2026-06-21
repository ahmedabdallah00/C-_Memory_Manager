use std::alloc::Layout;
use std::ptr::NonNull;

use crate::alignment::{align_forward, is_power_of_two, round_up, system_page_size};
use crate::error::AllocError;
use crate::memory_resource::MemoryResource;
use crate::types::gib;

pub const DEFAULT_RESERVE_SIZE: usize = gib(1);
pub const MINIMUM_ALIGNMENT: usize = 16;

#[derive(Debug, Default, Clone, Copy)]
pub struct HybridArenaStats {
    pub allocation_count: u64,
    pub bytes_requested: u64,
    pub peak_used_bytes: u64,
    pub commit_count: u64,
}

pub struct HybridArena {
    base: *mut u8,
    cursor: usize,
    committed_end: usize,
    end: usize,
    reserve_bytes: usize,
    page_size: usize,
    stats: HybridArenaStats,
}

impl HybridArena {
    pub fn new(reserve_bytes: usize) -> Result<Self, AllocError> {
        if reserve_bytes == 0 {
            return Err(AllocError::InvalidArgument);
        }
        let page_size = system_page_size()?;
        let reserve_bytes = round_up(reserve_bytes, page_size);
        let base = reserve_virtual_memory(reserve_bytes)?;
        let base_addr = base as usize;
        Ok(Self {
            base,
            cursor: base_addr,
            committed_end: base_addr,
            end: base_addr + reserve_bytes,
            reserve_bytes,
            page_size,
            stats: HybridArenaStats::default(),
        })
    }

    pub fn with_default_reserve() -> Result<Self, AllocError> {
        Self::new(DEFAULT_RESERVE_SIZE)
    }

    pub fn reset(&mut self) {
        self.cursor = self.base as usize;
    }

    pub fn capacity(&self) -> usize {
        self.reserve_bytes
    }

    pub fn used(&self) -> usize {
        self.cursor - (self.base as usize)
    }

    pub fn remaining(&self) -> usize {
        self.end - self.cursor
    }

    pub fn committed(&self) -> usize {
        self.committed_end - (self.base as usize)
    }

    pub fn page_size(&self) -> usize {
        self.page_size
    }

    pub fn stats(&self) -> &HybridArenaStats {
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

    fn commit_until(&mut self, cursor_end: usize) -> Result<(), AllocError> {
        if cursor_end <= self.committed_end {
            return Ok(());
        }
        let base = self.base as usize;
        let required = cursor_end - base;
        let commit_size = round_up(required, self.page_size);
        let new_committed_end = base + commit_size;
        let commit_len = new_committed_end - self.committed_end;
        commit_virtual_memory(self.committed_end as *mut u8, commit_len)?;
        self.committed_end = new_committed_end;
        self.stats.commit_count += 1;
        Ok(())
    }
}

impl MemoryResource for HybridArena {
    fn allocate(&mut self, bytes: usize, alignment: usize) -> Result<NonNull<u8>, AllocError> {
        if bytes == 0 {
            return Ok(NonNull::new(self.cursor as *mut u8).unwrap());
        }

        let effective_alignment = alignment.max(MINIMUM_ALIGNMENT);
        if !is_power_of_two(effective_alignment) {
            return Err(AllocError::InvalidAlignment);
        }

        let aligned = align_forward(self.cursor, effective_alignment);
        let padding = aligned - self.cursor;

        if padding > self.remaining() || bytes > self.remaining() - padding {
            return Err(AllocError::OutOfMemory);
        }

        let result = aligned;
        let next_cursor = result + bytes;
        self.commit_until(next_cursor)?;
        self.cursor = next_cursor;

        self.stats.allocation_count += 1;
        self.stats.bytes_requested += bytes as u64;
        self.stats.peak_used_bytes = self.stats.peak_used_bytes.max(self.used() as u64);

        NonNull::new(result as *mut u8).ok_or(AllocError::OutOfMemory)
    }

    fn deallocate(&mut self, _ptr: NonNull<u8>, _bytes: usize, _alignment: usize) {}

    fn is_equal(&self, other: &dyn MemoryResource) -> bool {
        std::ptr::eq(self as &dyn MemoryResource, other)
    }
}

impl Drop for HybridArena {
    fn drop(&mut self) {
        release_virtual_memory(self.base, self.reserve_bytes);
    }
}

fn reserve_virtual_memory(bytes: usize) -> Result<*mut u8, AllocError> {
    #[cfg(windows)]
    {
        use windows_sys::Win32::System::Memory::{VirtualAlloc, MEM_RESERVE, PAGE_READWRITE};
        let memory = unsafe { VirtualAlloc(None, bytes, MEM_RESERVE, PAGE_READWRITE) };
        if memory.is_null() {
            return Err(AllocError::OutOfMemory);
        }
        Ok(memory as *mut u8)
    }

    #[cfg(not(windows))]
    {
        let memory = unsafe {
            libc::mmap(
                std::ptr::null_mut(),
                bytes,
                libc::PROT_NONE,
                libc::MAP_PRIVATE | libc::MAP_ANONYMOUS,
                -1,
                0,
            )
        };
        if memory == libc::MAP_FAILED {
            return Err(AllocError::OutOfMemory);
        }
        Ok(memory as *mut u8)
    }
}

fn release_virtual_memory(base: *mut u8, bytes: usize) {
    if base.is_null() {
        return;
    }
    #[cfg(windows)]
    {
        use windows_sys::Win32::System::Memory::{VirtualFree, MEM_RELEASE};
        unsafe {
            let _ = VirtualFree(base as _, 0, MEM_RELEASE);
        }
        let _ = bytes;
    }

    #[cfg(not(windows))]
    {
        unsafe {
            libc::munmap(base as *mut libc::c_void, bytes);
        }
    }
}

fn commit_virtual_memory(start: *mut u8, bytes: usize) -> Result<(), AllocError> {
    if bytes == 0 {
        return Ok(());
    }

    #[cfg(windows)]
    {
        use windows_sys::Win32::System::Memory::{VirtualAlloc, MEM_COMMIT, PAGE_READWRITE};
        let memory = unsafe { VirtualAlloc(Some(start as _), bytes, MEM_COMMIT, PAGE_READWRITE) };
        if memory.is_null() {
            return Err(AllocError::OutOfMemory);
        }
        Ok(())
    }

    #[cfg(not(windows))]
    {
        if unsafe { libc::mprotect(start as *mut libc::c_void, bytes, libc::PROT_READ | libc::PROT_WRITE) }
            != 0
        {
            return Err(AllocError::OutOfMemory);
        }
        Ok(())
    }
}

#[repr(C, align(64))]
pub struct WideSensorPacket {
    pub payload: [u8; 64],
}

#[cfg(test)]
mod tests {
    use super::*;

    fn is_aligned_ptr(ptr: *const u8, alignment: usize) -> bool {
        (ptr as usize) % alignment == 0
    }

    #[test]
    fn commits_pages_as_cursor_moves() {
        let mut arena = HybridArena::new(64 * 1024).unwrap();
        assert_eq!(arena.committed(), 0);

        let first = arena.allocate(32, 8).unwrap();
        assert!(is_aligned_ptr(first.as_ptr(), MINIMUM_ALIGNMENT));
        assert_eq!(arena.used(), 32);
        assert!(arena.committed() >= arena.page_size());
        assert_eq!(arena.stats().commit_count, 1);

        arena.allocate(arena.page_size(), 16).unwrap();
        assert!(arena.committed() >= arena.page_size() * 2);
    }

    #[test]
    fn reset_rewinds_without_releasing_committed() {
        let mut arena = HybridArena::new(64 * 1024).unwrap();
        let first = arena.allocate(128, 16).unwrap();
        let committed = arena.committed();
        arena.reset();
        assert_eq!(arena.used(), 0);
        assert_eq!(arena.committed(), committed);
        let after = arena.allocate(128, 16).unwrap();
        assert_eq!(first, after);
    }

    #[test]
    fn supports_over_aligned_objects() {
        let mut arena = HybridArena::new(64 * 1024).unwrap();
        let packet = arena.create(WideSensorPacket { payload: [0; 64] }).unwrap();
        assert!(is_aligned_ptr(
            packet as *const _ as *const u8,
            std::mem::align_of::<WideSensorPacket>()
        ));
    }

    #[test]
    fn exhaustion_returns_error() {
        let mut arena = HybridArena::new(4096).unwrap();
        arena.allocate(arena.capacity(), 16).unwrap();
        assert!(matches!(
            arena.allocate(1, 16),
            Err(AllocError::OutOfMemory)
        ));
    }
}

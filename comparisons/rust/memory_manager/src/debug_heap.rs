use std::mem::size_of;
use std::ptr::NonNull;
use std::sync::Mutex;

use crate::alignment::is_power_of_two;
use crate::debug_config::debug_heap_tracking_enabled;
use crate::error::AllocError;
use crate::memory_resource::MemoryResource;

pub const K_SIGNATURE: i32 = 0x4D45_4D48; // 'MEMH'
pub const K_END_MARKER: i32 = 0xDEAD_BEEF_u32 as i32;
pub const K_HEADER_SIZE: usize = 40;
pub const K_GUARD_SIZE: usize = size_of::<i32>();

#[derive(Debug, Default, Clone, Copy)]
pub struct DebugHeapStats {
    pub allocation_count: u64,
    pub deallocation_count: u64,
    pub current_bytes: u64,
    pub peak_bytes: u64,
    pub live_allocations: u64,
}

#[repr(C)]
struct AllocHeader {
    signature: i32,
    alloc_num: i32,
    size: i32,
    reserved: i32,
    heap: usize,
    next: *mut AllocHeader,
    prev: *mut AllocHeader,
}

const _: () = assert!(size_of::<AllocHeader>() == K_HEADER_SIZE);

static NEXT_ALLOC_NUM: Mutex<i32> = Mutex::new(1);
static REGISTERED_HEAPS: Mutex<Vec<usize>> = Mutex::new(Vec::new());

fn tracking_enabled() -> bool {
    debug_heap_tracking_enabled()
}

fn total_allocation_size(bytes: usize) -> usize {
    K_HEADER_SIZE + bytes + K_GUARD_SIZE
}

pub struct DebugHeap {
    name: String,
    stats: DebugHeapStats,
    head: *mut AllocHeader,
    tail: *mut AllocHeader,
    registered: bool,
}

impl DebugHeap {
    pub fn new(name: impl Into<String>) -> Self {
        Self {
            name: name.into(),
            stats: DebugHeapStats::default(),
            head: std::ptr::null_mut(),
            tail: std::ptr::null_mut(),
            registered: false,
        }
    }

    fn ensure_registered(&mut self) {
        if tracking_enabled() && !self.registered {
            register_debug_heap(self);
            self.registered = true;
        }
    }

    pub fn allocate(&mut self, bytes: usize, alignment: usize) -> Result<NonNull<u8>, AllocError> {
        if bytes == 0 {
            return Ok(NonNull::dangling());
        }

        self.ensure_registered();

        if tracking_enabled() {
            if !is_power_of_two(alignment) || alignment > 32 {
                return Err(AllocError::InvalidAlignment);
            }

            let block_bytes = total_allocation_size(bytes);
            let block = unsafe { libc::malloc(block_bytes) as *mut u8 };
            if block.is_null() {
                return Err(AllocError::OutOfMemory);
            }

            let header = block as *mut AllocHeader;
            let alloc_num = {
                let mut next = NEXT_ALLOC_NUM.lock().unwrap();
                let num = *next;
                *next += 1;
                num
            };

            unsafe {
                (*header).signature = K_SIGNATURE;
                (*header).alloc_num = alloc_num;
                (*header).size = bytes as i32;
                (*header).heap = self as *mut DebugHeap as usize;
                (*header).next = std::ptr::null_mut();
                (*header).prev = std::ptr::null_mut();
            }

            let user = unsafe { block.add(K_HEADER_SIZE) };
            unsafe {
                std::ptr::write_unaligned(guard_from_user_memory(user, bytes), K_END_MARKER);
            }
            self.link_allocation(header);

            self.stats.allocation_count += 1;
            self.stats.live_allocations += 1;
            self.stats.current_bytes += bytes as u64;
            self.stats.peak_bytes = self.stats.peak_bytes.max(self.stats.current_bytes);

            NonNull::new(user).ok_or(AllocError::OutOfMemory)
        } else {
            let block = unsafe { libc::malloc(bytes) as *mut u8 };
            if block.is_null() {
                return Err(AllocError::OutOfMemory);
            }
            self.stats.allocation_count += 1;
            self.stats.live_allocations += 1;
            self.stats.current_bytes += bytes as u64;
            self.stats.peak_bytes = self.stats.peak_bytes.max(self.stats.current_bytes);
            NonNull::new(block).ok_or(AllocError::OutOfMemory)
        }
    }

    pub fn deallocate(&mut self, pointer: *mut u8) {
        if pointer.is_null() {
            return;
        }

        if tracking_enabled() {
            let header = header_from_pointer(pointer);
            unsafe {
                if (*header).signature != K_SIGNATURE {
                    eprintln!(
                        "[DebugHeap] Invalid delete: bad signature on heap '{}'",
                        self.name
                    );
                    std::process::abort();
                }
                let size = (*header).size as usize;
                if std::ptr::read_unaligned(guard_from_user_memory(pointer, size)) != K_END_MARKER {
                    eprintln!(
                        "[DebugHeap] Buffer overrun on heap '{}' (alloc #{}, size {})",
                        self.name,
                        (*header).alloc_num,
                        (*header).size
                    );
                    std::process::abort();
                }
                let freed_bytes = (*header).size as u64;
                self.unlink_allocation(header);
                self.stats.deallocation_count += 1;
                self.stats.live_allocations -= 1;
                self.stats.current_bytes -= freed_bytes;
                libc::free(header as *mut libc::c_void);
            }
        } else {
            unsafe {
                libc::free(pointer as *mut libc::c_void);
            }
            self.stats.deallocation_count += 1;
            if self.stats.live_allocations > 0 {
                self.stats.live_allocations -= 1;
            }
        }
    }

    pub fn bookmark(&self) -> i32 {
        if tracking_enabled() {
            *NEXT_ALLOC_NUM.lock().unwrap()
        } else {
            0
        }
    }

    pub fn report_leaks(&self, bookmark_start: i32, bookmark_end: i32) {
        if !tracking_enabled() {
            println!(
                "[DebugHeap] Leak reporting disabled in Release build for '{}'",
                self.name
            );
            return;
        }

        let mut leak_count = 0usize;
        let mut header = self.head;
        while !header.is_null() {
            unsafe {
                if (*header).alloc_num >= bookmark_start && (*header).alloc_num < bookmark_end {
                    if leak_count == 0 {
                        println!("[DebugHeap] Leak report for '{}'", self.name);
                    }
                    println!(
                        "  alloc #{}, size {} bytes",
                        (*header).alloc_num,
                        (*header).size
                    );
                    leak_count += 1;
                }
                header = (*header).next;
            }
        }

        if leak_count == 0 {
            println!(
                "[DebugHeap] No leaks in '{}' between bookmarks {} and {}",
                self.name, bookmark_start, bookmark_end
            );
        }
    }

    pub fn name(&self) -> &str {
        &self.name
    }

    pub fn stats(&self) -> &DebugHeapStats {
        &self.stats
    }

    fn link_allocation(&mut self, header: *mut AllocHeader) {
        if !tracking_enabled() {
            return;
        }
        unsafe {
            if self.head.is_null() {
                self.head = header;
                self.tail = header;
                return;
            }
            (*self.tail).next = header;
            (*header).prev = self.tail;
            self.tail = header;
        }
    }

    fn unlink_allocation(&mut self, header: *mut AllocHeader) {
        if !tracking_enabled() {
            return;
        }
        unsafe {
            if !(*header).prev.is_null() {
                (*(*header).prev).next = (*header).next;
            } else {
                self.head = (*header).next;
            }
            if !(*header).next.is_null() {
                (*(*header).next).prev = (*header).prev;
            } else {
                self.tail = (*header).prev;
            }
            (*header).next = std::ptr::null_mut();
            (*header).prev = std::ptr::null_mut();
        }
    }
}

impl Drop for DebugHeap {
    fn drop(&mut self) {
        if self.registered {
            unregister_debug_heap(self);
        }
    }
}

fn header_from_pointer(pointer: *mut u8) -> *mut AllocHeader {
    unsafe { pointer.sub(K_HEADER_SIZE) as *mut AllocHeader }
}

unsafe fn guard_from_user_memory(user: *mut u8, size: usize) -> *mut i32 {
    user.add(size) as *mut i32
}

pub struct DebugMemoryResource<'a> {
    heap: &'a mut DebugHeap,
}

impl<'a> DebugMemoryResource<'a> {
    pub fn new(heap: &'a mut DebugHeap) -> Self {
        Self { heap }
    }

    pub fn heap(&self) -> &DebugHeap {
        self.heap
    }

    pub fn heap_mut(&mut self) -> &mut DebugHeap {
        self.heap
    }
}

impl MemoryResource for DebugMemoryResource<'_> {
    fn allocate(&mut self, bytes: usize, alignment: usize) -> Result<NonNull<u8>, AllocError> {
        self.heap.allocate(bytes, alignment)
    }

    fn deallocate(&mut self, ptr: NonNull<u8>, _bytes: usize, _alignment: usize) {
        self.heap.deallocate(ptr.as_ptr());
    }

    fn is_equal(&self, other: &dyn MemoryResource) -> bool {
        std::ptr::eq(
            other as *const dyn MemoryResource,
            self as *const dyn MemoryResource,
        )
    }
}

pub fn get_memory_bookmark() -> i32 {
    if tracking_enabled() {
        *NEXT_ALLOC_NUM.lock().unwrap()
    } else {
        0
    }
}

pub fn report_memory_leaks(bookmark_start: i32, bookmark_end: i32) {
    if !tracking_enabled() {
        println!("[DebugHeap] Leak reporting disabled in Release build");
        return;
    }

    let ids = REGISTERED_HEAPS.lock().unwrap().clone();
    for id in ids {
        let heap = id as *mut DebugHeap;
        unsafe {
            (*heap).report_leaks(bookmark_start, bookmark_end);
        }
    }
}

fn register_debug_heap(heap: &DebugHeap) {
    let id = heap as *const DebugHeap as usize;
    REGISTERED_HEAPS.lock().unwrap().push(id);
}

fn unregister_debug_heap(heap: &DebugHeap) {
    let id = heap as *const DebugHeap as usize;
    REGISTERED_HEAPS.lock().unwrap().retain(|&x| x != id);
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::{Mutex, MutexGuard};

    static TEST_SERIAL: Mutex<()> = Mutex::new(());

    fn serial() -> MutexGuard<'static, ()> {
        TEST_SERIAL.lock().unwrap()
    }

    #[test]
    fn allocation_tracks_stats() {
        let _guard = serial();
        let mut heap = DebugHeap::new("TestHeap");
        let block = heap.allocate(64, 16).unwrap();
        assert_eq!(heap.stats().allocation_count, 1);
        assert_eq!(heap.stats().live_allocations, 1);
        assert_eq!(heap.stats().current_bytes, 64);
        heap.deallocate(block.as_ptr());
        assert_eq!(heap.stats().deallocation_count, 1);
        assert_eq!(heap.stats().live_allocations, 0);
        assert_eq!(heap.stats().current_bytes, 0);
    }

    #[test]
    fn bookmark_reports_leaks() {
        let _guard = serial();
        let mut heap = DebugHeap::new("LevelHeap");
        let level_start = get_memory_bookmark();
        let leaked = heap.allocate(32, 16).unwrap();
        let temporary = heap.allocate(16, 16).unwrap();
        let _ = leaked;
        let level_end = get_memory_bookmark();
        heap.deallocate(temporary.as_ptr());
        report_memory_leaks(level_start, level_end);
        assert_eq!(heap.stats().live_allocations, 1);
        heap.deallocate(leaked.as_ptr());
        assert_eq!(heap.stats().live_allocations, 0);
    }

    #[test]
    fn header_lives_before_user_pointer() {
        let _guard = serial();
        let mut heap = DebugHeap::new("LayoutHeap");
        let user = heap.allocate(24, 8).unwrap();
        let user_addr = user.as_ptr() as usize;
        let header_addr = user_addr - K_HEADER_SIZE;
        assert_eq!(header_addr % 8, 0);
        heap.deallocate(user.as_ptr());
    }
}

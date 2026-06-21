use crate::error::AllocError;
use crate::types::kib;

#[inline(always)]
pub const fn is_power_of_two(value: usize) -> bool {
    value != 0 && (value & (value - 1)) == 0
}

#[inline(always)]
pub const fn round_up(value: usize, alignment: usize) -> usize {
    let mask = alignment - 1;
    (value + mask) & !mask
}

#[inline(always)]
pub const fn align_up(value: usize, alignment: usize) -> usize {
    round_up(value, alignment)
}

#[inline(always)]
pub const fn align_forward(address: usize, alignment: usize) -> usize {
    let mask = alignment - 1;
    (address + mask) & !mask
}

pub fn system_page_size() -> Result<usize, AllocError> {
    #[cfg(windows)]
    {
        use windows_sys::Win32::System::SystemInformation::{GetSystemInfo, SYSTEM_INFO};
        let mut info = SYSTEM_INFO::default();
        unsafe { GetSystemInfo(&mut info) };
        let page = info.dwPageSize as usize;
        if page == 0 {
            return Err(AllocError::OutOfMemory);
        }
        Ok(page)
    }

    #[cfg(not(windows))]
    {
        let page = unsafe { libc::sysconf(libc::_SC_PAGESIZE) };
        if page <= 0 {
            return Err(AllocError::OutOfMemory);
        }
        Ok(page as usize)
    }
}

/// Fallback when `sysconf` is unavailable (matches C++ manual demo).
pub const fn default_page_size() -> usize {
    kib(4)
}

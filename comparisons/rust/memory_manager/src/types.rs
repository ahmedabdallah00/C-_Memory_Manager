//! Fixed-width aliases and binary size units (parity with C++ `uxx` / `KIB` macros).

pub type U8 = u8;
pub type U16 = u16;
pub type U32 = u32;
pub type U64 = u64;
pub type I32 = i32;
pub type I64 = i64;

#[inline(always)]
pub const fn kib(n: usize) -> usize {
    n << 10
}

#[inline(always)]
pub const fn mib(n: usize) -> usize {
    n << 20
}

#[inline(always)]
pub const fn gib(n: usize) -> usize {
    n << 30
}

pub const PAGE_SIZE_4K: usize = kib(4);

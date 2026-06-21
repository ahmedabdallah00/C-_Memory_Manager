/// Mirrors C++ `MEMORY_MANAGER_DEBUG` / `debug_heap_tracking_enabled()`.
pub const fn debug_heap_tracking_enabled() -> bool {
    cfg!(all(
        any(debug_assertions, feature = "force-debug"),
        not(feature = "disable-debug")
    ))
}

//! Rust port of `libs/sf2`. The plugin still uses the C++ parser; the only C ABI
//! here is the parity dump in `include/x10_sf2_rs.h`, which is a test hook, not
//! a production API. It allocates its dump internally, so it is load-time only.

pub mod dump;
pub mod flatten;
pub mod reader;

#[cfg(test)]
mod tests;

/// Dumps `data` (see `dump::dump`), copies up to `capacity` bytes into `out` and
/// returns the full dump length. Call with a null `out` to size the buffer.
///
/// # Safety
/// `data` must be readable for `len` bytes unless `len` is 0. `out` must be null
/// or writable for `capacity` bytes. A null `data` with a non-zero `len` returns 0.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn x10_sf2_rs_dump(
    data: *const u8,
    len: usize,
    out: *mut u8,
    capacity: usize,
) -> usize {
    let input: &[u8] = if len == 0 {
        &[]
    } else if data.is_null() {
        return 0;
    } else {
        // SAFETY: non-null and, per the contract, readable for `len` bytes.
        unsafe { std::slice::from_raw_parts(data, len) }
    };
    let text = dump::dump(input);
    if !out.is_null() {
        let n = text.len().min(capacity);
        // SAFETY: `out` is writable for `capacity` >= n bytes and cannot overlap our own String.
        unsafe { std::ptr::copy_nonoverlapping(text.as_ptr(), out, n) };
    }
    text.len()
}

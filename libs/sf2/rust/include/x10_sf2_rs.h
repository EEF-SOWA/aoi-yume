#pragma once

/* C ABI of the Rust port in libs/sf2/rust. Test hook for the parity CTest only. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Reads and flattens an SF2 image, writes up to `capacity` bytes of its canonical
   text dump into `out` and returns the full length. Pass out = NULL to size it. */
size_t x10_sf2_rs_dump (const uint8_t* data, size_t len, char* out, size_t capacity);

#ifdef __cplusplus
}
#endif

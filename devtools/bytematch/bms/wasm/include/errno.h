#ifndef BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_ERRNO_H
#define BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_ERRNO_H

#include_next <errno.h>

// relocatable components cannot refer to an undefined TLS data segment.
#undef errno
#define errno (*__errno_location())

#endif // BMS_OSX_DEVTOOLS_BYTEMATCH_BMS_WASM_INCLUDE_ERRNO_H

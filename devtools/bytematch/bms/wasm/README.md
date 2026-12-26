# Experimental WASI build

The WASI build has its own CMake entry point and uses the existing macOS VPC project list. The native macOS build keeps its original entry point. This tree supports two separate command modules.

| Target | Contents | Host interface |
| --- | --- | --- |
| `bms-map` | VPK and BSP inspection, level geometry, displacement meshes, texture and lightmap loading, camera navigation | [map/host.h](map/host.h) |
| `bms` | Statically linked launcher, engine, client, server, VGUI, physics, materials and ToGL | [SDL2 imports](host-imports.txt) and [UDP](net.h) |

The map inspector can be used to validate an installation independently. The main engine is under development. A successful link does not establish that a host can render the menu, run a campaign or join a match. Keep the two executables separate.

## Build from the repository root

Use CMake 3.24 or newer, Ninja, Python 3 and a WASI SDK with Preview 1 threads, shared memory, wasm-ld, native exception handling and setjmp support. Tested with the Clang 23.1.6 WASI toolchain. Initialize the SIMDe submodule first. There are no configuration-time downloads.

```sh
git submodule update --init thirdparty/simde
sdk=/opt/wasi-sdk
build=/tmp/bms-wasi
cmake -S devtools/bytematch/bms/wasm -B "$build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$sdk/share/cmake/wasi-sdk-p1.cmake" \
    -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" --target bms-map
```

The full build additionally needs local source checkouts of FreeType, zlib, libpng and Mbed TLS 3.6. Pass the FreeType include directory with its sibling `src` tree intact. Set the other three paths to their source roots.

```sh
cmake -S devtools/bytematch/bms/wasm -B "$build" \
    -DBMS_FREETYPE_INCLUDE=/opt/src/freetype/include \
    -DBMS_ZLIB=/opt/src/zlib \
    -DBMS_PNG=/opt/src/libpng \
    -DBMS_MBEDTLS=/opt/src/mbedtls
cmake --build "$build" --target bms --parallel 8
```

`projects.py` selects libraries from [projects.json](../macos/build/projects.json). The engine assigns module-local symbols to each original shared library. `modules.py` preserves these boundaries during relocatable linking. The static factory registry resolves the resulting module names. The order of tier0 and vstdlib initialization matters. The original C++ libraries retain RTTI. Exception support is restricted to the libraries that require it. Steam services, the Qt frontend and VR are outside the WASI profile.

The WASI target builds the `vaudio_vorbis` factory with the repository's copy of stb_vorbis. The engine streams mono and stereo Ogg Vorbis packets from the game files and delivers mixed audio through SDL2. The native macOS build keeps its original Vorbis libraries.

## Host contract

Use a separate WASI Preview 1 instance per session. Both modules target wasm32 and use shared linear memory with a maximum of 2281701376 bytes. Support the exported memory and `wasi_thread_start` where present. Instantiate the WASI imports and invoke `_start` once. The full engine also needs `wasi.thread-spawn` and WebAssembly exception handling.

Mount the installed data read-only at `/data`. Preserve the original paths under `bms/`, `hl2/` and `platform/`, including the VPK index files and all referenced volumes. Add `bshift/` at the same level for the Workshop campaign. Provide a per-game writable `/saves` directory when available. Game content stays external to this repository.

For the full engine, provide the SDL2 calls in the `env` module, using the signatures from the bundled SDL2 headers. The linker fails on unexpected unresolved imports. The host must bridge SDL callbacks through the module's exported indirect function table. In particular `SDL_GL_GetProcAddress` must return a guest-callable table index with the correct function type. Native pointers cannot be passed through WASM. The graphics contract follows [ToGL](../../../../public/togl/linuxwin/glfuncs.h) and includes runtime extension checks. The host owns the display, audio, input and graphics device.

The four `bms_udp_v1` functions use nonblocking IPv4 datagrams. Handles are positive session-local integers. Addresses and ports are in host byte order. Reads return a byte count, zero when empty or a negative value on failure. The launcher selects the VGUI menu, 1920×1080, `sv_lan 1`, and the language given by `BMS_LANGUAGE=ru` or `en`. The English voice data is shared. The build does not import a Steam client. The campaign reader uses the bundled RapidJSON headers to adapt the current `campaigns/blackmesa.json` data to VGUI. By default the frontend shows the static menu artwork. A file named `bms_background` under `/saves` opts into loading the background level. Pass `-console` or create `/saves/bms_console` to open the console. To test a level directly, pass `+map` followed by a bare level name. The host can reject writes to `/saves`. User configuration will then be temporary.

The launcher defaults to 1920×1080. The optional `BMS_HEIGHT` environment variable selects 480, 720 or 1080 lines. Use the same dimensions for the SDL desktop mode and drawable. The helper `bms_video_size` in [bms_host.h](include/bms_host.h) returns 854×480, 1280×720 or 1920×1080. Scale the completed image to fit the host window. Set `BMS_QUALITY` to `low`, `medium`, `high` or `max` for a launch preset applied after the engine reads its configuration. An unset or unrecognized quality leaves the game settings in control.

The renderer scales the shadow atlas and tile sizes together to fit the reported texture size limit. Blue Shift uses a separate depth image that can be smaller than the color attachment. Limit writes to the intersection of the attachment dimensions. For a first check, start the first Blue Shift chapter and let the opening credits finish.

The optional `BMS_CPUS` and `BMS_CORES` values describe the logical and physical processors available to the guest. `BMS_WORKERS` accepts 1 through 10. The loader prepares particle inputs, BSP vertices and lighting metadata in independent jobs. Resource registration and rendering stay ordered. The default `BMS_WASI_OPTIMIZE_LOOPS=ON` selects speed optimization for math, physics, rendering, particle processing and resource lookup. The build keeps floating-point contraction disabled. Set this CMake option to `OFF` for the size-optimized baseline.

The WASI engine defaults to `host_thread_mode 1`. Once the local client and server are active, the engine can schedule the ordered server ticks as a job while the client renders. Source still synchronizes map loads, save restoration and the end of each server job. The native builds keep their original defaults.

The default weak `bms_host_event` implementation is empty. A statically linked adapter can implement the events declared in [bms_host.h](include/bms_host.h) for loading feedback and frame timing. Handle `BMS_AUDIO` on the mixer thread. Avoid GL calls from that callback. The optional XEN1 lookup tables contain immutable offsets and ordinals. If the table is absent, invalid or does not match the data, the guest uses the original loader.

The LAN dialog uses the application's UDP provider for IPv4 discovery on port 50489. The listen server answers queries while a local multiplayer level is active. The server page restricts the selection to deathmatch maps. Use only a trusted network and a host that isolates traffic by game, build and data version. The current offline build reaches map loading but fails the engine's key check when joining a match.

The inspector imports five `bms_map_v1` functions. Borrowed buffers are valid only during the call. After a reset, accept texture uploads and one triangle mesh, then draw the supplied batches and fill the input structure on every frame. Texture index zero is the lightmap. Return zero from `bms_frame` to exit. To open a specific level, pass a relative name such as `maps/bm_c1a0a.bsp` as the first argument. The embedded ZIP limit defaults to 512 MiB. Select 1–512 MiB with `-DBMS_PAK_LIMIT_MIB` or put the decimal value in `/saves/bms_pak_limit_mib.txt`. A bounded read window scales with the actual archive size.

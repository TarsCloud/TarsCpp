# TarsCpp with the unified compiler (preview)

Run from TarsCpp. On Windows install with `.\scripts\install-tarsc.ps1`.

```bash
set -e
unset TARSC_EXECUTABLE TARSC_BIN
sh scripts/install-tarsc.sh
cmake -P cmake/CheckTarsc.cmake
cmake -S . -B build-tarsc \
  -DONLY_LIB=OFF -DTARS_SSL=OFF -DTARS_MYSQL=OFF -DTARS_GZIP=OFF
cmake --build build-tarsc --target QuickStartDemoClient ProxyServerClient FRAMEWORK-PROTOCOL --parallel 3
```

## Compatibility and rollback

- The `tars2cpp` target remains available. The default is the verified host executable. The legacy `TARSC_BIN` variable is accepted. Conflicting overrides or invalid paths fail configuration.
- `tars2cpp --with-tars --header=servant --include=idl --dir=gen QueryF.tars` maps to `"$TARSC_EXECUTABLE" --compat=tars2cpp --with-tars --header=servant --include=idl --dir=gen QueryF.tars` in the same directory. The header prefix adds `servant/` to dependency includes. The include option locates IDLs.
- CMake uses `--dependency_out` for transitive inputs. Changing EndpointF.tars regenerates QueryF.h. Older Makefile generators watch IDLs under the declared roots.
- Native installs retain `tools/tars2cpp`. After relocating an SDK, include `makefile/tars-tools.cmake` from the new prefix and reconfigure. For cross builds, select a host executable explicitly. It is excluded from the target SDK.
- Unset overrides to search PATH and the shared cache. To roll back, restore the old release. With a preview SDK, pass `-DTARS2CPP=/absolute/path/to/legacy/tars2cpp` to use an older tool. See [native compatibility tools](README.md) for the packaged protoc sources.

Tests cover callbacks, promises, coroutine callbacks and C++ examples. Validate project-specific tracing, flags and binary compatibility before switching production builds.

For temporary SDK tests on macOS and Linux, stage component installs with `DESTDIR`. Legacy TarsProtocol also writes to `~/tarsproto/protocol` or `/home/tarsproto/protocol` outside the installation prefix.

From P5, native builds configured with tarsc also install tools/tars2node. Run `tars2node --client Hello.tars` to generate HelloProxy.js. Cross builds omit the host executable.

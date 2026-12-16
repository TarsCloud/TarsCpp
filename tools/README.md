# TarsCpp code generation tools

[Unified compiler guide](tarsc.md)

TarsCloud/protoc maintains the generators, grammar and parser. CMake verifies the bundled `tools/tarsc-compat.tar.gz` and builds it offline in the build tree. Use `-DTARSC_COMPAT_SOURCE_DIR=/path/to/protoc/compat/cpp` to develop against a local source checkout. Use `-DTARSC_REGENERATE_PARSER=OFF` without Flex/Bison. The optional plugin requires `-DTARS_PROTOBUF=ON` and the Protobuf dependencies.

Other than the removed Python and PHP tools, build targets and commands are unchanged. The parser library and headers install under lib and include/tarsparse. Native compatibility tools install under tools. Updating the system tarsc alone does not replace them.

| Legacy command | Scope |
| --- | --- |
| `tars2c --dir=gen Sample.tars` | Go `tarsc --c_out=gen Sample.tars` emits Sample.c and Sample.h for Tars_c.h and Tars_c.c. Supports --header, --include and --check-default=false |
| `tars2android --dir=gen Sample.tars` | Go tarsc emits Android Java structs, enums, constants and TUP codecs under prx.Demo. Keep an older SDK for Android RPC |
| `tars2case --json Sample.tars` or `tars2case --web Sample.tars` | Retain the legacy generator. Default .case, JSON and Web generation checked |
| `tarsmerge --out=merged.tars Box.tars` | P10 uses `tarsc merge --out=merged.tars Box.tars` with the same command alias |
| `tars2cs` and `tars2oc` | Go tarsc generates per-type codecs for Tup.Tars and TarsObjectV2.h respectively. Both omit RPC |
| `tools/tars2php` | The old C++ tool and pure PHP runtime were removed. Both Composer and standalone output use phptars `TARS_Struct`. Standalone files include the interface and proxy. Set the servant name in the client configuration |
| `pb2tarscpp` | Protobuf plugin for existing .proto workflows |
| `tars2cpp`, `tars2node` | Unified compiler aliases |
| `tools/tars2python` | The C++ generator was removed. The Python wheel still provides `tars2py` and `tars2python` for tars.kernel. Keep an older SDK for tars.__rpc or --base-package |

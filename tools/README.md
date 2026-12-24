# TarsCpp code generation tools

Follow the [TarsCpp build guide](tarsc.md) to install the pinned host compiler and set PATH. Run these commands in the directory containing `Hello.tars`.

```bash
tarsc --cpp_out=gen --manifest_out=gen/files.json Hello.tars
tarsc --cpp_out=os=true:models Hello.tars
tarsc --descriptor_set_out=hello.json --include_imports Hello.tars
```

The first command writes `gen/Hello.h` and a file manifest. The second generates types only for applications that need codecs. The third exports a JSON descriptor set including imported definitions.

Use `tarsc case --json Hello.tars` or `tarsc case --web Hello.tars` for RPC test data and `tarsc merge --out=merged.tars Hello.tars` to merge imports. Run `tarsc --list-langs` for other targets, such as `--c_out` for C and `--node_out` for Node.js.

For `.proto` files, configure TarsCpp with `-DTARS_PROTOBUF=ON` and invoke the `pb2tarscpp` plugin through Google `protoc`.

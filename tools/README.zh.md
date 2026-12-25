# TarsCpp 代码生成工具

在 [TarsCpp 构建指南](tarsc.zh.md) 中安装锁定的宿主机 `tarsc` 并设置 PATH。在包含 `Hello.tars` 的目录运行以下命令。

```bash
tarsc --cpp_out=gen --manifest_out=gen/files.json Hello.tars
tarsc --cpp_out=os=true:models Hello.tars
tarsc --descriptor_set_out=hello.json --include_imports Hello.tars
```

第一条命令生成 `gen/Hello.h` 和输出清单。第二条只生成数据类型，适合只需编解码的项目。第三条导出含引用的 JSON 描述文件。

用 `tarsc case --json Hello.tars` 或 `tarsc case --web Hello.tars` 生成接口测试数据。用 `tarsc merge --out=merged.tars Hello.tars` 合并引用。运行 `tarsc --list-langs` 查看其他语言目标，例如 C 使用 `--c_out`，Node.js 使用 `--node_out`。

处理 `.proto` 文件时，在 TarsCpp 构建中启用 `-DTARS_PROTOBUF=ON`，由 Google `protoc` 调用 `pb2tarscpp`。

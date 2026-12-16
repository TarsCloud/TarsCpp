# TarsCpp 代码生成工具

[统一编译器接入指南](tarsc.zh.md)

所有 Tars IDL 命令共用 tarsc。CMake 构建和安装旧命令别名。只有启用 TARS_PROTOBUF 时才解压并编译 pb2tarscpp 插件。

新版 SDK 不再提供 libtarsparse 和相关头文件。第三方 Makefile 请移除 -ltarsparse。直接调用旧解析器 API 的项目需要改用 tarsc 生成代码或读取描述文件，迁移前保留旧 SDK。请使用新构建目录及空安装目录，避免旧文件残留。

| 旧命令 | 处理方式 |
| --- | --- |
| `tars2c --dir=gen Sample.tars` | Go 版 `tarsc --c_out=gen Sample.tars` 生成 Sample.c 和 Sample.h。使用 Tars_c.h 和 Tars_c.c，支持 --header、--include 和 --check-default=false |
| `tars2android --dir=gen Sample.tars` | 使用 Go 版 tarsc 生成 Android Java 结构体、枚举、常量和 TUP 编解码。默认包为 prx.Demo。需要 Android RPC 的项目请保留旧 SDK |
| `tars2case --json Sample.tars` 或 `tars2case --web Sample.tars` | `tarsc case` 的别名，支持压测、JSON 和 Web 输出 |
| `tarsmerge --out=merged.tars Box.tars` | P10 保留命令，内部使用 `tarsc merge --out=merged.tars Box.tars` |
| `tars2cs` 和 `tars2oc` | Go 版 tarsc 按类型生成编解码，分别依赖 Tup.Tars 和 TarsObjectV2.h。均不生成 RPC |
| `tools/tars2php` | 旧 C++ 工具和纯 PHP 运行库已移除。Composer 与普通 CLI 均使用 phptars 的 `TARS_Struct`。普通模式将接口和代理写到同一文件，客户端需配置服务名 |
| `pb2tarscpp` | Protobuf 插件，原 .proto 流程不变 |
| `tars2cpp`、`tars2node` | 统一编译器别名 |
| `tools/tars2python` | 已移除旧 C++ 工具。Python wheel 仍提供 `tars2py` 和 `tars2python`，使用 tars.kernel。依赖 tars.__rpc 或 --base-package 的项目需保留旧版 SDK |

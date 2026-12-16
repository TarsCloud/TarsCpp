# TarsCpp 代码生成工具

[统一编译器接入指南](tarsc.zh.md)

除下表已移除的 Python 和 PHP 工具外，TarsCpp 保留构建目标和安装命令。生成器、语法文件和解析库统一由 TarsCloud/protoc 维护。CMake 校验随包的 `tools/tarsc-compat.tar.gz`，在构建目录解压并编译，不需要下载工具源码。可通过 `-DTARSC_COMPAT_SOURCE_DIR=/path/to/protoc/compat/cpp` 联调本地源码。缺少 Flex/Bison 时可指定 `-DTARSC_REGENERATE_PARSER=OFF`。Protobuf 插件仍需 `-DTARS_PROTOBUF=ON` 以及相应第三方依赖。

`tarsparse` 库和头文件仍安装在 lib 和 include/tarsparse。旧版 C++ 命令位于 tools。仅更新系统 tarsc 不会更换这些命令。

| 旧命令 | 处理方式 |
| --- | --- |
| `tars2c --dir=gen Sample.tars` | Go 版 `tarsc --c_out=gen Sample.tars` 生成 Sample.c 和 Sample.h。使用 Tars_c.h 和 Tars_c.c，支持 --header、--include 和 --check-default=false |
| `tars2android --dir=gen Sample.tars` | 使用 Go 版 tarsc 生成 Android Java 结构体、枚举、常量和 TUP 编解码。默认包为 prx.Demo。需要 Android RPC 的项目请保留旧 SDK |
| `tars2case --json Sample.tars` 或 `tars2case --web Sample.tars` | 已验证默认 .case、JSON 用例和 Web 用例输出，保留旧工具 |
| `tarsmerge --out=merged.tars Box.tars` | P10 保留命令，内部使用 `tarsc merge --out=merged.tars Box.tars` |
| `tars2cs` 和 `tars2oc` | Go 版 tarsc 按类型生成编解码，分别依赖 Tup.Tars 和 TarsObjectV2.h。均不生成 RPC |
| `tools/tars2php` | 旧 C++ 工具和纯 PHP 运行库已移除。Composer 与普通 CLI 均使用 phptars 的 `TARS_Struct`。普通模式将接口和代理写到同一文件，客户端需配置服务名 |
| `pb2tarscpp` | Protobuf 插件，原 .proto 流程不变 |
| `tars2cpp`、`tars2node` | 统一编译器别名 |
| `tools/tars2python` | 已移除旧 C++ 工具。Python wheel 仍提供 `tars2py` 和 `tars2python`，使用 tars.kernel。依赖 tars.__rpc 或 --base-package 的项目需保留旧版 SDK |

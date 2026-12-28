Tars整体介绍文档请阅读: https://tarscloud.gitbook.io/

> [使用 tarsc 构建 TarsCpp](tools/tarsc.zh.md)

该工程是Tars RPC框架C++语言的源代码

目录名称 |功能
------------------|----------------
[servant](https://github.com/TarsCloud/TarsCpp/tree/master/servant)      |C++语言框架rpc的源码实现
[tools](https://github.com/TarsCloud/TarsCpp/tree/master/tools)        |宿主机 tarsc 接入和可选的 Protobuf 插件
[util](https://github.com/TarsCloud/TarsCpp/tree/master/util)          |C++语言框架基础工具库的源码实现
[examples](https://github.com/TarsCloud/TarsCpp/tree/master/examples)     |C++语言框架的示例代码，包括：快速入门示例、promise编程入门示例、压测程序示例
[unittest](https://github.com/TarsCloud/tars-unittest/tree/master)      |tars cpp rpc框架的单元测试用例，基于GoogleTest开发；可以使用命令'git submodule init unittest;git submodule update'作为git子模块下载
[test_deprecated](https://github.com/TarsCloud/TarsCpp/tree/master/test)         |C++语言框架各个部分的测试程序,已弃用
[docs](https://github.com/TarsCloud/TarsCpp/tree/master/docs)         |文档说明
[docs-en](https://github.com/TarsCloud/TarsCpp/tree/master/docs-en)      |英文文档说明

依赖环境

软件 |软件要求
------|--------
linux内核版本:      |	2.6.18及以上版本
gcc版本:          	|   支持 C++11，需安装 glibc-devel。MySQL 客户端按编译器版本选择
tarsc | 使用 tarsc.lock 锁定的宿主机编译器，见 [安装指南](tools/tarsc.zh.md)
cmake版本：       	|   最低 3.16，默认构建建议 3.19+
MySQL C API | 26.10.0.1（Innovation）

[在 Windows、Linux 和 macOS 上验证 MySQL 客户端](scripts/README.md)

默认启用 `TARS_MYSQL=ON`，并按 GNU 编译器版本自动选择 MySQL 客户端。GCC 11 及以上使用 26.10.0.1，CMake 从 [CNB 下载源码包](https://cnb.cool/tarsyun/tars/src/-/packages/maven/tars:mysql-client-src/-/tag/26.10.0.1)，校验 SHA-256 后编译静态客户端。GCC 11 以下使用 Connector/C 6.1.11。该旧客户端不支持 MySQL 8 默认的 `caching_sha2_password` 认证，连接时需要服务端启用兼容的认证方式。新版客户端构建建议使用 CMake 3.19 及以上版本；Linux 构建需要 ncurses 开发包（Debian 和 Ubuntu 使用 `libncurses-dev`）。关闭 `TARS_SSL` 时需安装 OpenSSL 1.1.1 或更高版本的开发包，启用时复用 Tars 编译的 OpenSSL。无需 MySQL 时可指定 `-DTARS_MYSQL=OFF`。

升级后请使用新版头文件和静态库重新编译应用。TC_Mysql 使用客户端默认策略，优先尝试 TLS，允许回退到未加密连接。MySQL 及第三方组件的许可条款见源码包中的 LICENSE。

### 安装 IDL 编译器

配置 CMake 时，安装脚本会按 `tarsc.lock` 校验本机的 `tarsc`，找不到匹配版本时自动安装。共享缓存默认位于 `~/.tars/versions`，可用环境变量 `TARSC_CACHE_DIR` 指定。设置环境变量 `TARSC_AUTO_INSTALL=0` 或传入 `-DTARSC_AUTO_INSTALL=OFF` 可仅检查本机。离线时可先用匹配的 ZIP 执行 `sh scripts/install-tarsc.sh --assets 目录`（Windows PowerShell 用 `.\scripts\install-tarsc.ps1 -Assets 目录`）。

将环境变量 `TARSC_ASSETS_DIR` 设为宿主机 ZIP 所在目录的绝对路径。CNB 原文件名和锁文件中的名称均可使用。缺包时默认尝试下载，设置 `TARSC_OFFLINE=1` 可禁止联网。校验失败会停止安装。

### 编译和安装

```bash
git clone https://github.com/TarsCloud/TarsCpp.git --recursive
cd TarsCpp
cmake -S . -B build
cmake --build build --parallel 4
cmake --install build
```

详细安装参见[案例文档](https://tarscloud.github.io/TarsDocs/)

## TARS v1 Push Callback

用新版 tarsc 生成代理后，可继承 `ComplexServicePushCallback<PushNotice>` 并实现 `onPush(const PushNotice&)`，再调用 `prx->tars_set_push_callback(cb)`。服务端将通知结构体的字段写入 TarsOutputStream，使用 `current->sendPushResponse(0, "onNotice", os)`。已有方法级回调继续使用原来的方法名和参数布局。

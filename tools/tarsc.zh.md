# 使用 tarsc 构建 TarsCpp

[工具索引](README.zh.md)

## 安装宿主机编译器

配置 CMake 时默认按需安装宿主机编译器，设置环境变量 `TARSC_AUTO_INSTALL=0` 或传入 `-DTARSC_AUTO_INSTALL=OFF` 可关闭自动安装。如需手动安装，在 TarsCpp 源码根目录执行下方 Bash 或 PowerShell 命令。安装脚本按 `tarsc.lock` 选择宿主机版本，默认从 CNB Maven 下载并校验 ZIP 和程序的 SHA-256。`--resolve` 只查找已验证的程序。下面把它加入当前终端的 PATH，后续可直接运行 `tarsc`。

```bash
set -e
sh scripts/install-tarsc.sh
TARSC_EXECUTABLE="$(sh scripts/install-tarsc.sh --resolve)"
export TARSC_EXECUTABLE
export PATH="$(dirname "$TARSC_EXECUTABLE"):$PATH"
tarsc --version
cmake -P cmake/CheckTarsc.cmake
```

```powershell
$ErrorActionPreference = "Stop"
.\scripts\install-tarsc.ps1
$env:TARSC_EXECUTABLE = .\scripts\install-tarsc.ps1 -Resolve
if (!$env:TARSC_EXECUTABLE) { throw "Cannot resolve tarsc" }
$env:Path = "$(Split-Path $env:TARSC_EXECUTABLE);$env:Path"
tarsc --version
cmake -P cmake/CheckTarsc.cmake
```

将环境变量 `TARSC_ASSETS_DIR` 设为宿主机 ZIP 所在目录的绝对路径。CNB 原文件名和锁文件中的名称均可使用。缺包时默认尝试下载，设置 `TARSC_OFFLINE=1` 可禁止联网。校验失败会停止安装。手动安装时，在安装命令后追加 `--assets /path/to/packages` 或 `-Assets C:\packages`。共享缓存默认位于 `~/.tars/versions`，可通过 `TARSC_CACHE_DIR` 指定。若显式设置了 `TARSC_EXECUTABLE`，请确认它是通过锁文件校验的绝对路径。

## 验证 SDK 构建

以下命令启用示例并关闭几个可选依赖。交叉编译时，`TARSC_EXECUTABLE` 指向能在构建主机运行的程序。目标 SDK 不安装宿主机工具。

```sh
cmake -S . -B build-tarsc -DONLY_LIB=OFF -DTARS_MYSQL=OFF -DTARS_SSL=OFF -DTARS_GZIP=OFF
cmake --build build-tarsc --config Release --parallel 3 --target QuickStartDemoClient ProxyServerClient FRAMEWORK-PROTOCOL
```

## 生成 C++ 头文件

在包含 `Hello.tars` 的目录执行 `tarsc --cpp_out=gen Hello.tars`。将 `gen` 加入客户端和服务端的头文件搜索路径。对于包含接口的 IDL，`Hello.h` 提供代理、回调和服务基类。

若 `Hello.tars` 通过 `#include "Types.tars"` 引用共享模型，在项目根目录显式列出两个输入。

```cpp
// idl/Types.tars
module Demo {
    struct User { 0 require long id; };
};
```

```cpp
// idl/Hello.tars
#include "Types.tars"
module Demo {
    interface Hello {
        int find(routekey long id, out User user);
    };
};
```

```sh
tarsc -I idl --cpp_out=gen/shared idl/Types.tars idl/Hello.tars
```

输出为 `gen/shared/Types.h` 和 `gen/shared/Hello.h`。`-I` 指定 IDL 搜索目录，`--cpp_opt=header=servant` 会将引用写成 `#include "servant/Types.h"`，此时应按此前缀布置头文件。避免让不同 IDL 生成同名头文件。

TarsCpp 的 CMake 生成规则在 Ninja、CMake 3.20+ 的 Makefiles 和 3.21+ 的 Visual Studio 或 Xcode 下使用 `--dependency_out` 跟踪传递依赖。其他组合会扫描声明目录中的 IDL。自定义构建规则应将引用的 IDL 加入依赖，并为每个需要的头文件声明生成规则。

## 路由键与染色

例如 `int find(routekey long id, out User user);`。同步、异步、Promise 和协程代理都会将 `id` 转成字符串写入请求状态 `STATUS_GRID_KEY`。修改路由键后，重新生成头文件并重新编译客户端，检查服务端染色配置。

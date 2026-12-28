# Building TarsCpp with tarsc

[Tool reference](README.md)

## Install the host compiler

CMake installs the host compiler as needed during configuration. Set `TARSC_AUTO_INSTALL=0` in the environment or pass `-DTARSC_AUTO_INSTALL=OFF` to disable automatic installation. To install manually, run the Bash or PowerShell block from the TarsCpp source root. The installer selects the host package from `tarsc.lock`, downloads it from CNB Maven by default and checks the SHA-256 of both the ZIP and the executable. Resolution only looks up a verified local binary. The commands add its directory to PATH for this terminal.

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

Set `TARSC_ASSETS_DIR` to the absolute directory containing the host ZIP. Both the CNB and lockfile names work. If the ZIP is missing, the installer can download it unless `TARSC_OFFLINE=1`. A checksum failure stops installation. For manual installation, append `--assets /path/to/packages` or `-Assets C:\packages` to the install command. The shared cache defaults to `~/.tars/versions`. Set `TARSC_CACHE_DIR` to change it. An explicit `TARSC_EXECUTABLE` must be an absolute path to a binary that passes lock verification.

## Verify the SDK build

Enable examples and disable optional dependencies for this check. When cross-compiling, set `TARSC_EXECUTABLE` to a binary that runs on the build host. Host tools are excluded from the target SDK.

```sh
cmake -S . -B build-tarsc -DONLY_LIB=OFF -DTARS_MYSQL=OFF -DTARS_SSL=OFF -DTARS_GZIP=OFF
cmake --build build-tarsc --config Release --parallel 3 --target QuickStartDemoClient ProxyServerClient FRAMEWORK-PROTOCOL
```

## Generate C++ headers

Run `tarsc --cpp_out=gen Hello.tars` in the directory containing `Hello.tars`. Add `gen` to the include paths of both the client and the server. For an IDL with an interface, `Hello.h` provides the proxy, callbacks and service base class.

If `Hello.tars` imports shared models with `#include "Types.tars"`, list both inputs from the project root.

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

The outputs are `gen/shared/Types.h` and `gen/shared/Hello.h`. The `-I` flag locates IDLs. Adding `--cpp_opt=header=servant` produces an include such as `#include "servant/Types.h"`. Arrange the headers under that prefix. Give each IDL a distinct header name.

TarsCpp tracks transitive inputs with `--dependency_out` for Ninja, Makefiles with CMake 3.20+, and Visual Studio or Xcode with CMake 3.21+. Other combinations scan the declared IDL directories. In custom build rules, track imported IDLs as dependencies and declare how to generate each required header.

## Route keys and request dyeing

For `int find(routekey long id, out User user);`, synchronous, asynchronous, Promise and coroutine proxies convert `id` to a string and store it in the request status under `STATUS_GRID_KEY`. After changing a route key, regenerate the headers, rebuild clients and check the server’s dyeing configuration.

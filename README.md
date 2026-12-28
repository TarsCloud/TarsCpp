[点我查看中文版](README.zh.md)

> [Building TarsCpp with tarsc](tools/tarsc.md)

This project is the source code of the Tars RPC framework C++ language.

Directory |Features
------------------|----------------
[servant](https://github.com/TarsCloud/TarsCpp/tree/master/servant)      |Source code implementation of C++ language framework rpc
[tools](https://github.com/TarsCloud/TarsCpp/tree/master/tools)        |Host tarsc integration and optional Protobuf plugin
[util](https://github.com/TarsCloud/TarsCpp/tree/master/util)         |Source code implementation of C++ language framework basic tool library
[examples](https://github.com/TarsCloud/TarsCpp/tree/master/examples)     |Sample code for the C++ language framework, including: quick start examples, introduction to promise programming, examples of pressure test programs
[unittest](https://github.com/TarsCloud/tars-unittest/tree/master)      |Unittest of tarscpp rpc framework base on GoogleTest test framework. You can download it as a git submodule using 'git submodule init unittest;git submodule update' command.
[test_deprecated](https://github.com/TarsCloud/TarsCpp/tree/master/test)         |Test procedures for various parts of the C++ language framework, deprecated in current.
[docs](https://github.com/TarsCloud/TarsCpp/tree/master/docs)         |Document description
[docs-en](https://github.com/TarsCloud/TarsCpp/tree/master/docs-en)      |English document description

Dependent environment

Software |version requirements
------|--------
linux kernel:   |	2.6.18 and above
gcc:          	|   C++11 support and glibc-devel. MySQL client selected by compiler version
tarsc | Host compiler pinned by tarsc.lock, see [setup](tools/tarsc.md)
cmake:       	|   3.16 minimum, 3.19+ recommended for the default build
MySQL C API | 26.10.0.1 (Innovation)

[Run the native MySQL checks on Windows, Linux and macOS](scripts/README.md)

With `TARS_MYSQL=ON` (default), the MySQL client is selected by GNU compiler version. GCC 11+ uses client 26.10.0.1 from the [CNB source package](https://cnb.cool/tarsyun/tars/src/-/packages/maven/tars:mysql-client-src/-/tag/26.10.0.1), verifies its SHA-256, and builds the static client. GCC versions below 11 use Connector/C 6.1.11. This legacy client does not support the MySQL 8 default `caching_sha2_password` authentication, so the server must use a compatible authentication method. The modern client build uses CMake 3.19+. On Linux, install the ncurses development headers (e.g. `libncurses-dev` on Debian or Ubuntu). With `TARS_SSL=OFF`, install OpenSSL 1.1.1 or newer development files. With `TARS_SSL=ON`, the client uses the Tars OpenSSL build. To skip MySQL, pass `-DTARS_MYSQL=OFF`.

Rebuild applications with the new headers and library. TC_Mysql now keeps the client's default TLS preference, which allows fallback to an unencrypted connection. See the package LICENSE for MySQL and third-party terms.

### Install the IDL compiler

During configuration, CMake checks the host `tarsc` against `tarsc.lock` and automatically installs it if no matching binary is available. The shared cache defaults to `~/.tars/versions`. Set `TARSC_CACHE_DIR` to change it. Set `TARSC_AUTO_INSTALL=0` in the environment or pass `-DTARSC_AUTO_INSTALL=OFF` for local checks only. To preinstall, run `sh scripts/install-tarsc.sh --assets DIRECTORY` (Windows PowerShell: `.\scripts\install-tarsc.ps1 -Assets DIRECTORY`) with the matching ZIP.

Set `TARSC_ASSETS_DIR` to the absolute directory containing the host ZIP. Both the CNB and lockfile names work. If the ZIP is missing, the installer can download it unless `TARSC_OFFLINE=1`. A checksum failure stops installation.

### Compile and install

```bash
git clone https://github.com/TarsCloud/TarsCpp.git --recursive
cd TarsCpp
cmake -S . -B build
cmake --build build --parallel 4
cmake --install build
```

Detailed [reference](https://tarscloud.github.io/TarsDocs_en/)

## TARS v1 Push Callback

Regenerate bindings with tarsc, implement `onPush(const PushNotice&)` in a subclass of `ComplexServicePushCallback<PushNotice>`, and register it with `prx->tars_set_push_callback(cb)`. Write the fields with notice.writeTo(os) and send with `current->sendPushResponse(0, "onNotice", os)`. Existing method-based callbacks retain their original method names and parameter layouts.

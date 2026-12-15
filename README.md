[点我查看中文版](README.zh.md)

This project is the source code of the Tars RPC framework C++ language.

Directory |Features
------------------|----------------
[servant](https://github.com/TarsCloud/TarsCpp/tree/master/servant)      |Source code implementation of C++ language framework rpc
[tools](https://github.com/TarsCloud/TarsCpp/tree/master/tools)        |Source code implementation of C++ language framework IDL tool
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
gcc:          	|   4.1.2 and above glibc-devel
bison tool:     |	2.5 and above
flex tool:      |	2.5 and above
cmake:       	|   3.2 and above
MySQL C API | 26.10.0.1 (Innovation)

[Run the native MySQL checks on Windows, Linux and macOS](scripts/README.md)

With `TARS_MYSQL=ON` (default), CMake verifies the SHA-256 of the [CNB source package](https://cnb.cool/tarsyun/tars/src/-/packages/maven/tars:mysql-client-src/-/tag/26.10.0.1) and builds only the static client and its dependencies. Use CMake 3.19+ and a modern compiler (GCC 11+ on Linux). On Linux, install the ncurses development headers (e.g. `libncurses-dev` on Debian or Ubuntu). With `TARS_SSL=OFF`, install OpenSSL 1.1.1 or newer development files. With `TARS_SSL=ON`, the client uses the Tars OpenSSL build. To skip MySQL, pass `-DTARS_MYSQL=OFF`.

Rebuild applications with the new headers and library. TC_Mysql now keeps the client's default TLS preference, which allows fallback to an unencrypted connection. See the package LICENSE for MySQL and third-party terms.

Compile and install
```
git clone https://github.com/TarsCloud/TarsCpp.git --recursive
cd TarsCpp
cmake .
make
make install
```

Detailed [reference](https://tarscloud.github.io/TarsDocs_en/)

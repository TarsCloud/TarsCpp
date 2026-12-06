# TC_Json 跨平台测试

本次修改前后的耗时、分配次数、峰值内存和复现方法见 [TC_Json 对比报告](REVIEW.md)。

## 正确性与分配回归

主工程构建 unit-test 后，在 tarscpp 根目录运行以下命令。两组 GoogleTest 覆盖字符串自引用、共享节点、整数边界、小数舍入、无终止符的数字缓冲区、异常恢复和跨线程生命周期。

```sh
build/bin/unit-test --gtest_filter='JsonTest.*:JsonOwnership.*'
```

独立 CTest 还检查以下场景。分配测试单独运行，避免全局 operator new 影响其他测试。

- `json_cache_alternating` 交替解析 10,000 个数字和 6,000 个字符串，预热后统计四轮分配。仅在默认缓存大小、匹配的 libstdc++ ABI 和 x86-64 环境检查上限，其他配置输出计数。
- `json_mixed_reuse` 验证大混合对象预热后不再申请 64 KiB 及以上的块，并检查从 8 MiB 输出切换到小对象时不会按历史长度分配。
- `json_array_reserve_failure` 对带转义字符的共享字符串数组注入分配失败，逐字节核对旧输出，再重试并核对结果。

## 独立构建

在 tarscpp 根目录运行以下命令。需要 CMake 3.16+ 和支持 C++11 的编译器。测试直接编译生产源码，无需下载第三方库、生成 RPC 代码或安装 GoogleTest。Windows 可在 Visual Studio 开发者命令行中运行，选择 x64 时可在配置命令后加 `-A x64`。

```sh
cmake -S unit-test/json-bench -B json-build -DCMAKE_BUILD_TYPE=Release
cmake --build json-build --config Release --parallel 2
cd json-build
ctest -C Release -V
cmake --build . --config Release --target json_performance json_read_performance json_workload_performance json_overwrite_performance
```

CTest 包含本机优化、标量回退、共享库、移动语义及分配计数检查。支持 C++17 的工具链还会用 C++17 客户端链接 C++11 共享库，验证过度对齐的派生节点。Windows 共享库使用主工程的 UTIL_DLL_EXPORT 和 UTIL_USE_DLL。数值用例对照本平台的 TC_Common::tostr，覆盖舍入中点、负零、非有限值、随机样本和非默认舍入模式。系统没有德语或法语区域设置时，逗号小数点用例会报告 unavailable。字符串用例覆盖所有字节值及 0 到 65 的偏移。共享库用例包含跨线程移交和释放、构造异常及客户端分配。

性能目标比较 native 和 portable。portable 关闭 SIMD 和浮点快路径，保留其他优化。每个场景包含 1000 个元素，预热后每轮运行 30 次，报告 7 轮的单次墙钟时间中位数，单位为微秒。输出依次为场景、哈希、解析、string 写入和复用 vector 写入。脚本检查同一工具链内的输出哈希，且逐字节比较两个输出接口。不同标准库的哈希和对象字段顺序可能不同。

## readString 解析优化

对象键和值共用同一条扫描路径。每次只在剩余输入至少有 16 字节时加载整块。SSE2 同时比较结束引号与反斜杠，用掩码定位最早命中位置。ARM64 NEON 跳过没有命中的整块，在命中块内按顺序定位。尾部和其他平台使用标量扫描。转义及 Unicode 解码继续由原逻辑处理，截断时保留原异常和字节位置。

在 tarscpp 根目录执行以下命令，对比当前标量与 SIMD 路径。独立构建默认不需要 Git。

```sh
cmake -S unit-test/json-bench -B json-build -DCMAKE_BUILD_TYPE=Release
cmake --build json-build --config Release --target json_read_performance
```

要加入改造前的真实基线，可以提供旧版 tc_json.cpp 的绝对路径。本轮起点包含未提交的跨平台改造，不能直接用 HEAD 代替。以下命令用随附补丁在独立目录还原旧文件，不改工作区源码。请使用新的 json-before 目录。

```sh
cmake -E make_directory json-before
cmake -E copy util/src/tc_json.cpp json-before/tc_json.cpp
git -C json-before apply --no-index ../unit-test/json-bench/read-before.patch
cmake -S unit-test/json-bench -B json-build -DCMAKE_BUILD_TYPE=Release -DTARS_JSON_READ_BASELINE="$PWD/json-before/tc_json.cpp"
cmake --build json-build --config Release --target json_read_performance
```

上述路径写法适用于 Bash 和 PowerShell。在 Windows cmd 中用绝对路径替换 $PWD。清空 TARS_JSON_READ_BASELINE 可恢复两版对比。

每项先校验解析后重新序列化的内容与输入逐字节一致，再计时 40 次解析及 DOM 销毁。不同版本轮换执行 7 轮，取单次数组解析时间的中位数，单位为微秒。每组 1000 项，4096 字节组为 64 项。输入构造和序列化不计时。portable 使用本轮新的标量扫描，before 使用改造前逐字节读取的实现。

Linux x86-64 固定 CPU 0，Release、C++11。每格依次为改造前 / 新标量 / SSE2，最后两列是 SSE2 相对改造前的加速比。

| 场景 | GCC 11.4 | Clang 14 + libc++ | GCC 加速 | Clang 加速 |
|---|---:|---:|---:|---:|
| short | 40.6 / 40.1 / 39.5 | 45.9 / 46.6 / 46.5 | 1.03× | 0.99× |
| boundary | 88.6 / 86.1 / 81.1 | 57.7 / 51.8 / 47.8 | 1.09× | 1.21× |
| plain256 | 296.4 / 273.4 / 102.1 | 515.5 / 260.6 / 106.2 | 2.90× | 4.85× |
| plain4096 | 222.5 / 198.2 / 29.8 | 445.9 / 157.8 / 30.6 | 7.46× | 14.55× |
| utf8 | 403.9 / 370.3 / 119.0 | 727.4 / 333.3 / 124.2 | 3.40× | 5.85× |
| sparse | 376.4 / 345.2 / 169.8 | 572.1 / 315.3 / 143.4 | 2.22× | 3.99× |
| dense | 111.4 / 100.2 / 102.2 | 147.1 / 150.8 / 151.5 | 1.09× | 0.97× |
| longkey | 546.6 / 517.5 / 344.5 | 717.7 / 444.6 / 299.9 | 1.59× | 2.39× |
| object | 231.5 / 232.3 / 229.9 | 198.8 / 202.6 / 201.5 | 1.01× | 0.99× |

长字符串和稀疏转义收益明显。短字符串、密集转义和小对象的收益较小，Clang 下这三项耗时增加约 1% 到 3%。ARM64 QEMU 与 Windows Wine 也运行了相同对比，仅用于检查功能和输出一致性。

本轮 Linux JSON GoogleTest 共 23 项。跨平台用例增加了 256 种字节值、0 到 65 的偏移、键和值共用转义、无终止符缓冲区，以及逐位置截断和异常偏移检查。Linux 上另用 ASan 和 UBSan 检查了原生、标量和共享库路径。

## 平台行为

| 环境 | 字符串扫描 | 节点缓存 |
|---|---|---|
| Linux、macOS x86，目标支持 SSE2 | SSE2 | 启用 |
| Linux ARM64、Apple Silicon，目标支持 NEON | NEON | 启用 |
| Windows MSVC x64 或启用 SSE2 的 x86 | SSE2 | 静态库启用，DLL 关闭 |
| Windows MSVC ARM64 | NEON | 静态库启用，DLL 关闭 |
| Windows MinGW | 按编译目标选择 | 关闭 |
| 其他未匹配目标 | 标量 | 按上述库类型选择 |

指令集在编译期选择，不强制提高最低 CPU 要求。Windows DLL 关闭线程缓存以避免卸载后调用线程析构代码。MinGW 的模拟 TLS 在线程退出时出现过停顿，也使用直接分配。两种情况下节点生命周期和所有权接口保持一致，预热分配次数可能更高。

三平台均可使用六位小数快路径。小数分隔符非点号、舍入环境不适用、精确舍入中点或数值超出范围时，沿用本平台原格式化。逗号小数点环境会保留旧输出行为，要求严格 JSON 数值的应用应使用点号小数环境。不要在并发序列化期间切换进程全局 locale。

## 集成到完整工程

独立工程直接编译 tc_common.cpp 和 tc_port.cpp，除需要单独编译导出符号的 Windows DLL 外，各测试版本共用目标文件。Linux 在链接时移除未使用的函数，macOS 补充文件系统实现，Windows 使用项目自带的 strptime 和系统库。若已有构建目录，请先重新运行 CMake 更新源码列表。Windows DLL 与调用方需采用兼容的 C++ ABI 和同一动态 CRT，并在卸载前释放跨模块对象。通过 CMake 链接 tarsutil_shared 会继承 UTIL_USE_DLL。

Linux 独立工程使用 GCC 或 Clang 时，仅对 tc_port.cpp 关闭 UBSan 的 vptr 检查，避免已丢弃的计时函数通过检查元数据引入 TC_TimeProvider 的类型信息。TC_Json 和主工程的检查设置保持不变。

```sh
cmake -S . -B build -DTARS_JSON_CHECKS=ON -DENABLE_SHARED=ON
cmake --build build --config Release --target check_json_tarsutil check_json_tarsutil_shared
cd build
ctest -C Release -R check_json_tarsutil -V
```

只验证静态库时可关闭 ENABLE_SHARED，并只构建 check_json_tarsutil。独立测试的共享库只包含 JSON 所需源码。完整工程测试直接链接项目库。

GitHub Actions 的 json-portability.yml 在 Linux、macOS、Windows 上分别构建并运行独立测试和基准。工作流需推送后才会执行。

## 跨平台验证记录

本轮测试环境如下。每套独立构建均通过 7 项 CTest，包括静态库、共享库、标量回退和逗号小数点环境。Linux 完整工程还通过静态库和共享库集成检查、23 项 JSON GoogleTest，以及独立测试的 ASan 和 UBSan 检查。

| 目标 | 验证方式 | 扫描路径 |
|---|---|---|
| Linux x86-64，GCC 11.4 / libstdc++ | 本机 | SSE2 |
| Linux x86-64，Clang 14 / libc++ | 本机 | SSE2 |
| Linux ARM64，GCC 11 | QEMU 用户态执行 | NEON |
| Windows x64，MinGW-w64 GCC 10 | 交叉编译后通过 Wine 执行，含 DLL | SSE2 |
| macOS Apple Clang、Windows MSVC | 已配置 CI，尚未原生验证 | 取决于构建目标 |

下表是 Linux x86-64 上写入 string 的一次实测，每格按 portable / native 排列，单位为微秒。模拟环境的速度不作为目标机器性能结论。短字符串或转义密集的输入可能没有加速，建议用业务数据复测。

| 输入 | GCC / libstdc++ | Clang / libc++ |
|---|---:|---:|
| int | 27.0 / 26.3 | 28.9 / 29.8 |
| double | 531.0 / 54.2 | 510.5 / 41.8 |
| rounding | 235.3 / 42.2 | 225.3 / 45.3 |
| nested | 118.6 / 120.4 | 163.9 / 158.9 |
| mixed | 110.4 / 111.0 | 157.7 / 166.5 |
| records | 786.4 / 406.6 | 881.7 / 484.3 |
| keys | 99.0 / 75.0 | 118.3 / 103.1 |
| plain | 128.8 / 60.3 | 125.1 / 58.9 |
| escaped | 98.7 / 103.5 | 141.0 / 144.9 |

## 第七轮固定负载与历史对比

本轮结果见 [固定负载和八版性能对比](FIXED.md)，第六轮见 [动态负载和七版性能对比](DYNAMIC.md)，第五轮见 [非空 vector 覆盖写入](OVERWRITE.md)，前四轮见 [历史五版对比](RESULTS.md)。在 tarscpp 根目录执行以下命令。历史对比需要 Linux、C++11 编译器、Git、patch 和 Python 3.6+。缓存扫描还使用 /usr/bin/time。

```sh
cmake --build build --target tarsutil -j3
bash unit-test/json-bench/compare.sh --overwrite
bash unit-test/json-bench/compare.sh
bash unit-test/json-bench/cache.sh
```

可设置 JSON_BENCH_CPU=0 将单线程历史计时固定在指定核心。多线程测试沿用进程的 CPU 亲和性。脚本从 f3f7ad8 提取原版，first.patch 和 second.patch 分别还原第一、二轮。third.patch 在第二轮上还原包含跨平台和 SIMD 读取优化的第三轮。fourth.patch 在第三轮上还原第四轮。fifth.patch 在第四轮上还原第五轮。sixth.patch 在第五轮上还原第六轮。第七轮使用工作区源码。八版共用其余库，脚本不切换分支。

历史测试每个场景有 1000 个元素，轮换八版执行顺序，取 16 轮进程 CPU 时间中位数。每轮预热后执行 100 次，解析包含销毁，写入复用 DOM。脚本校验 string 与 vector 输出以及八版哈希。独立的 workload.cc 测量复用 string、单线程及四线程吞吐，使用 7 轮墙钟时间中位数，包含线程启动、解析、写入、结果检查和销毁。历史脚本对这组测试再轮换八版顺序，取 8 次中位数。模拟器耗时仅用于验证运行。

### 所有权及输出

- TC_AutoPtr 左值复制仍共享所有权。显式移动后源指针为空，自移动赋值保持原值。建议重新编译依赖方，并检查移动后仍访问源指针的代码。
- JsonValue 沿用全局分配和释放查找，支持应用自定义 placement new 和构造失败清理。通过 JSON 智能指针释放最后一个引用时，仅精确匹配的内置节点可进入当前线程缓存。外部派生类、通过 TC_HandleBase 释放或直接 delete 均走正常析构。对象布局和动态类型保持不变。新头文件调用库内的 releaseNode，需配套更新库。
- 缓存按类型复用原始存储，析构照常释放子节点和容器。默认每个参与解析的线程最多保留 384 KiB，另有分配器和管理开销。容量紧张时，在下次解析开始时清理上一份文档未请求的类型，把额度让给新类型。线程退出时释放。可在编译 tc_json.cpp 时定义 TARS_JSON_CACHE_KIB 调整容量。Windows DLL 和 MinGW 不启用缓存。
- string 继续追加。已有空间平均每项至少 3 字节时，跳过长字符串数组的预扫描。vector 继续覆盖。旧长度小于 64 KiB 时先在尾部生成结果，成功后移除旧内容。旧长度达到 64 KiB 时根据新内容估算大字符串或字符串数组的空间，成功后交换。其他情况优先复用尾部空间，余量不足时先写入独立字符串。异常时恢复原长度及字节，扩容可能改变容量并使迭代器失效。峰值空间需同时容纳新旧内容。如果调用方无需保留旧输出，可先执行 buf.clear() 复用容量并避免临时分配和搬移，容量不足时仍会扩容。
- TC_JsonWriteOstream 保留独立实现，以保持原有流格式行为。

compare.sh --overwrite 只比较第六轮和第七轮。完整脚本还会报告数字负载切换到字符串后的分配次数、单线程和四线程批次耗时。

普通 JSON 用例位于 ../util/test_tc_json.cpp，所有权用例位于 ../util/test_tc_json_move.cpp。独立的 platform.cc 还验证自定义分配、异常回滚、跨线程移交及 C++17 客户端。

```sh
cmake -S . -B build
cmake --build build --target unit-test -j3
build/bin/unit-test --gtest_filter='JsonTest.*:JsonOwnership.*'
```

## 前三轮历史记录

以下保留第三轮当时的分配和计时数据，未包含后续 SIMD 读取和第四轮改动。

## 分配与引用计数

alloc.cc 为每个场景启动独立进程，分别统计第一次解析、预热后解析和复用 vector 的普通 operator new 调用。该计数不等于总内存或峰值内存。move.cc 用计数对象记录 1024 次移入 vector、容器扩容和最后一次移动赋值产生的引用操作。

| 指标 | 原版 | 第一轮 | 第二轮 | 第三轮 |
|---|---:|---:|---:|---:|
| mixed 首次解析分配 | 11012 | 8012 | 8011 | 8010 |
| mixed 预热后解析分配 | 11012 | 8012 | 8011 | 4009 |
| mixed 复用 vector 分配 | 12 | 12 | 0 | 0 |
| records 首次解析分配 | 24012 | 18012 | 18011 | 17010 |
| records 预热后解析分配 | 24012 | 18012 | 18011 | 8009 |
| records 复用 vector 分配 | 13 | 13 | 0 | 0 |
| nested 首次解析分配 | 13012 | 13012 | 12011 | 11010 |
| nested 预热后解析分配 | 13012 | 13012 | 12011 | 2009 |
| nested 复用 vector 分配 | 11 | 11 | 0 | 0 |
| 引用增加次数与减少次数各自 | 3072 | 3072 | 3072 | 1024 |

## 本机实测

GCC 11.4、C++11、-O2、CPU 0。每格依次为原版 / 第一轮 / 第二轮 / 第三轮，单位为微秒。

| 场景 | 解析 | string 写入 | vector 写入 |
|---|---:|---:|---:|
| int        | 126.9 / 124.7 / 90.1 / 54.3 | 228.2 / 49.2 / 42.2 / 29.1 | 226.3 / 49.5 / 39.8 / 29.0 |
| double     | 128.6 / 132.2 / 90.8 / 50.0 | 758.9 / 604.9 / 59.0 / 45.5 | 760.5 / 578.1 / 54.8 / 44.9 |
| rounding   | 131.9 / 137.8 / 96.3 / 55.4 | 466.4 / 271.2 / 61.4 / 45.6 | 462.3 / 259.0 / 57.6 / 43.9 |
| nested     | 1135.6 / 1144.6 / 763.4 / 408.6 | 1723.8 / 292.1 / 255.5 / 135.4 | 1749.6 / 291.6 / 196.7 / 99.3 |
| mixed      | 1030.7 / 764.5 / 723.6 / 579.1 | 468.0 / 206.1 / 194.0 / 126.5 | 474.5 / 202.9 / 164.6 / 126.1 |
| records    | 2002.8 / 1802.7 / 1638.2 / 1357.6 | 1510.9 / 978.7 / 494.1 / 361.9 | 1539.5 / 1011.5 / 425.5 / 304.3 |
| keys       | 836.4 / 741.0 / 659.9 / 563.4 | 212.1 / 146.8 / 136.4 / 76.9 | 215.7 / 148.3 / 105.4 / 74.4 |
| plain      | 511.6 / 483.2 / 536.7 / 444.7 | 1245.9 / 495.0 / 229.8 / 75.5 | 1210.5 / 477.2 / 202.1 / 68.3 |
| escaped    | 207.8 / 207.0 / 168.6 / 132.5 | 230.4 / 125.2 / 132.9 / 116.4 | 233.0 / 127.6 / 81.1 / 73.2 |

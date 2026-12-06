cmake_minimum_required(VERSION 3.16)
project(tc_json_checks LANGUAGES CXX)
enable_testing()
find_package(Threads REQUIRED)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
get_filename_component(util "${CMAKE_CURRENT_LIST_DIR}/../../util" ABSOLUTE)
if(MSVC)
    add_compile_options(/utf-8 /fp:precise)
endif()
if(WIN32)
    add_compile_definitions(NOMINMAX)
endif()

# Compile the original utility implementations once for all JSON variants.
add_library(json_support OBJECT "${util}/src/tc_common.cpp" "${util}/src/tc_port.cpp")
set_target_properties(json_support PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(json_support PUBLIC "${util}/include")
target_link_libraries(json_support PUBLIC Threads::Threads)
if(WIN32)
    target_sources(json_support PRIVATE "${util}/src/tc_strptime.cpp")
    target_link_libraries(json_support PUBLIC ws2_32 pdh psapi shell32)
    if(MINGW)
        add_compile_definitions(_WIN32_WINNT=0x0600)
    endif()
elseif(APPLE)
    target_sources(json_support PRIVATE "${util}/src/tc_file.cpp")
else()
    # Linux uptime and process helpers pull in the scheduler and filesystem.
    # Keep unused helpers out of the standalone executable and shared library.
    set_target_properties(json_support PROPERTIES CXX_VISIBILITY_PRESET hidden)
    target_compile_options(json_support PRIVATE -ffunction-sections -fdata-sections)
    # UBSan vptr metadata retains RTTI for the discarded TC_TimeProvider caller.
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        set_property(SOURCE "${util}/src/tc_port.cpp" APPEND PROPERTY COMPILE_OPTIONS -fno-sanitize=vptr)
    endif()
    target_link_options(json_support INTERFACE "LINKER:--gc-sections" "LINKER:-z,defs")
endif()

function(json_library name kind source)
    add_library(json_${name} ${kind} "${source}" "${util}/src/tc_ex.cpp")
    if(kind STREQUAL "SHARED" AND WIN32)
        # Compile the DLL with the production export/import annotations.
        get_target_property(support_sources json_support SOURCES)
        target_sources(json_${name} PRIVATE ${support_sources})
        target_include_directories(json_${name} PUBLIC "${util}/include")
        target_link_libraries(json_${name} PUBLIC Threads::Threads PRIVATE ws2_32 pdh psapi shell32)
        target_compile_definitions(json_${name} PRIVATE UTIL_DLL_EXPORT INTERFACE UTIL_USE_DLL)
    else()
        target_link_libraries(json_${name} PUBLIC json_support)
    endif()
    if(name STREQUAL "portable")
        target_compile_definitions(json_${name} PUBLIC TARS_JSON_PORTABLE)
    endif()
endfunction()

function(json_variant name kind)
    json_library(${name} ${kind} "${util}/src/tc_json.cpp")
    add_executable(check_${name} platform.cc)
    target_link_libraries(check_${name} PRIVATE json_${name})
    add_test(NAME json_${name} COMMAND check_${name})
    set_tests_properties(json_${name} PROPERTIES TIMEOUT 90)
endfunction()

json_variant(native STATIC)
json_variant(portable STATIC)
json_variant(shared SHARED)
if("cxx_std_17" IN_LIST CMAKE_CXX_COMPILE_FEATURES)
    add_executable(check_client17 platform.cc)
    target_compile_features(check_client17 PRIVATE cxx_std_17)
    target_link_libraries(check_client17 PRIVATE json_shared)
    add_test(NAME json_client17 COMMAND check_client17)
endif()
add_executable(json_overwrite overwrite.cc)
target_link_libraries(json_overwrite PRIVATE json_native)
add_custom_target(json_overwrite_performance COMMAND json_overwrite DEPENDS json_overwrite USES_TERMINAL)
add_executable(json_workload workload.cc)
target_link_libraries(json_workload PRIVATE json_native)
add_custom_target(json_workload_performance COMMAND json_workload DEPENDS json_workload USES_TERMINAL)
foreach(mode native portable)
    add_executable(bench_${mode} bench.cc)
    target_link_libraries(bench_${mode} PRIVATE json_${mode})
    target_compile_definitions(bench_${mode} PRIVATE TARS_JSON_WALL_CLOCK)
endforeach()
foreach(probe alloc move)
    add_executable(json_${probe} ${probe}.cc)
    target_link_libraries(json_${probe} PRIVATE json_native)
endforeach()
if(NOT MINGW)
    target_compile_definitions(json_alloc PRIVATE TARS_JSON_EXPECT_CACHE)
endif()
add_test(NAME json_cache_alternating COMMAND json_alloc alternating)
add_test(NAME json_mixed_reuse COMMAND json_alloc mixedReuse)
add_test(NAME json_array_reserve_failure COMMAND json_alloc arrayReserveFailure)
add_test(NAME json_cache_grouped COMMAND json_alloc grouped)
add_test(NAME json_cache_switch COMMAND json_alloc switch)
add_test(NAME json_changing_sizes COMMAND json_alloc sizes)
add_test(NAME json_moves COMMAND json_move)
add_test(NAME json_allocation_rollback COMMAND json_alloc rollback)
foreach(sample nested mixed records)
    add_test(NAME allocations_${sample} COMMAND json_alloc ${sample})
endforeach()

add_custom_target(json_performance
    COMMAND "${CMAKE_COMMAND}"
        "-Dnative=$<TARGET_FILE:bench_native>"
        "-Dportable=$<TARGET_FILE:bench_portable>"
        "-Demulator=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/performance.cmake"
    VERBATIM
    DEPENDS bench_native bench_portable
    USES_TERMINAL)

# An optional previous tc_json.cpp lets the same driver measure the actual
# pre-change implementation separately from today's scalar fallback.
set(TARS_JSON_READ_BASELINE "" CACHE FILEPATH "Previous tc_json.cpp for read benchmarks")
set(read_modes native portable)
if(TARS_JSON_READ_BASELINE)
    json_library(before STATIC "${TARS_JSON_READ_BASELINE}")
    list(APPEND read_modes before)
endif()
set(read_args)
set(read_targets)
foreach(mode IN LISTS read_modes)
    add_executable(read_${mode} read.cc)
    target_link_libraries(read_${mode} PRIVATE json_${mode})
    list(APPEND read_args "-D${mode}=$<TARGET_FILE:read_${mode}>")
    list(APPEND read_targets read_${mode})
endforeach()
add_custom_target(json_read_performance
    COMMAND "${CMAKE_COMMAND}" ${read_args}
        "-Demulator=${CMAKE_CROSSCOMPILING_EMULATOR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/read_performance.cmake"
    VERBATIM
    DEPENDS ${read_targets}
    USES_TERMINAL)

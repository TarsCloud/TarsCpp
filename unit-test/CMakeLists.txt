project(unit-test)


include_directories(${servant_SOURCE_DIR}/protocol/framework)
include_directories(${servant_SOURCE_DIR}/protocol/servant)

include_directories(${CMAKE_BINARY_DIR}/src/gtest/include)
link_directories(${CMAKE_BINARY_DIR}/src/gtest/lib)
link_directories(${CMAKE_BINARY_DIR}/src/gtest/lib64)
include_directories(./)
include_directories(../)

# set(ENABLE_SHARED OFF)
build_tars_server("unit-test" "")

add_definitions(-DCMAKE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(unit-test ${LIB_GTEST} tarsmock)

add_dependencies(unit-test FRAMEWORK-PROTOCOL tarsmock)

if(WIN32)
    add_executable(tars-unicode-process-helper ${CMAKE_SOURCE_DIR}/cmake/unicode_process_helper.cpp)
endif()

# The other suites include external services, serial devices and load tests.
add_test(NAME sdk_codec COMMAND unit-test
    --gtest_filter=CompactInteger.*:ResponseDecode.*:UtilConfigTest.*:UtilEndpointTest.*:JsonOwnership.*:UtilNetworkBufferTest.*)
add_test(NAME sdk_rpc COMMAND unit-test
    --gtest_filter=HelloTest.rpcSyncGlobalCommunicator:HelloTest.rpcASyncGlobalCommunicator:HelloTest.tupSync:HelloTest.pushSyncGlobalCommunicator:HelloTest.registryRpc:HelloTest.rpcFailsFastWhenConnectionRefusedSync)
set_tests_properties(sdk_codec sdk_rpc PROPERTIES TIMEOUT 300 RUN_SERIAL TRUE)
set_tests_properties(sdk_rpc PROPERTIES ENVIRONMENT "TARS_TEST_RPC_COUNT=32")

# ExternalProject installs these DLLs outside the directory of unit-test.exe.
# Scope the runtime search path to the tests, without changing the SDK install.
if(WIN32 AND CMAKE_VERSION VERSION_GREATER_EQUAL 3.22)
    foreach(dep openssl protobuf zlib)
        set_property(TEST sdk_codec sdk_rpc APPEND PROPERTY ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${CMAKE_BINARY_DIR}/src/${dep}/bin")
    endforeach()
endif()

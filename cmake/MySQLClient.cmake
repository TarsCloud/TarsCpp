# The current MySQL client requires GCC 11. Use legacy Connector/C for older
# GNU compilers.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 11)
    set(MYSQL_CLIENT_VERSION "6.1.11")
    message(STATUS "Using MySQL Connector/C ${MYSQL_CLIENT_VERSION} for GCC ${CMAKE_CXX_COMPILER_VERSION}")
    add_definitions(-DTARS_MYSQL_LEGACY_CLIENT=1)
    include("${CMAKE_CURRENT_LIST_DIR}/MySQLClientLegacy.cmake")
    return()
endif()

# Build only the static C API from a subset of the signed MySQL Community sources.
set(MYSQL_CLIENT_VERSION "26.10.0.1")
message(STATUS "Using MySQL C API client ${MYSQL_CLIENT_VERSION} for ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
set(MYSQL_ROOT "${THIRDPARTY_PATH}/mysql")
set(MYSQL_DIR_INC "${MYSQL_ROOT}/include")
set(MYSQL_DIR_LIB "${MYSQL_ROOT}/lib")
set(MYSQL_ARCHIVE "${CMAKE_STATIC_LIBRARY_PREFIX}mysqlclient${CMAKE_STATIC_LIBRARY_SUFFIX}")
set(LIB_MYSQL "${MYSQL_DIR_LIB}/${MYSQL_ARCHIVE}")
include_directories("${MYSQL_DIR_INC}")
link_directories("${MYSQL_DIR_LIB}")

# The C API requires OpenSSL even when Tars TLS is disabled.
if(TARS_SSL)
    # Use FindOpenSSL on Linux. A custom WITH_SSL path also enables MySQL's
    # shared-library repackaging and requires patchelf for a static build.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(mysql_ssl_args -DWITH_SSL=system -DOPENSSL_ROOT_DIR=${SSL_DIR})
    else()
        set(mysql_ssl_args -DWITH_SSL=${SSL_DIR})
    endif()
    set(mysql_ssl_libs ${LIB_SSL} ${LIB_CRYPTO})
else()
    find_package(OpenSSL 1.1.1 REQUIRED COMPONENTS SSL Crypto)
    get_filename_component(mysql_ssl_root "${OPENSSL_INCLUDE_DIR}" DIRECTORY)
    set(mysql_ssl_args -DOPENSSL_ROOT_DIR=${mysql_ssl_root})
    set(mysql_ssl_libs OpenSSL::SSL OpenSSL::Crypto)
endif()
if(WIN32)
    list(APPEND LIB_MYSQL ${mysql_ssl_libs} dnsapi ws2_32 secur32 crypt32)
else()
    list(APPEND LIB_MYSQL ${mysql_ssl_libs} resolv ${CMAKE_DL_LIBS})
endif()

if(APPLE)
    list(APPEND mysql_platform_args
        "-DCMAKE_OSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}"
        "-DCMAKE_OSX_SYSROOT=${CMAKE_OSX_SYSROOT}")
    if(CMAKE_OSX_ARCHITECTURES)
        string(REPLACE ";" "|" mysql_archs "${CMAKE_OSX_ARCHITECTURES}")
        list(APPEND mysql_platform_args "-DCMAKE_OSX_ARCHITECTURES=${mysql_archs}")
    endif()
endif()
set(mysql_archive_dir "<BINARY_DIR>/archive_output_directory")
if(CMAKE_CONFIGURATION_TYPES)
    string(APPEND mysql_archive_dir "/Release")
endif()
ExternalProject_Add(ADD_mysqlclient
    URL https://cnb.cool/tarsyun/tars/src/-/packages/maven/tars:mysql-client-src/-/tag/${MYSQL_CLIENT_VERSION}/-/file/mysql-client-src-${MYSQL_CLIENT_VERSION}.tar.gz
    URL_HASH SHA256=b83a31ecd533b4fb0a974a45d5806ebe6f579c997f676fe39c093c85fc3582bc
    DOWNLOAD_DIR "${CMAKE_SOURCE_DIR}/download"
    PREFIX "${CMAKE_BINARY_DIR}/mysql-client-${MYSQL_CLIENT_VERSION}"
    INSTALL_DIR "${MYSQL_ROOT}"
    LIST_SEPARATOR |
    CMAKE_ARGS ${mysql_platform_args}
        -DCMAKE_INSTALL_PREFIX=<INSTALL_DIR>
        -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}
        -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
        -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON
        -DINSTALL_INCLUDEDIR=include -DINSTALL_LIBDIR=lib
        -DWITHOUT_SERVER=ON -DWITH_UNIT_TESTS=OFF
        -DWITH_AUTHENTICATION_LDAP=OFF -DWITH_AUTHENTICATION_KERBEROS=OFF
        -DWITH_AUTHENTICATION_WEBAUTHN=OFF -DWITH_AUTHENTICATION_CLIENT_PLUGINS=OFF
        -DWITH_ZSTD=bundled -DWITH_ZLIB=bundled -DWITH_CURL=0
        -DWITH_EXT_BACKTRACE=OFF -DWITH_LTO=OFF ${mysql_ssl_args}
    BUILD_BYPRODUCTS "${MYSQL_DIR_LIB}/${MYSQL_ARCHIVE}"
    BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --config Release --target mysqlclient --parallel 4
    # The full Development install also expects unrelated client executables.
    INSTALL_COMMAND ${CMAKE_COMMAND} -DCMAKE_INSTALL_COMPONENT=Development
        -DCMAKE_INSTALL_CONFIG_NAME=Release -P <BINARY_DIR>/include/cmake_install.cmake
    COMMAND ${CMAKE_COMMAND} -E make_directory <INSTALL_DIR>/lib
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${mysql_archive_dir}/${MYSQL_ARCHIVE}" <INSTALL_DIR>/lib/
)
if(TARS_SSL)
    add_dependencies(ADD_mysqlclient ADD_${LIB_SSL})
endif()
add_dependencies(thirdparty ADD_mysqlclient)
install(FILES "${MYSQL_DIR_LIB}/${MYSQL_ARCHIVE}" DESTINATION thirdparty/lib)
install(DIRECTORY "${MYSQL_DIR_INC}/" DESTINATION thirdparty/include/mysql)
ExternalProject_Get_Property(ADD_mysqlclient SOURCE_DIR)
install(FILES "${SOURCE_DIR}/LICENSE" "${SOURCE_DIR}/TARS_SOURCE.txt"
        DESTINATION thirdparty/licenses/mysql-client)

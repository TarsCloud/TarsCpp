# MySQL Connector/C 6.1.11 is the last bundled client used with older GCC.
# It does not implement caching_sha2_password.
set(MYSQL_ROOT "${CMAKE_BINARY_DIR}/src/mysql-lib")
set(MYSQL_DIR_INC "${MYSQL_ROOT}/include")
set(MYSQL_DIR_LIB "${MYSQL_ROOT}/libmysql")
if(WIN32)
    set(MYSQL_ARCHIVE "libmysql.lib")
    set(mysql_url "https://cnb.cool/tarsyun/tars/src/-/packages/maven/tars:mysql-connector-c-src.fixed/-/tag/6.1.11/-/file/mysql-connector-c-src.fixed-6.1.11.tar.gz")
    set(mysql_url_hash "MD5=3578d736b9d493eae076a67e3ed473eb")
    set(mysql_target "libmysql")
else()
    set(MYSQL_ARCHIVE "libmysqlclient.a")
    set(mysql_url "https://cnb.cool/tarsyun/tars/src/-/packages/maven/tars:mysql-connector-c-src.fixed/-/tag/6.1.11/-/file/mysql-connector-c-src.fixed-6.1.11.zip")
    set(mysql_url_hash "MD5=bad636fe9bcc9bb62e3f5b784495a9b5")
    set(mysql_target "mysqlclient")
endif()
set(LIB_MYSQL "${MYSQL_DIR_LIB}/${MYSQL_ARCHIVE}")

include_directories("${MYSQL_DIR_INC}")
link_directories("${MYSQL_DIR_LIB}")
if(TARS_SSL)
    set(mysql_ssl_libs ${LIB_SSL} ${LIB_CRYPTO})
else()
    find_package(OpenSSL 1.1.1 REQUIRED COMPONENTS SSL Crypto)
    set(mysql_ssl_libs OpenSSL::SSL OpenSSL::Crypto)
endif()
if(WIN32)
    list(APPEND LIB_MYSQL ${mysql_ssl_libs} dnsapi ws2_32 secur32 crypt32)
else()
    list(APPEND LIB_MYSQL ${mysql_ssl_libs} resolv ${CMAKE_DL_LIBS})
endif()

ExternalProject_Add(ADD_mysqlclient
    URL "${mysql_url}"
    URL_HASH ${mysql_url_hash}
    DOWNLOAD_DIR "${CMAKE_SOURCE_DIR}/download"
    PREFIX "${CMAKE_BINARY_DIR}"
    SOURCE_DIR "${MYSQL_ROOT}"
    CONFIGURE_COMMAND ${CMAKE_COMMAND} . -DCMAKE_INSTALL_PREFIX=${MYSQL_ROOT}
        -DDEFAULT_CHARSET=utf8mb4 -DDEFAULT_COLLATION=utf8mb4_general_ci
        -DSTACK_DIRECTION=1 -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}
    BUILD_IN_SOURCE 1
    BUILD_COMMAND ${CMAKE_COMMAND} --build . --config Release
        --target ${mysql_target} --parallel 4
    INSTALL_COMMAND ""
    BUILD_BYPRODUCTS "${LIB_MYSQL}"
)
add_dependencies(thirdparty ADD_mysqlclient)
install(FILES "${MYSQL_DIR_LIB}/${MYSQL_ARCHIVE}" DESTINATION thirdparty/lib)
install(DIRECTORY "${MYSQL_DIR_INC}/" DESTINATION thirdparty/include/mysql)
install(FILES "${MYSQL_ROOT}/COPYING" DESTINATION thirdparty/licenses/mysql-client)

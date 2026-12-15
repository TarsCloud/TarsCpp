#include <cstdlib>
#include <gtest/gtest.h>
#include <util/tc_mysql.h>

TEST(NativeMySQL, query) {
    const char *password = std::getenv("TARS_TEST_PASSWORD");
    ASSERT_NE(nullptr, password);
    tars::TC_Mysql client;
    client.init("127.0.0.1", "sdkcheck", password, "", "utf8mb4", 33307);
    auto rows = client.queryRecord("SELECT 42 AS result, VERSION() AS version");
    ASSERT_EQ(1u, rows.size());
    EXPECT_EQ("42", rows[0]["result"]);
    ASSERT_NE(nullptr, mysql_get_ssl_cipher(client.getMysql()));
    std::cout << "MySQL server " << rows[0]["version"] << ", TLS enabled\n";
}

int main(int argc, char **argv) {
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

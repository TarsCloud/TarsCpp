#include "util/tc_common.h"
#ifdef TARS_MYSQL
#include "util/tc_mysql.h"
#endif
#include "gtest/gtest.h"

#include <cstdlib>
#include <iostream>
#include <vector>

using namespace std;
using namespace tars;

class UtilMysqlTest : public testing::Test
{
public:
	//添加日志
	static void SetUpTestCase()
	{
	}
	static void TearDownTestCase()
	{
	}
	virtual void SetUp()   //TEST跑之前会执行SetUp
	{
	}
	virtual void TearDown() //TEST跑完之后会执行TearDown
	{
	}
};

#ifdef TARS_MYSQL

TEST_F(UtilMysqlTest, clientVersion)
{
    EXPECT_STREQ("26.10.0.1", MYSQL_SERVER_VERSION_WITH_UPDATE);
    EXPECT_EQ(static_cast<unsigned long>(MYSQL_VERSION_ID), mysql_get_client_version());
    EXPECT_STREQ(LIBMYSQL_VERSION, mysql_get_client_info());
    TC_Mysql client;
    ASSERT_NE(nullptr, client.getMysql());
}

TEST_F(UtilMysqlTest, test80)
{
    // Use the same isolated instance as scripts/mysql-sdk. Never probe local root accounts.
    const char* password = std::getenv("TARS_TEST_PASSWORD");
    if (!password) GTEST_SKIP() << "Set TARS_TEST_PASSWORD for sdkcheck on 127.0.0.1:33307";
    TC_Mysql mysql;
    mysql.init("127.0.0.1", "sdkcheck", password, "", "utf8mb4", 33307);
    auto rows = mysql.queryRecord("SELECT 1 AS result");
    ASSERT_EQ(1u, rows.size());
    EXPECT_EQ("1", rows[0]["result"]);
}

#endif

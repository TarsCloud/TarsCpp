//
// Created by jarod on 2020/2/20.
//

#include "util/tc_encoder.h"
#include "gtest/gtest.h"
#include "util/tc_common.h"

using namespace tars;

class UtilEncodeTest : public testing::Test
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

TEST_F(UtilEncodeTest, encode)   //此时使用的是TEST_F宏
{
	// "我们的祖国;" encoded explicitly, independent of the compiler's execution charset.
	const string utf8 = "\xe6\x88\x91\xe4\xbb\xac\xe7\x9a\x84\xe7\xa5\x96\xe5\x9b\xbd;";
	const string gbk = TC_Encoder::utf82gbk(utf8);
	const string tmpUtf8 = TC_Encoder::gbk2utf8(gbk);

	EXPECT_EQ("\xce\xd2\xc3\xc7\xb5\xc4\xd7\xe6\xb9\xfa;", gbk);
	EXPECT_EQ(utf8, tmpUtf8);
}


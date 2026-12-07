#include "util/tc_json.h"

#include "gtest/gtest.h"
#include "util/tc_common.h"
#include "util/tc_file.h"

using namespace tars;

TEST(TcJsonNodeTest, supportsConvenientTypedAccess)
{
    JsonNode root = TC_Json::parse(
        "{\"user\":{\"name\":\"tars\",\"age\":18,\"score\":1.5,\"enabled\":true},"
        "\"items\":[\"one\",\"two\"],\"empty\":null}");

    ASSERT_TRUE(root.exists());
    ASSERT_TRUE(root.isObject());
    EXPECT_EQ(3u, root.size());

    JsonNode user = root["user"];
    ASSERT_TRUE(user.isObject());
    EXPECT_EQ("tars", user["name"].asString());
    EXPECT_EQ(18, user["age"].asInt64());
    EXPECT_DOUBLE_EQ(1.5, user["score"].asDouble());
    EXPECT_TRUE(user["enabled"].asBool());

    JsonNode items = root["items"];
    ASSERT_TRUE(items.isArray());
    ASSERT_EQ(2u, items.size());
    EXPECT_EQ("one", items[0].asString());
    EXPECT_EQ("two", items[1].asString());
    EXPECT_TRUE(root["empty"].isNull());
}

TEST(TcJsonNodeTest, supportsSafeDefaultsAndStrictAccess)
{
    JsonNode root = TC_Json::parse("{\"name\":\"tars\",\"count\":3}");

    EXPECT_FALSE(root["missing"].exists());
    EXPECT_TRUE(root["missing"].isNull());
    EXPECT_EQ("fallback", root["missing"].asString("fallback"));
    EXPECT_EQ(42, root["missing"].asInt64(42));
    EXPECT_DOUBLE_EQ(2.5, root.getPath("missing.value").asDouble(2.5));

    EXPECT_THROW(root.at("missing"), TC_Json_Exception);
    EXPECT_THROW(root.atPath("missing.value"), TC_Json_Exception);
    EXPECT_THROW(root.atPath("name.value"), TC_Json_Exception);
    EXPECT_THROW(root["name"].asInt64(), TC_Json_Exception);
    EXPECT_THROW(root["count"].asBool(), TC_Json_Exception);

    EXPECT_FALSE(root["count"][0].exists());
    EXPECT_THROW(root["count"].at(0), TC_Json_Exception);
    EXPECT_THROW(root["missing"].at("child"), TC_Json_Exception);
}

TEST(TcJsonNodeTest, supportsPathAccessAndKeysContainingDots)
{
    JsonNode root = TC_Json::parse(
        "{\"user\":{\"profile\":{\"name\":\"tars\"}},"
        "\"user.name\":{\"value\":7}}");

    EXPECT_EQ("tars", root.atPath("user.profile.name").asString());
    EXPECT_EQ("tars", root.atPath(vector<string>{"user", "profile", "name"}).asString());
    EXPECT_EQ(7, root.atPath(vector<string>{"user.name", "value"}).asInt64());
    EXPECT_EQ(7, root["user.name"]["value"].asInt64());

    EXPECT_THROW(root.atPath("user..profile"), TC_Json_Exception);
    EXPECT_FALSE(root.getPath("user..profile").exists());
}

TEST(TcJsonNodeTest, supportsScalarRootsAndNumericRules)
{
    EXPECT_EQ(123, TC_Json::parse("123").asInt64());
    EXPECT_DOUBLE_EQ(1.25, TC_Json::parse("1.25").asDouble());
    EXPECT_EQ("text", TC_Json::parse("\"text\"").asString());
    EXPECT_TRUE(TC_Json::parse("true").asBool());
    EXPECT_EQ(9, TC_Json::parse("null").asInt64(9));

    EXPECT_DOUBLE_EQ(123.0, TC_Json::parse("123").asDouble());
    EXPECT_THROW(TC_Json::parse("1.25").asInt64(), TC_Json_Exception);
}

TEST(TcJsonNodeTest, serializesAndParsesAgain)
{
    JsonNode root = TC_Json::parse("[1,true,null,\"text\",{\"id\":2}]");
    EXPECT_EQ("[1,true,null,\"text\",{\"id\":2}]", root.toJson());

    JsonNode roundTrip = TC_Json::parse(root.toJson());
    EXPECT_EQ(5u, roundTrip.size());
    EXPECT_EQ(1, roundTrip[0].asInt64());
    EXPECT_TRUE(roundTrip[1].asBool());
    EXPECT_TRUE(roundTrip[2].isNull());
    EXPECT_EQ("text", roundTrip[3].asString());
    EXPECT_EQ(2, roundTrip[4]["id"].asInt64());
}

TEST(TcJsonNodeTest, supportsVectorAndFileInput)
{
    const string text = "{\"name\":\"file\",\"port\":1234}";
    vector<char> buffer(text.begin(), text.end());
    EXPECT_EQ("file", TC_Json::parse(buffer)["name"].asString());

    const string fileName =
        "tc_json_parse_file_" + TC_Common::tostr(TC_Common::now2ms()) + ".json";
    TC_File::save2file(fileName, text);

    try
    {
        JsonNode root = TC_Json::parseFile(fileName);
        EXPECT_EQ("file", root["name"].asString());
        EXPECT_EQ(1234, root["port"].asInt64());
    }
    catch (...)
    {
        TC_File::removeFile(fileName, false);
        throw;
    }
    TC_File::removeFile(fileName, false);

    EXPECT_THROW(TC_Json::parseFile(fileName), TC_Json_Exception);
}

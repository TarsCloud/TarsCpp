#include "util/tc_yaml.h"

#include <limits>
#include <sstream>

#include "gtest/gtest.h"
#include "util/tc_common.h"
#include "util/tc_file.h"

using namespace tars;

namespace
{

YamlValueMapPtr asMap(const YamlValuePtr &value)
{
    return std::dynamic_pointer_cast<YamlValueMap>(value);
}
YamlValueSequencePtr asSequence(const YamlValuePtr &value)
{
    return std::dynamic_pointer_cast<YamlValueSequence>(value);
}

YamlValueStringPtr asString(const YamlValuePtr &value)
{
    return std::dynamic_pointer_cast<YamlValueString>(value);
}

}

TEST(TcYamlTest, parsesNestedConfiguration)
{
    const std::string text =
        "name: tars\n"
        "enabled: true\n"
        "count: 10\n"
        "ratio: 1.25\n"
        "server:\n"
        "  host: 127.0.0.1\n"
        "  port: 10000\n"
        "items:\n"
        "  - one\n"
        "  - two\n";

    YamlValueMapPtr root = asMap(TC_Yaml::getValue(text));
    ASSERT_TRUE(root);
    ASSERT_EQ(eYamlTypeString, root->get("name")->getType());
    EXPECT_EQ("tars", asString(root->get("name"))->value);
    EXPECT_TRUE(std::dynamic_pointer_cast<YamlValueBoolean>(root->get("enabled"))->value);
    EXPECT_EQ(10, std::dynamic_pointer_cast<YamlValueInteger>(root->get("count"))->value);
    EXPECT_DOUBLE_EQ(1.25, std::dynamic_pointer_cast<YamlValueFloat>(root->get("ratio"))->value);

    YamlValueMapPtr server = asMap(root->get("server"));
    ASSERT_TRUE(server);
    EXPECT_EQ("127.0.0.1", asString(server->get("host"))->value);
    EXPECT_EQ(10000, std::dynamic_pointer_cast<YamlValueInteger>(server->get("port"))->value);

    YamlValueSequencePtr items = asSequence(root->get("items"));
    ASSERT_TRUE(items);
    ASSERT_EQ(2u, items->value.size());
    EXPECT_EQ("one", asString(items->value[0])->value);
    EXPECT_EQ("two", asString(items->value[1])->value);
}

TEST(TcYamlTest, parsesQuotesCommentsAndBlockScalars)
{
    const std::string text =
        "single: 'it''s # text' # comment\n"
        "double: \"line\\nnext \\u4e2d\\u6587\"\n"
        "literal: |-\n"
        "  first\n"
        "  second\n"
        "folded: >\n"
        "  first\n"
        "  second\n";

    YamlValueMapPtr root = asMap(TC_Yaml::getValue(text));
    ASSERT_TRUE(root);
    EXPECT_EQ("it's # text", asString(root->get("single"))->value);
    EXPECT_EQ("line\nnext 中文", asString(root->get("double"))->value);
    EXPECT_EQ("first\nsecond", asString(root->get("literal"))->value);
    EXPECT_EQ("first second\n", asString(root->get("folded"))->value);
}

TEST(TcYamlTest, parsesVectorAndScalarRootValues)
{
    std::vector<char> buffer;
    const std::string text = "- 1\n- false\n- null\n";
    buffer.assign(text.begin(), text.end());

    YamlValueSequencePtr sequence = asSequence(TC_Yaml::getValue(buffer));
    ASSERT_TRUE(sequence);
    ASSERT_EQ(3u, sequence->value.size());
    EXPECT_EQ(1, std::dynamic_pointer_cast<YamlValueInteger>(sequence->value[0])->value);
    EXPECT_FALSE(std::dynamic_pointer_cast<YamlValueBoolean>(sequence->value[1])->value);
    EXPECT_EQ(eYamlTypeNull, sequence->value[2]->getType());

    YamlValuePtr scalar = TC_Yaml::getValue("true\n");
    ASSERT_TRUE(scalar);
    EXPECT_EQ(eYamlTypeBoolean, scalar->getType());
}

TEST(TcYamlTest, parsesSequenceOfMaps)
{
    const std::string text =
        "servers:\n"
        "  - name: one\n"
        "    port: 10001\n"
        "  - name: two\n"
        "    port: 10002\n";

    YamlValueMapPtr root = asMap(TC_Yaml::getValue(text));
    YamlValueSequencePtr servers = asSequence(root->get("servers"));
    ASSERT_TRUE(servers);
    ASSERT_EQ(2u, servers->value.size());
    EXPECT_EQ("one", asString(asMap(servers->value[0])->get("name"))->value);
    EXPECT_EQ(10002, std::dynamic_pointer_cast<YamlValueInteger>(
        asMap(servers->value[1])->get("port"))->value);
}

TEST(TcYamlTest, rejectsInvalidInputWithLocation)
{
    try
    {
        TC_Yaml::getValue("root:\n  child: 1\n   broken: 2\n");
        FAIL() << "expected TC_Yaml_Exception";
    }
    catch (const TC_Yaml_Exception &ex)
    {
        EXPECT_NE(std::string::npos, std::string(ex.what()).find("line 3"));
    }

    EXPECT_THROW(TC_Yaml::getValue("a: 1\na: 2\n"), TC_Yaml_Exception);
    EXPECT_THROW(TC_Yaml::getValue("a: [1, 2]\n"), TC_Yaml_Exception);
    EXPECT_THROW(TC_Yaml::getValue("a: true\n---\nb: false\n"), TC_Yaml_Exception);
}

TEST(TcYamlTest, handlesIntegerBoundaries)
{
    std::ostringstream text;
    text << "min: " << std::numeric_limits<std::int64_t>::min() << "\n"
         << "max: " << std::numeric_limits<std::int64_t>::max() << "\n";

    YamlValueMapPtr root = asMap(TC_Yaml::getValue(text.str()));
    EXPECT_EQ(std::numeric_limits<std::int64_t>::min(),
              std::dynamic_pointer_cast<YamlValueInteger>(root->get("min"))->value);
    EXPECT_EQ(std::numeric_limits<std::int64_t>::max(),
              std::dynamic_pointer_cast<YamlValueInteger>(root->get("max"))->value);
}

TEST(TcYamlTest, handlesLargeDocumentLinearly)
{
    std::string text;
    text.reserve(5000 * 16);
    for (int i = 0; i < 5000; ++i)
    {
        text += "key";
        text += std::to_string(i);
        text += ": ";
        text += std::to_string(i);
        text += "\n";
    }

    YamlValueMapPtr root = asMap(TC_Yaml::getValue(text));
    ASSERT_TRUE(root);
    ASSERT_EQ(5000u, root->value.size());
    EXPECT_EQ(4999, std::dynamic_pointer_cast<YamlValueInteger>(root->get("key4999"))->value);
}

TEST(TcYamlNodeTest, supportsConvenientTypedAccess)
{
    const std::string text =
        "server:\n"
        "  host: 127.0.0.1\n"
        "  port: 10000\n"
        "  ratio: 1.5\n"
        "  enabled: true\n"
        "items:\n"
        "  - first\n"
        "  - second\n";

    YamlNode root = TC_Yaml::parse(text);
    ASSERT_TRUE(root.exists());
    ASSERT_TRUE(root.isMap());
    EXPECT_EQ(2u, root.size());

    YamlNode server = root["server"];
    ASSERT_TRUE(server.isMap());
    EXPECT_EQ("127.0.0.1", server["host"].asString());
    EXPECT_EQ(10000, server["port"].asInt64());
    EXPECT_DOUBLE_EQ(1.5, server["ratio"].asDouble());
    EXPECT_TRUE(server["enabled"].asBool());

    YamlNode items = root["items"];
    ASSERT_TRUE(items.isSequence());
    ASSERT_EQ(2u, items.size());
    EXPECT_EQ("first", items[0].asString());
    EXPECT_EQ("second", items[1].asString());
}

TEST(TcYamlNodeTest, supportsSafeDefaultsAndStrictAccess)
{
    YamlNode root = TC_Yaml::parse("name: tars\ncount: 3\n");

    EXPECT_FALSE(root["missing"].exists());
    EXPECT_TRUE(root["missing"].isNull());
    EXPECT_EQ("fallback", root["missing"].asString("fallback"));
    EXPECT_EQ(42, root["missing"].asInt64(42));
    EXPECT_DOUBLE_EQ(2.5, root.getPath("missing.value").asDouble(2.5));

    EXPECT_THROW(root.at("missing"), TC_Yaml_Exception);
    EXPECT_THROW(root.atPath("missing.value"), TC_Yaml_Exception);
    EXPECT_THROW(root.atPath("name.value"), TC_Yaml_Exception);
    EXPECT_THROW(root["name"].asInt64(), TC_Yaml_Exception);
    EXPECT_THROW(root["count"].asBool(), TC_Yaml_Exception);
    EXPECT_FALSE(root["count"][0].exists());
    EXPECT_THROW(root["count"].at(0), TC_Yaml_Exception);
}

TEST(TcYamlNodeTest, supportsPathAccessAndNullValues)
{
    YamlNode root = TC_Yaml::parse(
        "database:\n"
        "  connection:\n"
        "    timeout: 3000\n"
        "  optional: null\n");

    EXPECT_EQ(3000, root.atPath("database.connection.timeout").asInt64());
    EXPECT_EQ(3000, root.getPath("database.connection.timeout").asInt64());
    EXPECT_TRUE(root["database"]["optional"].isNull());
    EXPECT_EQ(99, root.getPath("database.optional.value").asInt64(99));
    EXPECT_EQ(3000, root.atPath("").at("database").atPath("connection.timeout").asInt64());
}

TEST(TcYamlNodeTest, parsesFile)
{
    const std::string fileName =
        "tc_yaml_parse_file_" + TC_Common::tostr(TC_Common::now2ms()) + ".yaml";
    TC_File::save2file(fileName, "name: file\nport: 1234\n");

    try
    {
        YamlNode root = TC_Yaml::parseFile(fileName);
        EXPECT_EQ("file", root["name"].asString());
        EXPECT_EQ(1234, root["port"].asInt64());
    }
    catch (...)
    {
        TC_File::removeFile(fileName, false);
        throw;
    }
    TC_File::removeFile(fileName, false);

    EXPECT_THROW(TC_Yaml::parseFile(fileName), TC_Yaml_Exception);
}

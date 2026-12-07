#include "util/tc_xml.h"

#include "gtest/gtest.h"
#include "util/tc_common.h"
#include "util/tc_file.h"

using namespace tars;

TEST(TcXmlNodeTest, supportsNestedElementsAndText)
{
    XmlNode root = TC_Xml::parse(
        "<root><server><host>127.0.0.1</host><port>10000</port></server></root>");

    ASSERT_TRUE(root.exists());
    ASSERT_TRUE(root.isElement());
    ASSERT_TRUE(root["root"].isElement());
    EXPECT_EQ(1u, root["root"].size());
    EXPECT_EQ("127.0.0.1", root["root"]["server"]["host"].asString());
    EXPECT_EQ("10000", root.atPath("/root/server/port").asString());
    EXPECT_EQ("fallback", root.getPath("/root/server/missing").asString("fallback"));
}

TEST(TcXmlNodeTest, supportsRepeatedElementsAndCdata)
{
    XmlNode root = TC_Xml::parse(
        "<root><item>one</item><item>two</item>"
        "<message><![CDATA[<hello>world</hello>]]></message></root>");

    XmlNode items = root["root"]["item"];
    ASSERT_TRUE(items.isArray());
    ASSERT_EQ(2u, items.size());
    EXPECT_EQ("one", items[0].asString());
    EXPECT_EQ("two", items[1].asString());
    EXPECT_TRUE(root["root"]["message"].isCData());
    EXPECT_EQ("<hello>world</hello>", root["root"]["message"].asString());
}

TEST(TcXmlNodeTest, supportsSafeDefaultsAndStrictAccess)
{
    XmlNode root = TC_Xml::parse("<root><name>tars</name><items><item>one</item></items></root>");

    EXPECT_FALSE(root["missing"].exists());
    EXPECT_EQ("fallback", root["missing"].asString("fallback"));
    EXPECT_THROW(root.at("missing"), TC_Xml_Exception);
    EXPECT_THROW(root.atPath("root.missing"), TC_Xml_Exception);
    EXPECT_THROW(root["root"]["items"].at(0), TC_Xml_Exception);
    EXPECT_THROW(root["root"]["items"].asString(), TC_Xml_Exception);
    EXPECT_THROW(root["root"]["items"]["item"].at(1), TC_Xml_Exception);
}

TEST(TcXmlNodeTest, supportsPathAccessAndNamesContainingDots)
{
    XmlNode root = TC_Xml::parse("<root><server.name><value>7</value></server.name></root>");

    EXPECT_EQ("7", root.atPath("root/server.name/value").asString());
    EXPECT_EQ("7", root.atPath(vector<string>{"root", "server.name", "value"}).asString());
    EXPECT_EQ("7", root["root"]["server.name"]["value"].asString());
    EXPECT_THROW(root.atPath("root//server.name"), TC_Xml_Exception);
    EXPECT_FALSE(root.getPath("root//server.name").exists());
}

TEST(TcXmlNodeTest, supportsVectorAndFileInput)
{
    const string text = "<root><name>file</name><port>1234</port></root>";
    vector<char> buffer(text.begin(), text.end());
    EXPECT_EQ("file", TC_Xml::parse(buffer)["root"]["name"].asString());

    const string fileName =
        "tc_xml_parse_file_" + TC_Common::tostr(TC_Common::now2ms()) + ".xml";
    TC_File::save2file(fileName, text);

    try
    {
        XmlNode root = TC_Xml::parseFile(fileName);
        EXPECT_EQ("file", root["root"]["name"].asString());
        EXPECT_EQ("1234", root["root"]["port"].asString());
    }
    catch (...)
    {
        TC_File::removeFile(fileName, false);
        throw;
    }
    TC_File::removeFile(fileName, false);

    EXPECT_THROW(TC_Xml::parseFile(fileName), TC_Xml_Exception);
}

TEST(TcXmlNodeTest, serializesRootAndChild)
{
    XmlNode root = TC_Xml::parse("<root><value>text</value></root>");

    string xml = root.toXml(false);
    EXPECT_NE(string::npos, xml.find("<root>"));
    EXPECT_NE(string::npos, xml.find("<value>text</value>"));

    string childXml = root["root"]["value"].toXml(false);
    EXPECT_NE(string::npos, childXml.find("<value>"));
    EXPECT_NE(string::npos, childXml.find("text</value>"));

    XmlValueObjPtr object = new XmlValueObj();
    object->value["root"] = XmlValueObjPtr(new XmlValueObj());
    XmlValueObjPtr rootValue = XmlValueObjPtr::dynamicCast(object->value["root"]);
    rootValue->value["value"] = XmlValueStringPtr(new XmlValueString(string("<a>&>")));
    string escapedXml = TC_Xml::writeValue(object, false);
    EXPECT_NE(string::npos, escapedXml.find("&lt;a&gt;&amp;&gt;"));
    EXPECT_EQ("<a>&>", TC_Xml::parse(escapedXml)["root"]["value"].asString());

    EXPECT_TRUE(root["root"]["missing"].toXml(false).empty());
}

TEST(TcXmlNodeTest, rejectsMalformedXml)
{
    EXPECT_THROW(TC_Xml::parse("<root>"), TC_Xml_Exception);
    EXPECT_THROW(TC_Xml::parse("<root>&unknown;</root>"), TC_Xml_Exception);
}

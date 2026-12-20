//
// Created by jarod on 2021/8/09.
//

#include <cfenv>
#include "util/tc_common.h"
#include <cmath>
#include <random>
#include <sstream>
#include <locale>
#include <stdexcept>
#include <limits>
#include "util/tc_json.h"
#include "gtest/gtest.h"
#include "../server/Hello.h"

using namespace tars;
using namespace Test;

class JsonTest : public testing::Test
{
public:
    //添加日志
    static void SetUpTestCase()
    {
//        cout<<"SetUpTestCase"<<endl;
    }
    static void TearDownTestCase()
    {
//        cout<<"TearDownTestCase"<<endl;
    }
    virtual void SetUp()   //TEST跑之前会执行SetUp
    {
//        cout<<"SetUp"<<endl;
    }
    virtual void TearDown() //TEST跑完之后会执行TearDown
    {
//        cout<<"TearDown"<<endl;
    }

    JsonData createJsonValue()
    {
    	JsonData jValue;
    	jValue.c = '4';
    	jValue.s = -43;
    	jValue.i = -423323;
    	jValue.l = -42342344;
    	jValue.f = 42234.23f;
    	jValue.d = 42.4232f;
    	jValue.uc = '6';
    	jValue.us = 49023;
    	jValue.ui = 90239238;
    	jValue.b = true;
    	jValue.k = KEY1;
    	jValue.ss = "abc";

    	jValue.data[KEY1] = "key1";
    	jValue.data[KEY2] = "key2";

    	jValue.v.push_back(KEY1);
    	jValue.v.push_back(KEY2);

    	jValue.im[1] = "abc";
		jValue.bm[true] = "abc";
		jValue.fm[4.53f] = "abc";

		jValue.bm[true]="abc";
		jValue.iv.push_back(333);
		jValue.dv.push_back(323.323);

    	return jValue;
    }

    JsonMap createJsonMap()
    {
    	JsonKey k;
    	k.i = 10;

    	JsonMap jm;
    	jm.json[k] = createJsonValue();

    	return jm;
    }

	JsonValueArrayPtr  createArray()
	{
		JsonValueArrayPtr pPtr = new JsonValueArray();

		pPtr->value.push_back(new JsonValueString("abc"));
		pPtr->value.push_back(new JsonValueBoolean(true));
		pPtr->value.push_back(new JsonValueBoolean(false));
		pPtr->value.push_back(new JsonValueNum((int64_t)10, true));
		pPtr->value.push_back(new JsonValueNum(11.f, false));

		return pPtr;
	}
};

TEST_F(JsonTest, json)
{
   	int64_t point = 0x100000000000001;

	string buff = "{ \"x\": 72057594037927937}";

	auto d = JsonValueObjPtr::dynamicCast(TC_Json::getValue(buff));

	auto v = JsonValueNumPtr ::dynamicCast(d->get("x"));

	ASSERT_TRUE(v->isInt);
	ASSERT_TRUE(v->lvalue == point);

	//double精度有问题!!!
	ASSERT_TRUE((int64_t)v->value != point);
}

TEST_F(JsonTest, jsonStruct)
{
	JsonData jValue = createJsonValue();

    string v = jValue.writeToJsonString();

    cout << "json1:" << v << endl;

    JsonData jMap2;
    jMap2.readFromJsonString(v);

    cout << "json2:" << jMap2.writeToJsonString() << endl;
    ASSERT_TRUE(jValue == jMap2);
}

TEST_F(JsonTest, fixedArrayElementCapacity)
{
	Int32 exactValues[4] = {0, 0, 0, 0};
	UInt32 exactLen = 0;
	JsonValuePtr exactArray = TC_Json::getValue(R"([1,2,3,4])");
	EXPECT_NO_THROW(tars::JsonInput::readJson(exactValues, 4, exactLen, exactArray, false));
	ASSERT_EQ(4u, exactLen);
	for (size_t i = 0; i < exactLen; ++i)
	{
		EXPECT_EQ(static_cast<Int32>(i + 1), exactValues[i]);
	}

	Int32 directValues[4] = {42, 42, 42, 42};
	UInt32 directLen = 0;
	JsonValuePtr oversizedArray = TC_Json::getValue(R"([1,2,3,4,5])");
	EXPECT_THROW(tars::JsonInput::readJson(directValues, 4, directLen, oversizedArray, false), TC_Json_Exception);
	EXPECT_EQ(0u, directLen);
	for (Int32 value : directValues)
	{
		EXPECT_EQ(42, value);
	}
}


TEST_F(JsonTest, jsonMap)
{
	JsonMap jMap = createJsonMap();

	string v = jMap.writeToJsonString();

	cout << "json1:" << v << endl;

	JsonMap jMap2;
	jMap2.readFromJsonString(v);

	cout << "json2:" << jMap2.writeToJsonString() << endl;
	ASSERT_TRUE(jMap == jMap2);
}

TEST_F(JsonTest, find)
{
	JsonValueArrayPtr aPtr = createArray();

	ASSERT_TRUE(aPtr->find(tars::eJsonTypeNum, "0") == aPtr->value.end());
	ASSERT_TRUE(aPtr->find(tars::eJsonTypeNum, "10") != aPtr->value.end());
	ASSERT_TRUE(aPtr->find(tars::eJsonTypeNum, "11.f") != aPtr->value.end());
	ASSERT_TRUE(aPtr->find(tars::eJsonTypeBoolean, "true") != aPtr->value.end());
	ASSERT_TRUE(aPtr->find(tars::eJsonTypeBoolean, "false") != aPtr->value.end());
	ASSERT_TRUE(aPtr->find(tars::eJsonTypeString, "abc") != aPtr->value.end());
	ASSERT_TRUE(aPtr->find(tars::eJsonTypeString, "def") == aPtr->value.end());

	ASSERT_TRUE(aPtr->find(new JsonValueString("abc")) != aPtr->value.end());
	ASSERT_TRUE(aPtr->find(new JsonValueString("def")) == aPtr->value.end());
	ASSERT_TRUE(aPtr->find(new JsonValueNum((int64_t)10, true)) != aPtr->value.end());
	ASSERT_TRUE(aPtr->find(new JsonValueNum(11.f, false)) != aPtr->value.end());
	ASSERT_TRUE(aPtr->find(new JsonValueNum(0., false)) == aPtr->value.end());
	ASSERT_TRUE(aPtr->find(new JsonValueBoolean(false)) != aPtr->value.end());
//	ASSERT_TRUE(aPtr->find(new JsonValueBoolean(true)) != aPtr->value.end());
}

TEST_F(JsonTest, jsonDouble)
{
	JsonDouble jValue;
    jValue.d = 1.32e1;
    string v = jValue.writeToJsonString();

    cout << "json1:" << v << endl;
    v = "{\"d\":1.32e1}";

    jValue.readFromJsonString(v);
    cout << jValue.d << endl;
}
TEST_F(JsonTest, escapedKeysAndDuplicateValues)
{
    auto root = TC_Json::getValue(R"({"a\u4e2d\/\u0000":1,"a中/\u0000":2})");
    EXPECT_EQ(R"({"a中\/\u0000":2})", TC_Json::writeValue(root));
    EXPECT_THROW(TC_Json::getValue(R"({"\uZZZZ":0})"), TC_Json_Exception);
}

TEST_F(JsonTest, escapeRunsAndOutputBuffers)
{
    string input(512, 'x');
    input += "中文";
    input.append("\0\x01\x1f", 3);
    input += "\b\f\n\r\t\"\\/tail";
    JsonValuePtr node = new JsonValueString(input);
    const string expected = "\"" + string(512, 'x') +
        R"(中文\u0000\u0001\u001f\b\f\n\r\t\"\\\/tail")";
    string out = "prefix";
    TC_Json::writeValue(node, out);
    EXPECT_EQ("prefix" + expected, out);
    vector<char> buf(1024, 'x');
    TC_Json::writeValue(node, buf);
    EXPECT_EQ(expected, string(buf.begin(), buf.end()));
    EXPECT_EQ(input, JsonValueStringPtr::dynamicCast(TC_Json::getValue(buf))->value);
}

TEST_F(JsonTest, numericBoundaries)
{
    EXPECT_EQ("-9223372036854775808", TC_Json::writeValue(
        JsonValuePtr(new JsonValueNum(std::numeric_limits<int64_t>::min()))));
    EXPECT_EQ("9223372036854775807", TC_Json::writeValue(
        JsonValuePtr(new JsonValueNum(std::numeric_limits<int64_t>::max()))));
    JsonValueNumPtr n = new JsonValueNum();
    for (double d : {std::numeric_limits<double>::infinity(),
                     -std::numeric_limits<double>::infinity(),
                     std::numeric_limits<double>::quiet_NaN()})
    {
        n->value = d;
        EXPECT_EQ("null", TC_Json::writeValue(n));
    }
    EXPECT_EQ("[ 1.25, [true,false,null,\"\"] ]",
        TC_Json::writeValue(TC_Json::getValue("[1.25,[true,false,null,\"\"]]"), true));
}

TEST_F(JsonTest, doubleFormattingMatchesLegacy)
{
    JsonValueNumPtr n = new JsonValueNum();
    vector<char> buf;
    auto check = [&](double value) {
        n->value = value;
        const string expected = TC_Common::tostr(value);
        EXPECT_EQ(expected, TC_Json::writeValue(n)) << value;
        TC_Json::writeValue(n, buf);
        EXPECT_EQ(expected, string(buf.begin(), buf.end())) << value;
    };
    for (double d : {0.0, -0.0, 0.0000005, -0.0000005, 1.2345675,
                     0.0078125, 0.0234375, 9.9999995, 499999999.9999995, 5e8,
                     numeric_limits<double>::denorm_min()})
    {
        check(d);
        check(std::nextafter(d, 1e10));
        check(std::nextafter(d, -1e10));
    }
    check(numeric_limits<double>::max());
    std::mt19937 rng(42);
    for (int i = 0; i < 5000; ++i)
        check((double(rng()) - 2147483648.0) / (1 + i % 1000));
}

TEST_F(JsonTest, independentNodesAfterArrayGrowth)
{
    JsonValueNumPtr saved;
    {
        auto root = JsonValueArrayPtr::dynamicCast(TC_Json::getValue(
            "[1,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16]"));
        ASSERT_EQ(17u, root->value.size());
        saved = JsonValueNumPtr::dynamicCast(root->value.front());
        saved->lvalue = 42;
        EXPECT_EQ("1", TC_Json::writeValue(root->value[1]));
    }
    EXPECT_EQ("42", TC_Json::writeValue(saved));
    EXPECT_THROW(TC_Json::getValue("[1,2,3,4,5,6,7,8,{"), TC_Json_Exception);
}

TEST_F(JsonTest, reusedVectorMatchesString)
{
    vector<char> buf(4096, 'x');
    for (const string &input : {string(R"({"a":[1.2,true,null,"中\/文",{"b":-3}]})"),
                                string("[]"), string("{}"), string("null")})
    {
        auto root = TC_Json::getValue(input);
        for (bool spaced : {false, true})
        {
            TC_Json::writeValue(root, buf, spaced);
            EXPECT_EQ(TC_Json::writeValue(root, spaced), string(buf.begin(), buf.end()));
        }
    }
    TC_Json::writeValue(JsonValuePtr(), buf);
    EXPECT_EQ("null", string(buf.begin(), buf.end()));
}

TEST_F(JsonTest, directedRoundingUsesLegacyFormat)
{
    const int original = std::fegetround();
    ASSERT_NE(-1, original);
    JsonValuePtr n = new JsonValueNum(1.23456789);
    ASSERT_EQ(0, std::fesetround(FE_DOWNWARD));
    const string expected = TC_Common::tostr(1.23456789);
    const string actual = TC_Json::writeValue(n);
    ASSERT_EQ(0, std::fesetround(original));
    EXPECT_EQ(expected, actual);
}

TEST_F(JsonTest, escapeAtEveryScanOffset)
{
    for (size_t length = 0; length <= 65; ++length)
    {
        for (size_t offset = 0; offset <= length; ++offset)
        {
            const string left(offset, 'a'), right(length - offset, 'b');
            JsonValuePtr node = new JsonValueString(left + "\n" + right);
            const string expected = "\"" + left + "\\n" + right + "\"";
            EXPECT_EQ(expected, TC_Json::writeValue(node));
            vector<char> buf;
            TC_Json::writeValue(node, buf);
            EXPECT_EQ(expected, string(buf.begin(), buf.end()));
        }
    }
}

TEST_F(JsonTest, longStringArrayAndEscapes)
{
    const string prefix = string(64, 'x') + "中文";
    const string item = "\"" + prefix + R"(\/\\\"\u0000\n")";
    string input = "[";
    for (int i = 0; i < 64; ++i)
        input += item + ",";
    input.back() = ']';
    auto root = TC_Json::getValue(input);
    string out = "prefix";
    TC_Json::writeValue(root, out);
    EXPECT_EQ("prefix" + input, out);
    vector<char> buf;
    TC_Json::writeValue(root, buf);
    EXPECT_EQ(input, string(buf.begin(), buf.end()));
}

TEST_F(JsonTest, readStringBlockBoundaries)
{
    for (size_t n = 0; n <= 65; ++n)
    {
        SCOPED_TRACE(n);
        const string prefix(n, 'x');
        const string token = "\"" + prefix + R"(\u4e2d\"\\\n\u0000尾")";
        const string decoded = prefix + "中\"\\\n" + char(0) + "尾";
        const string input = "{" + token + ":[" + token + ",42]}";
        auto root = JsonValueObjPtr::dynamicCast(TC_Json::getValue(input));
        ASSERT_TRUE(root);
        auto array = JsonValueArrayPtr::dynamicCast(root->value.at(decoded));
        ASSERT_TRUE(array);
        ASSERT_EQ(2u, array->value.size());
        EXPECT_EQ(decoded, JsonValueStringPtr::dynamicCast(array->value[0])->value);
        EXPECT_EQ("42", TC_Json::writeValue(array->value[1]));

        const string plain = "\"" + prefix + "\"";
        const vector<char> exact(plain.begin(), plain.end());
        EXPECT_EQ(prefix, JsonValueStringPtr::dynamicCast(TC_Json::getValue(exact))->value);
        for (const string &suffix : {string(), string("\\"), string("\\u123"), string("\\u12zz\"")})
            EXPECT_THROW(TC_Json::getValue("\"" + prefix + suffix), TC_Json_Exception);
    }
}

TEST_F(JsonTest, readStringPreservesEmbeddedZero)
{
    const string payload = string(31, 'x') + char(0) + string(33, 'y');
    EXPECT_EQ(payload, JsonValueStringPtr::dynamicCast(TC_Json::getValue("\"" + payload + "\""))->value);
}

TEST_F(JsonTest, sharedOutputAlias)
{
    for (size_t n : {size_t(0), size_t(15), size_t(4096)})
    {
        JsonValueStringPtr str = new JsonValueString();
        str->value.assign(n, '"');
        JsonValueArrayPtr array = new JsonValueArray();
        array->value.push_back(str);
        array->value.push_back(str);
        const string expected = str->value + TC_Json::writeValue(array);
        TC_Json::writeValue(array, str->value);
        EXPECT_EQ(expected, str->value);
    }
}

TEST_F(JsonTest, parseNumberLimits)
{
    for (const char *s : {"9223372036854775807", "-9223372036854775808"})
        EXPECT_EQ(s, TC_Json::writeValue(TC_Json::getValue(string(s))));
    for (const char *s : {"9223372036854775808", "-9223372036854775809",
                          "184467440737095516160", "1e", "1e+", "1e309"})
        EXPECT_THROW(TC_Json::getValue(string(s)), TC_Json_Exception);
    for (const char *s : {"0.3", "3E-1", "30000000000000000000e-20"})
    {
        auto n = JsonValueNumPtr::dynamicCast(TC_Json::getValue(string(s)));
        EXPECT_FALSE(n->isInt);
        EXPECT_EQ(0.3, n->value);
    }
    auto number = [](const string &s) {
        return JsonValueNumPtr::dynamicCast(TC_Json::getValue(s))->value;
    };
    EXPECT_TRUE(std::signbit(number("-0.0")));
    EXPECT_EQ(0.12345678901234568, number("0.1234567890123456789"));
    EXPECT_EQ(1.0, number("1" + string(150, '0') + "e-150"));
    EXPECT_EQ(0.0, number("1e-9999"));
    EXPECT_TRUE(std::signbit(number("-1e-9999")));
    EXPECT_EQ(std::numeric_limits<double>::denorm_min(), number("4.9406564584124654e-324"));
    EXPECT_EQ(std::numeric_limits<double>::denorm_min(), number("4.94" + string(140, '0') + "e-324"));
    EXPECT_EQ(INT64_MAX, JsonValueNum(1e100).lvalue);
    EXPECT_EQ(INT64_MIN, JsonValueNum(-1e100).lvalue);
    EXPECT_EQ(0, JsonValueNum(std::numeric_limits<double>::quiet_NaN()).lvalue);
}

TEST_F(JsonTest, vectorCapacityAndRollback)
{
    struct Invalid : JsonValue { eJsonType getType() override { return eJsonTypeString; } };
    JsonValueArrayPtr a = new JsonValueArray();
    a->value.push_back(TC_Json::getValue(string("123")));
    vector<char> buf(80000, 'x');
    const char *storage = buf.data();
    TC_Json::writeValue(a, buf);
    EXPECT_EQ(storage, buf.data());
    EXPECT_EQ("[123]", string(buf.begin(), buf.end()));
    a->value.push_back(JsonValuePtr(new Invalid));
    for (size_t n : {size_t(5), size_t(80000)})
    {
        buf.resize(n, 'x');
        const auto original = buf;
        EXPECT_ANY_THROW(TC_Json::writeValue(a, buf));
        EXPECT_EQ(original, buf);
    }
}

TEST_F(JsonTest, escapedArrayReusesStorage)
{
    JsonValueStringPtr text = new JsonValueString();
    for (int i = 0; i < 256; ++i) text->value.push_back(static_cast<char>(i));
    JsonValueArrayPtr array = new JsonValueArray();
    for (int i = 0; i < 40; ++i) array->value.push_back(text);
    const string expected = TC_Json::writeValue(array, true);
    vector<char> out(expected.size(), 'x');
    const char *storage = out.data();
    TC_Json::writeValue(array, out, true);
    EXPECT_EQ(storage, out.data());
    EXPECT_EQ(expected, string(out.begin(), out.end()));
}

TEST_F(JsonTest, alternatingNodeTypes)
{
    string numbers = "[", strings = "[";
    for (int i = 0; i < 10000; ++i)
    {
        numbers += "42,";
        strings += "\"abc\",";
    }
    numbers.back() = strings.back() = ']';
    for (int i = 0; i < 8; ++i)
    {
        const string &input = i % 2 ? numbers : strings;
        EXPECT_EQ(input, TC_Json::writeValue(TC_Json::getValue(input)));
    }
}

TEST_F(JsonTest, rootAndNestedAliasPreserveOriginalBytes)
{
    const string raw = string("a\0\n\\\"", 5) + string(4096, 'x');
    const string escaped = "\"a\\u0000\\n\\\\\\\"" + string(4096, 'x') + "\"";
    JsonValueStringPtr text = new JsonValueString(raw);
    TC_Json::writeValue(text, text->value);
    EXPECT_EQ(raw + escaped, text->value);

    text->value = raw;
    JsonValueObjPtr child = new JsonValueObj;
    child->value["key"] = text;
    JsonValueArrayPtr root = new JsonValueArray;
    root->value.push_back(child);
    root->value.push_back(text);
    TC_Json::writeValue(root, text->value, true);
    EXPECT_EQ(raw + "[ {\"key\":" + escaped + "}, " + escaped + " ]", text->value);
}

TEST_F(JsonTest, exactIntegerAndFloatingProjections)
{
    struct Case { const char *input; int64_t projected; bool integer; };
    const Case cases[] = {
        {"9007199254740993", INT64_C(9007199254740993), true},
        {"-9223372036854775808", INT64_MIN, true},
        {"9223372036854775807", INT64_MAX, true},
        {"9223372036854775808.0", INT64_MAX, false},
        {"-9223372036854775809e0", INT64_MIN, false},
        {"18446744073709551616e-19", 1, false},
        {"-1.99E+0", -1, false},
        {"-0e999", 0, false}
    };
    for (const auto &c : cases)
    {
        SCOPED_TRACE(c.input);
        const string token(c.input);
        // The vector has no terminating zero.
        auto n = JsonValueNumPtr::dynamicCast(
            TC_Json::getValue(vector<char>(token.begin(), token.end())));
        ASSERT_TRUE(n.get());
        EXPECT_EQ(c.integer, n->isInt);
        EXPECT_EQ(c.projected, n->lvalue);
        if (c.integer) { EXPECT_EQ(token, TC_Json::writeValue(n)); }
        if (token == "-0e999") { EXPECT_TRUE(std::signbit(n->value)); }
    }
    EXPECT_EQ(INT64_MAX, JsonValueNum(std::numeric_limits<double>::infinity()).lvalue);
    EXPECT_EQ(INT64_MIN, JsonValueNum(-std::numeric_limits<double>::infinity()).lvalue);
}

TEST_F(JsonTest, decimalRoundingAcrossConversionBoundaries)
{
    // Compare exact doubles, including the 15-digit and 128-byte boundaries.
    vector<string> tokens = {"0.3", "0.30000000000000004", "1.7976931348623157e308",
        "2.2250738585072014e-308",
        "1.00000000000000011102230246251565404236316680908203125"};
    for (int length : {126, 127, 128, 129})
        tokens.push_back("1." + string(length - 5, '2') + "e-1");
    std::mt19937 rng(20261206);
    for (int digits = 13; digits <= 18; ++digits)
    {
        for (int i = 0; i < 40; ++i)
        {
            string token = i % 2 ? "-1." : "1.";
            for (int j = 1; j < digits; ++j) token += char('0' + rng() % 10);
            tokens.push_back(token);
            tokens.push_back(token + "E+0");
        }
    }
    for (const auto &token : tokens)
    {
        SCOPED_TRACE(token);
        std::istringstream input(token);
        input.imbue(std::locale::classic());
        double expected = 0;
        ASSERT_TRUE(input >> expected);
        auto actual = JsonValueNumPtr::dynamicCast(TC_Json::getValue(token));
        ASSERT_TRUE(actual.get());
        EXPECT_FALSE(actual->isInt);
        EXPECT_EQ(expected, actual->value);
    }
}

TEST_F(JsonTest, malformedNumbersDoNotPoisonNextDocument)
{
    for (const char *token : {"-", "1.", "-1.e2", "1e", "1E-", "1e++2", "1e--2",
                              "1e2.3", "1.2.3", "1e9999", "-9223372036854775809"})
    {
        SCOPED_TRACE(token);
        EXPECT_THROW(TC_Json::getValue(string("[true,") + token + ",null]"), TC_Json_Exception);
        EXPECT_EQ("[true,125,null]", TC_Json::writeValue(
            TC_Json::getValue(string("[true,1.25e2,null]"))));
    }
    EXPECT_THROW(TC_Json::getValue(string(4096, '9')), TC_Json_Exception);
}

TEST_F(JsonTest, vectorOverwriteAtCapacityBoundaries)
{
    JsonValueStringPtr text = new JsonValueString(string(65536, 'a'));
    JsonValueArrayPtr array = new JsonValueArray;
    array->value.push_back(new JsonValueString(""));
    array->value.push_back(text);
    for (bool spaces : {false, true})
    {
        for (size_t old : {size_t(65535), size_t(65536), size_t(65537)})
        {
            for (size_t spare : {size_t(0), size_t(4095), size_t(4096)})
            {
                SCOPED_TRACE(testing::Message() << old << "/" << spare << "/" << spaces);
                vector<char> out(old + spare, '!');
                out.resize(old);
                for (char last : {'a', '\0', '\n', 'a'})
                {
                    text->value.back() = last;
                    const string expected = TC_Json::writeValue(array, spaces);
                    const size_t capacity = out.capacity();
                    const char *storage = out.data();
                    TC_Json::writeValue(array, out, spaces);
                    EXPECT_EQ(expected, string(out.begin(), out.end()));
                    if (expected.size() <= capacity) { EXPECT_EQ(storage, out.data()); }
                }
                TC_Json::writeValue(JsonValuePtr(), out);
                EXPECT_EQ("null", string(out.begin(), out.end()));
            }
        }
    }
}

TEST_F(JsonTest, derivedStringFailurePreservesBinaryOutput)
{
    struct ThrowingString : JsonValueString
    {
        eJsonType getType() override { throw std::runtime_error("custom node"); }
    };
    JsonValueArrayPtr array = new JsonValueArray;
    array->value.push_back(new JsonValueString(string(70000, 'x')));
    array->value.push_back(new ThrowingString);
    for (size_t n : {size_t(0), size_t(3), size_t(65536)})
    {
        vector<char> out(n, '\0');
        if (n) out.back() = '!';
        const auto original = out;
        EXPECT_THROW(TC_Json::writeValue(array, out), std::runtime_error);
        EXPECT_EQ(original, out);
        TC_Json::writeValue(array->value.front(), out);
        EXPECT_EQ(TC_Json::writeValue(array->value.front()), string(out.begin(), out.end()));
    }
}

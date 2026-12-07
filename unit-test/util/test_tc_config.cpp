#include "util/tc_config.h"
#include "gtest/gtest.h"

#include <string>
#include <vector>

using namespace std;
using namespace tars;

namespace
{

class ConfigWithDomainAccess : public TC_Config
{
public:
	TC_ConfigDomain &root() { return _root; }
	const TC_ConfigDomain &root() const { return _root; }
};

template<typename Operation>
string configError(Operation operation)
{
	try
	{
		operation();
		return {};
	}
	catch(const TC_Config_Exception &error)
	{
		return error.what();
	}
}

void mergeThroughText(TC_Config &target, const TC_Config &source, bool update)
{
	const auto &first = update ? target : source;
	const auto &second = update ? source : target;
	string text = first.tostr();
	text += second.tostr();
	target.parseString(text);
}

void expectSameDomainTree(const TC_ConfigDomain &expected, const TC_ConfigDomain &actual)
{
	SCOPED_TRACE(expected.getName());
	EXPECT_EQ(expected.getName(), actual.getName());
	EXPECT_EQ(expected.getParamMap(), actual.getParamMap());
	EXPECT_EQ(expected.getKey(), actual.getKey());
	EXPECT_EQ(expected.getLine(), actual.getLine());
	EXPECT_EQ(expected.getSubDomain(), actual.getSubDomain());

	const auto &expectedChildren = expected.getDomainMap();
	const auto &actualChildren = actual.getDomainMap();
	ASSERT_EQ(expectedChildren.size(), actualChildren.size());
	for(const auto &entry : expectedChildren)
	{
		SCOPED_TRACE(entry.first);
		const auto child = actualChildren.find(entry.first);
		ASSERT_NE(actualChildren.end(), child);
		ASSERT_NE(nullptr, child->second);
		expectSameDomainTree(*entry.second, *child->second);
	}
}

}

class UtilConfigTest : public testing::Test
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

#define CONFIG "<root>\r\n</root>"


TEST_F(UtilConfigTest, config_test)
{
	TC_Config conf;
	conf.parseString(CONFIG);

	conf.set("/root<abc>", "def");

	ASSERT_TRUE(conf.get("/root<abc>") == "def");

	conf.set("/root/test<abc>", "defdef");

	ASSERT_TRUE(conf.get("/root/test<abc>") == "defdef");

	conf.erase("/root/test<abc>");

	ASSERT_TRUE(conf.get("/root/test<abc>") == "");

	conf.eraseDomain("/root/test");

	auto v =conf.getDomainVector("/root");
	ASSERT_TRUE(v.empty());

}

TEST_F(UtilConfigTest, preservesParameterOrder)
{
	TC_Config conf;
	conf.parseString("<root>\nz=first\nb=second\nz=last\n</root>");

	EXPECT_EQ((vector<string>{"b", "z"}), conf.getDomainKey("/root"));
	EXPECT_EQ("last", conf.get("/root<z>"));
	EXPECT_EQ((vector<string>{"z=first", "b=second", "z=last"}), conf.getDomainLine("/root"));

	ASSERT_EQ(0, conf.insertDomainParam("/root", {{"c", "new"}, {"a", "new"}, {"b", "overwritten"}}, false));
	conf.set("/root<z>", "updated");
	conf.set("/root<d>", "added");

	EXPECT_EQ((vector<string>{"b", "z", "a", "c", "d"}), conf.getDomainKey("/root"));
	EXPECT_EQ("<root>\n  b=overwritten\n  z=updated\n  a=new\n  c=new\n  d=added\n</root>\n", conf.tostr());
}

TEST_F(UtilConfigTest, handlesMissingParameters)
{
	TC_Config conf;
	conf.parseString("<root>\npresent=value\nempty=\n<child>\npresent=nested\n</child>\n</root>");

	EXPECT_EQ("value", conf.get("/root<present>", "fallback"));
	EXPECT_EQ("", conf.get("/root<empty>", "fallback"));
	EXPECT_EQ("", conf.get("/root<missing>"));
	EXPECT_EQ("fallback", conf.get("/root<missing>", "fallback"));
	EXPECT_EQ("fallback", conf.get("/missing<key>", "fallback"));
	EXPECT_EQ("nested", conf.get("/root//child/<present>", "fallback"));
	EXPECT_EQ("value", conf["/root<present>"]);
	EXPECT_EQ("", conf["/root<empty>"]);
	EXPECT_THROW(conf.get("/root<malformed", "fallback"), TC_Config_Exception);
	EXPECT_THROW(conf.get("root<present>", "fallback"), TC_Config_Exception);
	EXPECT_THROW(conf["/root<missing>"], TC_ConfigNoParam_Exception);
	EXPECT_THROW(conf["/missing<key>"], TC_ConfigNoParam_Exception);
}

TEST_F(UtilConfigTest, serializesDomainsInOrder)
{
	TC_Config conf;
	conf.parseString("<zeta>\n</zeta>\nglobal=ignored\n<alpha>\n<second>\n</second>\n<first>\n</first>\n</alpha>");
	conf.set("/alpha/second<key=>", "a=b\\c\r\n\t");
	conf.set("/alpha/second<empty>", "");

	EXPECT_EQ(
		"<alpha>\n"
		"  <second>\n"
		"    key\\==a\\=b\\\\c\\r\\n\\t\n"
		"    empty\n"
		"  </second>\n"
		"  <first>\n"
		"  </first>\n"
		"</alpha>\n"
		"<zeta>\n"
		"</zeta>\n",
		conf.tostr());

	TC_ConfigDomain domain("outer");
	domain.addSubDomain("inner")->setParamValue("flag", "");
	EXPECT_EQ("  <outer>\n    <inner>\n      flag\n    </inner>\n  </outer>\n", domain.tostr(1));
	EXPECT_EQ("<outer>\n<inner>\n  flag\n</inner>\n</outer>\n", domain.tostr(-1));
}

TEST_F(UtilConfigTest, joinsConfigsInPrecedenceOrder)
{
	TC_Config base, overlay;
	base.parseString("global=old\n<root>\nshared=old\nlocal=keep\n</root>");
	overlay.parseString("global=new\n<root>\nshared=new\nextra=add\n</root>");
	overlay.set("/root<extra>", " add ");

	TC_Config updated(base);
	updated.joinConfig(overlay, true);
	EXPECT_EQ("new", updated.get("/root<shared>"));
	EXPECT_EQ("add", updated.get("/root<extra>"));
	EXPECT_EQ("missing", updated.get("/<global>", "missing"));
	EXPECT_EQ((vector<string>{"local", "shared", "extra"}), updated.getDomainKey("/root"));
	EXPECT_EQ((vector<string>{"shared=old", "local=keep", "shared=new", "extra= add"}), updated.getDomainLine("/root"));

	base.joinConfig(overlay, false);
	EXPECT_EQ("old", base.get("/root<shared>"));
	EXPECT_EQ("add", base.get("/root<extra>"));
	EXPECT_EQ("missing", base.get("/<global>", "missing"));
	EXPECT_EQ((vector<string>{"extra", "shared", "local"}), base.getDomainKey("/root"));
	EXPECT_EQ((vector<string>{"shared=new", "extra= add", "shared=old", "local=keep"}), base.getDomainLine("/root"));
}

TEST_F(UtilConfigTest, joinsConfigWithItself)
{
	for(bool update : {false, true})
	{
		SCOPED_TRACE(update);
		TC_Config conf;
		conf.parseString("<root>\na=one\nb=two\n</root>");
		const string serialized = conf.tostr();

		conf.joinConfig(conf, update);

		EXPECT_EQ(serialized, conf.tostr());
		EXPECT_EQ((vector<string>{"a=one", "b=two", "a=one", "b=two"}), conf.getDomainLine("/root"));
	}
}

TEST_F(UtilConfigTest, reportsInvalidCharactersDuringSerialization)
{
	TC_Config conf, invalid;
	conf.parseString("<root>\na=one\n</root>");
	invalid.set("/root<a>", "invalid<value");

	EXPECT_THROW(TC_ConfigDomain::reverse_parse("invalid>value"), TC_Config_Exception);
	EXPECT_THROW(invalid.tostr(), TC_Config_Exception);
	EXPECT_THROW(conf.joinConfig(invalid, true), TC_Config_Exception);
	EXPECT_EQ("one", conf.get("/root<a>"));
}

TEST_F(UtilConfigTest, mergesDomainsInFirstEncounterOrder)
{
	TC_Config base, overlay;
	base.parseString("<zeta>\n</zeta>\n<root>\n<second>\nkey=base\n</second>\n<first>\n</first>\n</root>");
	overlay.parseString("<root>\n<third>\n</third>\n<second>\nkey=overlay\n</second>\n</root>\n<alpha>\n</alpha>");

	TC_Config updated(base);
	updated.joinConfig(overlay, true);
	EXPECT_EQ((vector<string>{"root", "zeta", "alpha"}), updated.getDomainVector("/"));
	EXPECT_EQ((vector<string>{"second", "first", "third"}), updated.getDomainVector("/root"));
	EXPECT_EQ("overlay", updated.get("/root/second<key>"));
	EXPECT_EQ((vector<string>{"key=base", "key=overlay"}), updated.getDomainLine("/root/second"));

	base.joinConfig(overlay, false);
	EXPECT_EQ((vector<string>{"alpha", "root", "zeta"}), base.getDomainVector("/"));
	EXPECT_EQ((vector<string>{"third", "second", "first"}), base.getDomainVector("/root"));
	EXPECT_EQ("base", base.get("/root/second<key>"));
	EXPECT_EQ((vector<string>{"key=overlay", "key=base"}), base.getDomainLine("/root/second"));
}

TEST_F(UtilConfigTest, preservesMergeNormalization)
{
	TC_Config base, overlay;
	base.parseString("<version=1>\n</version=1>");
	base.set("/version=1<key>", "first");
	base.set("/version=1<flag>", "");
	base.set("/version=1< key >", " replacement ");
	overlay.set("/version=1< #comment>", "ignored");
	overlay.set("/version=1<  >", "");
	overlay.set("/version=1<tail\\>", " keep ");
	overlay.set("/version=1<tab>", "\tvalue\n");

	base.joinConfig(overlay, true);

	EXPECT_EQ((vector<string>{"version\\=1"}), base.getDomainVector("/"));
	EXPECT_EQ((vector<string>{"flag", "key", "tail\\= keep", "tab"}), base.getDomainKey("/version\\=1"));
	EXPECT_EQ("replacement", base.get("/version\\=1<key>"));
	EXPECT_EQ("", base.get("/version\\=1<tail\\= keep>", "missing"));
	EXPECT_EQ("\tvalue\n", base.get("/version\\=1<tab>"));
	EXPECT_EQ((vector<string>{"key=first", "flag", "key = replacement", "tail\\\\= keep", "tab=\\tvalue\\n"}),
		base.getDomainLine("/version\\=1"));
}

TEST_F(UtilConfigTest, retainsDomainTagParseErrorsDuringMerge)
{
	TC_Config base, invalid;
	base.parseString("global=drop\n<root>\nkey=value\n</root>");
	invalid.parseString("<a-before>\nkey=before\n</a-before>\n<z-after>\nkey=after\n</z-after>");
	ASSERT_EQ(0, invalid.insertDomain("/", "parent", true));
	ASSERT_EQ(0, invalid.insertDomain("/parent", "/bad", false));

	for(bool update : {false, true})
	{
		SCOPED_TRACE(update);
		TC_Config merged(base);
		EXPECT_EQ("[TC_Config::parse]:parse error! <parent> hasn't match <bad>.",
			configError([&] { merged.joinConfig(invalid, update); }));
		const vector<string> domains = update ? vector<string>{"root", "a-before", "parent"}
		                                      : vector<string>{"a-before", "parent"};
		EXPECT_EQ(domains, merged.getDomainVector("/"));
		EXPECT_EQ((vector<string>{"key=before"}), merged.getDomainLine("/a-before"));
		EXPECT_TRUE(merged.getDomainVector("/parent").empty());
		EXPECT_EQ("missing", merged.get("/<global>", "missing"));
	}
}

TEST_F(UtilConfigTest, continuesAtParentWhenSlashNameClosesCurrentDomain)
{
	ConfigWithDomainAccess invalid;
	auto *outer = invalid.root().addSubDomain("outer");
	auto *inner = outer->addSubDomain("inner");
	inner->setParamValue("where=inner");
	auto *closing = inner->addSubDomain("/inner");
	closing->setParamValue("where=outer");
	closing->addSubDomain("child")->setParamValue("key=value");

	TC_Config base;
	EXPECT_EQ("[TC_Config::parse]:parse error! <outer> hasn't match </inner>.",
		configError([&] { base.joinConfig(invalid, true); }));
	EXPECT_EQ((vector<string>{"inner", "child"}), base.getDomainVector("/outer"));
	EXPECT_EQ((vector<string>{"where=inner"}), base.getDomainLine("/outer/inner"));
	EXPECT_EQ((vector<string>{"where=outer"}), base.getDomainLine("/outer"));
	EXPECT_EQ("value", base.get("/outer/child<key>"));
}

TEST_F(UtilConfigTest, retainsEmptyStackDomainTagError)
{
	TC_Config base, invalid;
	base.parseString("<root>\nkey=value\n</root>");
	ASSERT_EQ(0, invalid.insertDomain("/", "/", true));
	EXPECT_EQ("[TC_Config::parse]:parse error! </> hasn't matched domain.",
		configError([&] { base.joinConfig(invalid, true); }));
	EXPECT_EQ((vector<string>{"root"}), base.getDomainVector("/"));
	EXPECT_EQ("value", base.get("/root<key>"));
}

TEST_F(UtilConfigTest, serializationErrorTakesPrecedenceOverDomainTagError)
{
	TC_Config base, invalid;
	base.parseString("global=keep\n<root>\nkey=value\n</root>");
	ASSERT_EQ(0, invalid.insertDomain("/", "/bad", true));
	invalid.set("/z-after<key>", "invalid<value");

	EXPECT_EQ("[TC_ConfigDomain::reverse_parse] 'invalid<value' is invalid, couldn't be parse!",
		configError([&] { base.joinConfig(invalid, false); }));
	EXPECT_EQ("keep", base.get("/<global>"));
	EXPECT_EQ((vector<string>{"root"}), base.getDomainVector("/"));
	EXPECT_EQ((vector<string>{"key=value"}), base.getDomainLine("/root"));
}

TEST_F(UtilConfigTest, rebuildsLinesFromCurrentValuesOnEachMerge)
{
	TC_Config base, overlay;
	base.parseString("<root>\nshared=first\nshared=base\nremoved=old\nflag\n</root>");
	base.erase("/root<removed>");
	overlay.parseString("<root>\nshared=overlay\n</root>");
	overlay.set("/root<extra>", " added ");

	base.joinConfig(overlay, true);
	EXPECT_EQ((vector<string>{"shared=base", "flag", "shared=overlay", "extra= added"}),
		base.getDomainLine("/root"));
	EXPECT_EQ((vector<string>{"flag", "shared", "extra"}), base.getDomainKey("/root"));

	base.set("/root<shared>", "modified");
	base.erase("/root<extra>");
	base.joinConfig(overlay, false);
	EXPECT_EQ((vector<string>{"shared=overlay", "extra= added", "flag", "shared=modified"}),
		base.getDomainLine("/root"));
	EXPECT_EQ((vector<string>{"extra", "flag", "shared"}), base.getDomainKey("/root"));
	EXPECT_EQ("modified", base.get("/root<shared>"));
	EXPECT_EQ("added", base.get("/root<extra>"));
	EXPECT_EQ("missing", base.get("/root<removed>", "missing"));
	EXPECT_EQ((vector<string>{"shared=overlay"}), overlay.getDomainLine("/root"));
}

TEST_F(UtilConfigTest, matchesTextMergeForValidConfigs)
{
	struct ConfigCase
	{
		const char *name;
		ConfigWithDomainAccess config;
	};

	ConfigCase inputs[] = {
		{"empty", {}},
		{"root parameters", {}},
		{"nested domains", {}},
		{"escaped and normalized fields", {}},
		{"ascending keys", {}},
		{"descending keys", {}},
	};
	inputs[1].config.parseString("rootOnly=value\n");
	inputs[2].config.parseString(
		"<zeta>\n</zeta>\n<root>\nshared=first\nshared=last\n"
		"<second>\nflag\n</second>\n<first>\nkey=value\n</first>\n</root>");
	auto &normalized = inputs[3].config;
	normalized.parseString("<root>\n<first>\n</first>\n<version=1>\n</version=1>\n</root>");
	normalized.set("/root< shared >", " padded ");
	normalized.set("/root< #comment>", "hidden");
	normalized.set("/root<>", "empty key");
	normalized.set("/root<tail\\>", "value");
	normalized.set("/root/first<key=>", "a=b\\c\r\n\t");
	normalized.set("/root/version=1<binary>", string("a\0b", 3));
	for(int i = 0; i < 64; ++i)
	{
		inputs[4].config.set("/root<key" + to_string(i) + ">", "ascending");
		inputs[5].config.set("/root<key" + to_string(63 - i) + ">", "descending");
	}

	for(const auto &left : inputs)
	{
		for(const auto &right : inputs)
		{
			for(bool update : {false, true})
			{
				SCOPED_TRACE(testing::Message() << left.name << ", " << right.name << ", update=" << update);
				ConfigWithDomainAccess actual(left.config), expected(left.config), source(right.config);
				for(int merge = 0; merge < 2; ++merge)
				{
					SCOPED_TRACE(merge);
					ASSERT_NO_THROW(mergeThroughText(expected, right.config, update));
					ASSERT_NO_THROW(actual.joinConfig(source, update));
					expectSameDomainTree(expected.root(), actual.root());
					EXPECT_EQ(expected.tostr(), actual.tostr());
					expectSameDomainTree(right.config.root(), source.root());
				}
			}
		}
	}
}

TEST_F(UtilConfigTest, matchesTextMergeErrorsAndPartialState)
{
	const struct
	{
		const char *description;
		bool nested;
		const char *name;
		const char *renameTo;
	} cases[] = {
		{"unexpected closing tag at root", false, "/bad", nullptr},
		{"closing tag empties the stack", false, "/", nullptr},
		{"mismatched nested closing tag", true, "/bad", nullptr},
		{"closing tag matches its containing domain", true, "/parent", nullptr},
		{"closing tag contains an escaped character", true, "/=parent", nullptr},
		{"leading whitespace in a domain name", true, "name", " name"},
		{"trailing whitespace in a domain name", true, "name", "name "},
	};

	for(const auto &test : cases)
	{
		SCOPED_TRACE(test.description);
		ConfigWithDomainAccess malformed;
		malformed.parseString("<a-before>\nflag\n</a-before>\n<z-after>\nkey=value\n</z-after>");
		auto *parent = test.nested ? malformed.root().addSubDomain("parent") : &malformed.root();
		auto *domain = parent->addSubDomain(test.name);
		if(test.renameTo)
		{
			domain->setName(test.renameTo);
		}

		ConfigWithDomainAccess ordinary;
		ordinary.parseString("global=keep\n<base>\nkey=value\n</base>");
		auto invalidValue = ordinary;
		invalidValue.set("/z-invalid<key>", "unescaped>value");
		auto invalidKey = ordinary;
		invalidKey.root().addSubDomain("z-invalid")->setParamValue("unescaped<key", "");
		auto invalidName = ordinary;
		invalidName.root().addSubDomain("z<invalid");
		const struct
		{
			const char *description;
			const ConfigWithDomainAccess &config;
		} counterparts[] = {
			{"ordinary", ordinary},
			{"invalid value", invalidValue},
			{"invalid key", invalidKey},
			{"invalid name", invalidName},
		};

		for(const auto &other : counterparts)
		{
			for(bool update : {false, true})
			{
				for(bool malformedTarget : {false, true})
				{
					SCOPED_TRACE(testing::Message() << other.description << ", update=" << update
					                              << ", malformedTarget=" << malformedTarget);
					const auto &target = malformedTarget ? malformed : other.config;
					const auto &source = malformedTarget ? other.config : malformed;
					ConfigWithDomainAccess expected(target), actual(target), actualSource(source);

					const auto error = configError([&] { mergeThroughText(expected, source, update); });
					ASSERT_FALSE(error.empty());
					EXPECT_EQ(error, configError([&] { actual.joinConfig(actualSource, update); }));
					expectSameDomainTree(expected.root(), actual.root());
					expectSameDomainTree(source.root(), actualSource.root());
				}
			}
		}

		for(bool update : {false, true})
		{
			SCOPED_TRACE(testing::Message() << "self merge, update=" << update);
			ConfigWithDomainAccess expected(malformed), actual(malformed);
			const auto error = configError([&] { mergeThroughText(expected, expected, update); });
			ASSERT_FALSE(error.empty());
			EXPECT_EQ(error, configError([&] { actual.joinConfig(actual, update); }));
			expectSameDomainTree(expected.root(), actual.root());
		}
	}
}

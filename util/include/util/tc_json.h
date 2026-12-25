
/**
 * Tencent is pleased to support the open source community by making Tars available.
 *
 * Copyright (C) 2016THL A29 Limited, a Tencent company. All rights reserved.
 *
 * Licensed under the BSD 3-Clause License (the "License"); you may not use this file except 
 * in compliance with the License. You may obtain a copy of the License at
 *
 * https://opensource.org/licenses/BSD-3-Clause
 *
 * Unless required by applicable law or agreed to in writing, software distributed 
 * under the License is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR 
 * CONDITIONS OF ANY KIND, either express or implied. See the License for the 
 * specific language governing permissions and limitations under the License.
 */

#pragma once

#include <cstdint>
#include <new>
#include <string>
#include <unordered_map>
#include <vector>
#include <assert.h>
#include <stdio.h>
#include "util/tc_platform.h"

#include "util/tc_autoptr.h"

using namespace std;

namespace tars
{

/**
* 编解码抛出的异常
* Exception thrown by codec
*/
struct TC_Json_Exception : public TC_Exception
{
	TC_Json_Exception(const string &buffer) : TC_Exception(buffer){};
	~TC_Json_Exception() throw(){};
};

enum eJsonType
{
	eJsonTypeString,
	eJsonTypeNum,
	eJsonTypeObj,
	eJsonTypeArray,
	eJsonTypeBoolean,
	eJsonTypeNull,
};

/*
 * json类型的基类。没有任何意义
 * Base class of type json.No meaning.
 */
class UTIL_DLL_API JsonValue : public TC_HandleBase
{
public:
	virtual eJsonType getType()=0;

	// Keep ordinary new/delete (including application placement overloads).
	// Only the final intrusive reference can recycle a built-in node.
	void decRef()
	{
		if (releaseLastReference())
			releaseNode();
	}

private:
	void releaseNode();

public:
	virtual ~JsonValue()
	{
	}
};
typedef TC_AutoPtr<JsonValue> JsonValuePtr;

/*
 * json类型 null
 * json type   null type   
 */
class UTIL_DLL_API JsonValueNull : public JsonValue
{
public:
	JsonValueNull()
	{
	}

	eJsonType getType()
	{
		return eJsonTypeNull;
	}
	virtual ~JsonValueNull()
	{
	}
};
typedef TC_AutoPtr<JsonValueNull> JsonValueNullPtr;

/*
 * json类型 string类型 例如"dd\ndfd"
 * json type   string type   for example: "dd\ndfd"
 */
class UTIL_DLL_API JsonValueString : public JsonValue
{
public:
	JsonValueString(const string & s):value(s)
	{
	}
	JsonValueString()
	{

	}

	eJsonType getType()
	{
		return eJsonTypeString;
	}
	virtual ~JsonValueString()
	{
	}
	string value;
};
typedef TC_AutoPtr<JsonValueString> JsonValueStringPtr;

/*
 * json类型 number类型 例如 1.5e8
 * json type   number type   for example: 1.5e8
 */
class UTIL_DLL_API JsonValueNum : public JsonValue
{
	friend class TC_Json;
	static int64_t integerPart(double d)
	{
		if (d != d) return 0;
		if (d >= -double(INT64_MIN)) return INT64_MAX;
		if (d <= double(INT64_MIN)) return INT64_MIN;
		return static_cast<int64_t>(d);
	}
public:
	JsonValueNum(double d,bool isInt=false):value(d),lvalue(integerPart(d)),isInt(isInt)
	{
	}
	JsonValueNum(int64_t d,bool isInt=true):value(d), lvalue(d),isInt(isInt)
	{
	}
	JsonValueNum()
	{
		isInt=false;
		value=0.0f;
		lvalue = 0;
	}
	eJsonType getType()
	{
		return eJsonTypeNum;
	}
	virtual ~JsonValueNum(){}
public:
	double value;
	int64_t lvalue;
	bool isInt;
};
typedef TC_AutoPtr<JsonValueNum> JsonValueNumPtr;

/*
 * json类型 object类型 例如 {"aa","bb"} 
 * json type   object type  for example: {"aa","bb"} 
 */
class UTIL_DLL_API JsonValueObj: public JsonValue
{
public:
	eJsonType getType()
	{
		return eJsonTypeObj;
	}
	const JsonValuePtr &get(const char *name)
	{
		auto it = value.find(name);

		if(it == value.end())
		{
			char s[64];
			snprintf(s, sizeof(s), "get obj error(key is not exists)[key:%s]", name);
			throw TC_Json_Exception(s);
		}

		return it->second;
	}

	virtual ~JsonValueObj(){}
public:
	unordered_map<string,JsonValuePtr> value;
};
typedef TC_AutoPtr<JsonValueObj> JsonValueObjPtr;

/*
 * json类型 array类型 例如 ["aa","bb"] 
 * json type  array type  for example: ["aa","bb"] 
 */
class UTIL_DLL_API JsonValueArray: public JsonValue
{
public:
	eJsonType getType()
	{
		return eJsonTypeArray;
	}

	/**
	 *
	 * @param p
	 */
	void push_back(const JsonValuePtr & p)
	{
		value.push_back(p);
	}

	/**
	 * 查找某个指定类型的元素
	 * @param type: 目前只支持三种类型: eJsonTypeNum, eJsonTypeBoolean, eJsonTypeString
	 * @param value
	 * @return
	 */
	vector<JsonValuePtr>::iterator  find(eJsonType type, const string &value);

	/**
	 * 查找某个指定类型的元素
	 * @param type: 目前只支持三种类型: eJsonTypeNum, eJsonTypeBoolean, eJsonTypeString
	 * @param value
	 * @return
	 */
	vector<JsonValuePtr>::iterator  find(const JsonValuePtr &value);

	/**
	 *
	 */
	virtual ~JsonValueArray(){}
public:
	vector<JsonValuePtr> value;
};
typedef TC_AutoPtr<JsonValueArray> JsonValueArrayPtr;

/*
 * json类型 boolean类型 例如 true
 * json type  boolean type  for example: true 
 */
class UTIL_DLL_API JsonValueBoolean : public JsonValue
{
public:
	JsonValueBoolean() {}
	JsonValueBoolean(bool b): value(b){}

	eJsonType getType()
	{
		return eJsonTypeBoolean;
	}
	bool getValue()
	{
		return value;
	}
	virtual ~JsonValueBoolean(){}
public:
	bool value;
};
typedef TC_AutoPtr<JsonValueBoolean> JsonValueBooleanPtr;

/**
 * @brief JSON 节点的只读访问门面。
 *
 * operator[] 用于安全访问：key 或 index 不存在、或者当前节点不是
 * 容器时返回空节点。at() 和 atPath() 用于严格访问，失败时抛出
 * TC_Json_Exception。asXXX() 对 null 或缺失节点返回默认值，对类型
 * 不匹配的已存在节点抛出异常。
 *
 * JsonNode 内部复用现有 JsonValuePtr，因此不会改变旧 JSON API 的
 * TC_AutoPtr 生命周期和 ABI。需要直接操作底层节点时，继续使用
 * TC_Json::getValue()。
 */
class UTIL_DLL_API JsonNode
{
public:
    JsonNode();

    bool exists() const;
    bool isNull() const;
    bool isString() const;
    bool isNumber() const;
    bool isBoolean() const;
    bool isObject() const;
    bool isArray() const;
    size_t size() const;

    JsonNode operator[](const string &key) const;
    JsonNode operator[](size_t index) const;

    JsonNode at(const string &key) const;
    JsonNode at(size_t index) const;
    JsonNode atPath(const vector<string> &path) const;
    JsonNode getPath(const vector<string> &path) const;
    JsonNode atPath(const string &path) const;
    JsonNode getPath(const string &path) const;

    string asString(const string &defaultValue = string()) const;
    int64_t asInt64(int64_t defaultValue = 0) const;
    double asDouble(double defaultValue = 0.0) const;
    bool asBool(bool defaultValue = false) const;

    /**
     * 将当前节点重新编码为 JSON 字符串。
     * 空节点按 JSON null 输出。
     */
    string toJson(bool withSpace = false) const;

private:
    friend class TC_Json;

    JsonNode(const JsonValuePtr &value, const string &path);
    JsonNode child(const JsonValuePtr &value, const string &path) const;
    JsonNode missing(const string &path) const;
    JsonNode atPath(const vector<string> &path, bool strict) const;
    void throwType(const char *expected) const;

private:
    JsonValuePtr _value;
    string _path;
};

/*
 * 分析json字符串用到的 读字符的类
 * Classes for parsing read characters used in JSON strings
 */
class UTIL_DLL_API BufferJsonReader
{
	friend class TC_Json;

	/*buffer*/
	const char *        _buf;		///< 缓冲区
	/*buffer length*/
	size_t              _buf_len;	///< 缓冲区长度
	/*current location*/
	size_t              _cur;		///< 当前位置

public:

	BufferJsonReader () :_buf(NULL),_buf_len(0), _cur(0) {}

	void reset() { _cur = 0;}

	void setBuffer(const char * buf, size_t len)
	{
		_buf = buf;
		_buf_len = len;
		_cur = 0;
	}

	void setBuffer(const std::vector<char> &buf)
	{
		_buf = buf.data();
		_buf_len = buf.size();
		_cur = 0;
	}

	size_t getCur()
	{
		return _cur;
	}

	const char * getPoint()
	{
		return _buf+_cur;
	}

	char read()
	{
		check();
		_cur ++;
		return *(_buf+_cur-1);
	}

	char get()
	{
		check();
		return *(_buf+_cur);
	}

	char getBack()
	{
		assert(_cur>0);
		return *(_buf+_cur-1);
	}

	void back()
	{
		assert(_cur>0);
		_cur--;
	}

	void check()
	{
		if (_cur + 1 > _buf_len)
		{
			char s[64];
			snprintf(s, sizeof(s), "buffer overflow when peekBuf, over %u.", (uint32_t)_buf_len);
			throw TC_Json_Exception(s);
		}
	}

	bool hasEnd()
	{
		return _cur >= _buf_len;
	}
};

/*
 * 分析json的类。都是static
 * Analyze json's classes.All static.
 */
class UTIL_DLL_API TC_Json
{
public:
	// 推荐的只读解析入口。
	static JsonNode parse(const string &str);
	static JsonNode parse(const vector<char>& buf);
	static JsonNode parseFile(const string &fileName);

	//json类型到字符串的转换
	//Conversion of JSON type to string
	static string writeValue(const JsonValuePtr & p, bool withSpace = false);
	static void writeValue(const JsonValuePtr & p, string& ostr, bool withSpace = false);
	static void writeValue(const JsonValuePtr & p, vector<char>& buf, bool withSpace = false);

	//json字符串到json结构的转换
	//Conversion of JSON string to JSON structure
	static JsonValuePtr getValue(const string & str);
    static JsonValuePtr getValue(const vector<char>& buf);

	// 两个json串合并, jsonHigh 合并入jsonLow， 如果有相同节点， 那么jsonHigh 覆盖jsonLow的对应节点值
	static string mergeJson(const string& jsonLow, const string& jsonHigh);
	static void mergeJson(const string& jsonLow, const string& jsonHigh, string& jsonRet);
private:

	static void mergeObj(JsonValuePtr from, JsonValuePtr to, vector<string>& path);

	//读取json的value类型 也就是所有的json类型 如果不符合规范会抛异常
	//Reading json's value type means that all JSON types throw an exception if they do not conform to the specification
	static JsonValuePtr getValue(BufferJsonReader & reader);
	//读取json的object 如果不符合规范会抛异常
	//Reading json's object throws an exception if it does not conform to the specification
	static JsonValuePtr getObj(BufferJsonReader & reader);
	//读取json的array(数组) 如果不符合规范会抛异常
	//Reading json's array (array) throws an exception if it does not conform to the specification
	static JsonValuePtr getArray(BufferJsonReader & reader);
	//读取json的string 如 "dfdf" 如果不符合规范会抛异常
	//A string reading json, such as "dfdf", throws an exception if it does not conform to the specification
	static void readString(BufferJsonReader &reader, char head, string &out);
	static JsonValuePtr getString(BufferJsonReader & reader,char head='\"');
	//读取json的数字 如 -213.56 如果不符合规范会抛异常
	//Reading JSON numbers such as -213.56 throws an exception if it does not conform to the specification
	static JsonValuePtr getNum(BufferJsonReader & reader,char head);
	//读取json的boolean值  如 true false 如果不符合规范会抛异常
	//Reading json's Boolean value such as true false throws an exception if it does not conform to the specification
	static JsonValuePtr getBoolean(BufferJsonReader & reader,char c);
	//读取json的 null 如果不符合规范会抛异常
	//Reading json's null throws an exception if it does not conform to the specification
	//static JsonValuePtr getNull(BufferJsonReader & reader,char c);
	static JsonValuePtr getNull(BufferJsonReader & reader,char c);
	//获取16进制形式的值 如\u003f 如果不符合规范会抛异常
	//Judging whether a character meets json's definition of a blank character Gets a value in hexadecimal form such as \u003f Throws an exception if it does not conform to the specification
	static uint32_t getHex(BufferJsonReader & reader);
	//判断一个字符是否符合json定义的空白字符
	//Determines whether a character matches a json-defined blank character
	static bool isspace(char c);
};


class UTIL_DLL_API TC_JsonWriteOstream
{
public:
    static void writeValue(const JsonValuePtr & p, ostream& ostr, bool withSpace = false);
private:
	//string 类型到json字符串
	//stirng type to json string
	static void writeString(const JsonValueStringPtr & p, ostream& ostr);
	static void writeString(const string & s, ostream& ostr);

	//num 类型到json字符串
	//num type to json string
	static void writeNum(const JsonValueNumPtr & p, ostream& ostr);

	//obj 类型到json字符串
	//obj type to json string
	static void writeObj(const JsonValueObjPtr & p, ostream& ostr, bool withSpace = false);

	//array 类型到json字符串
	//array type to json string
	static void writeArray(const JsonValueArrayPtr & p, ostream& ostr, bool withSpace = false);

	//boolean 类型到json字符串
	//boolean type to json string
	static void writeBoolean(const JsonValueBooleanPtr & p, ostream& ostr);
};
}


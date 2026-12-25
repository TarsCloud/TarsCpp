#pragma once

#include <string>
#include <map>
#include <vector>
#include <iostream>
#include <assert.h>

#include <stdio.h>
#include "util/tc_platform.h"

#include "util/tc_autoptr.h"
using namespace std;

namespace tars
{
/////////////////////////////////////////////////
// 说明: Xml编解码的公共库
// Author : linfengchen@tencent.com
/////////////////////////////////////////////////

/**
* 编解码抛出的异常
*/
struct TC_Xml_Exception : public TC_Exception
{
    TC_Xml_Exception(const string &buffer) : TC_Exception(buffer){};
    TC_Xml_Exception(const string &buffer, int err) : TC_Exception(buffer, err){};
    ~TC_Xml_Exception() throw(){};
};

enum eXmlType
{
    eXmlTypeString = 1,
    eXmlTypeArray,
    eXmlTypeObj,
};

/*
 * Xml类型的基类。没有任何意义
 */
class UTIL_DLL_API XmlValue : public tars::TC_HandleBase
{
public:
    virtual eXmlType getType()=0;
    virtual ~XmlValue(){}
protected:
    XmlValue*   parent;
};
typedef tars::TC_AutoPtr<XmlValue> XmlValuePtr;


/*
 * Xml类型 string类型
 */
class UTIL_DLL_API XmlValueString : public XmlValue
{
public:
    XmlValueString(const string & s, bool _cdata = false):value(s), cdata(_cdata)
    {
    }
    XmlValueString(bool _cdata = false):cdata(_cdata)
    {
    }

    eXmlType getType()
    {
        return eXmlTypeString;
    }
    virtual ~XmlValueString(){}
    string value;
    bool   cdata;
};
typedef tars::TC_AutoPtr<XmlValueString> XmlValueStringPtr;


/*
 * Xml类型 object类型 例如
 */
class UTIL_DLL_API XmlValueObj: public XmlValue
{
public:
    eXmlType getType()
    {
        return eXmlTypeObj;
    }
    virtual ~XmlValueObj(){}
public:
    map<string,	XmlValuePtr> value;
};
typedef tars::TC_AutoPtr<XmlValueObj> XmlValueObjPtr;

/*
 * Xml类型 array类型 例如
 */
class UTIL_DLL_API XmlValueArray: public XmlValue
{
public:
    eXmlType getType()
    {
        return eXmlTypeArray;
    }
    void push_back(XmlValuePtr & p)
    {
        value.push_back(p);
    }
    virtual ~XmlValueArray(){}
public:
    vector<XmlValuePtr> value;
};
typedef tars::TC_AutoPtr<XmlValueArray> XmlValueArrayPtr;

/**
 * @brief XML 节点的只读访问门面。
 *
 * XmlNode 不改变现有 XmlValue/TC_AutoPtr 数据模型，只提供更安全、易用的
 * 查询接口。XML 没有 JSON 那样的 null 类型，解析失败的路径用不存在节点
 * 表示；operator[] 返回不存在节点，at()/atPath() 则在访问失败时抛出异常。
 */
class UTIL_DLL_API XmlNode
{
public:
    XmlNode();

    /// @return 节点是否存在。
    bool exists() const;
    /// @return 节点是否为文本节点。
    bool isText() const;
    /// @return 节点是否为 XML 元素对象。
    bool isElement() const;
    /// @return 节点是否为重复元素组成的数组。
    bool isArray() const;
    /// @return 文本节点是否来自 CDATA。
    bool isCData() const;
    /// @return 元素的子元素数量或数组元素数量，其他节点返回 0。
    size_t size() const;

    /// 安全访问：名称不存在或当前节点不是元素时返回不存在节点。
    XmlNode operator[](const string &name) const;
    /// 安全访问：下标越界或当前节点不是数组时返回不存在节点。
    XmlNode operator[](size_t index) const;

    /// 严格访问：失败时抛出 TC_Xml_Exception。
    XmlNode at(const string &name) const;
    /// 严格访问：失败时抛出 TC_Xml_Exception。
    XmlNode at(size_t index) const;

    /// 按名称数组访问路径，例如 {"root", "server", "host"}。
    XmlNode atPath(const vector<string> &path) const;
    /// 安全版本的 atPath，路径不存在时返回不存在节点。
    XmlNode getPath(const vector<string> &path) const;
    /// 按 '/' 分隔的路径访问，例如 "/root/server/host"。
    XmlNode atPath(const string &path) const;
    /// 安全版本的字符串路径访问。
    XmlNode getPath(const string &path) const;

    /// 读取文本值；不存在节点返回 defaultValue，非文本节点抛出异常。
    string asString(const string &defaultValue = string()) const;

    /// 将当前节点序列化为 XML。子节点会以自身名称作为根元素。
    string toXml(bool declaration = true) const;

private:
    friend class TC_Xml;

    XmlNode(const XmlValuePtr &value, const string &path, const string &name);
    XmlNode atPath(const vector<string> &path, bool strict) const;
    XmlNode missing(const string &path, const string &name) const;

    XmlValuePtr _value;
    string _path;
    string _name;
};

/*
 * 分析Xml字符串用到的 读字符的类
 */
class UTIL_DLL_API BufferXmlReader
{
public:
    const char *        _buf;		///< 缓冲区
    size_t              _len;    	///< 缓冲区长度
    size_t              _pos;		///< 当前位置

public:

    BufferXmlReader () :_buf(NULL),_len(0), _pos(0) {}

    void reset() { _pos = 0;}

    void setBuffer(const char * buf, size_t len)
    {
        _buf = buf;
        _len = len;
        _pos = 0;
    }

    void setBuffer(const std::vector<char> &buf)
    {
        _buf = &buf[0];
        _len = buf.size();
        _pos = 0;
    }

    bool hasEnd()
    {
        return (_pos >= _len || *(_buf + _pos) == 0);
    }

    bool expect(char ch)
    {
        if (get() == ch)
        {
            _pos++;
            return true;
        }
        return false;
    }

    void skip(size_t i = 1)
    {
        _pos += i;
    }

    char read()
    {
        check(++_pos);
        return *(_buf+_pos-1);
    }

    char get(size_t pos = 0)
    {
        check(pos + _pos);
        return *(_buf+_pos + pos);
    }

    size_t pos()
    {
        return _pos;
    }

    void check(size_t pos)
    {
        if (pos > _len)
        {
            char s[64];
            snprintf(s, sizeof(s), "buffer[%u] overflow when peekBuf, over %u.", (uint32_t)pos, (uint32_t)_len);
            throw TC_Xml_Exception(s);
        }
    }
};

/*
 * 分析Xml的类。都是static
 */
class UTIL_DLL_API TC_Xml
{
public:
    // XML 字符串、字节缓冲区和文件的便捷解析接口。
    static XmlNode parse(const string& str);
    static XmlNode parse(const vector<char>& buf);
    static XmlNode parseFile(const string& fileName);

    //Xml类型到字符串的转换
    static string writeValue(const XmlValuePtr& p, bool bHead = true);
	static void writeValue(const XmlValuePtr& p, vector<char>& buf, bool bHead = true);
    //Xml字符串到Xml结构的转换
    static XmlValuePtr getValue(const string& str);
	static XmlValuePtr getValue(const vector<char>& buf);
private:
    static XmlValuePtr getNode(BufferXmlReader& reader, const string& nodename = "");
    static XmlValueStringPtr getValue(BufferXmlReader& reader);
    static XmlValueStringPtr getCdata(BufferXmlReader& reader);

    static void insertArray(const string& name, XmlValuePtr& v, XmlValueObjPtr& p);
    static bool isEndNode(BufferXmlReader& reader, const string& nodename);
    static void ignoreDeclaration(BufferXmlReader& reader);
    static bool ignoreComment(BufferXmlReader& reader);


    static void writeArray(std::ostream& os, const string& name, const XmlValuePtr& p);
    static void writeString(std::ostream& os, const XmlValuePtr& p);
    static void writeEChar(std::ostream& os, const string& data);
    static void writeObj(std::ostream& os, const XmlValuePtr& p);

    //判断一个字符是否符合Xml定义的空白字符
    static bool isspace(char c);
};

}



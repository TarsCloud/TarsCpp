/**
 * Tencent is pleased to support the open source community by making Tars available.
 *
 * Copyright (C) 2016THL A29 Limited, a Tencent company. All rights reserved.
 *
 * Licensed under the BSD 3-Clause License.
 */
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "util/tc_ex.h"
#include "util/tc_platform.h"

namespace tars
{

/**
 * @brief YAML 解析异常。
 *
 * The exception message contains the source line and column when the input
 * can be associated with a concrete parser location.
 */
struct UTIL_DLL_API TC_Yaml_Exception : public TC_Exception
{
    explicit TC_Yaml_Exception(const std::string &buffer) : TC_Exception(buffer) {}
    ~TC_Yaml_Exception() throw() {}
};

/**
 * @brief YAML 节点类型。
 */
enum eYamlType
{
    eYamlTypeNull = 0,  ///< null、~ 或空值。
    eYamlTypeString,    ///< 字符串。
    eYamlTypeBoolean,   ///< true 或 false。
    eYamlTypeInteger,   ///< 64 位有符号整数。
    eYamlTypeFloat,     ///< double 浮点数。
    eYamlTypeMap,       ///< 字符串到节点的映射。
    eYamlTypeSequence   ///< 节点序列。
};

/**
 * @brief YAML 底层节点基类。
 *
 * Applications that only need to read configuration should prefer YamlNode.
 * The YamlValue hierarchy is retained for callers that need direct access to
 * the parsed tree.
 */
class UTIL_DLL_API YamlValue
{
public:
    /// 返回当前节点的具体类型。
    virtual eYamlType getType() const = 0;
    virtual ~YamlValue() {}
};

typedef std::shared_ptr<YamlValue> YamlValuePtr;

class UTIL_DLL_API YamlValueNull : public YamlValue
{
public:
    /// 返回 eYamlTypeNull。
    eYamlType getType() const { return eYamlTypeNull; }
};

typedef std::shared_ptr<YamlValueNull> YamlValueNullPtr;

class UTIL_DLL_API YamlValueString : public YamlValue
{
public:
    YamlValueString() {}
    explicit YamlValueString(const std::string &v) : value(v) {}

    /// 返回 eYamlTypeString。
    eYamlType getType() const { return eYamlTypeString; }

    /// 字符串内容。
    std::string value;
};

typedef std::shared_ptr<YamlValueString> YamlValueStringPtr;

class UTIL_DLL_API YamlValueBoolean : public YamlValue
{
public:
    YamlValueBoolean() : value(false) {}
    explicit YamlValueBoolean(bool v) : value(v) {}

    /// 返回 eYamlTypeBoolean。
    eYamlType getType() const { return eYamlTypeBoolean; }

    /// 布尔值。
    bool value;
};

typedef std::shared_ptr<YamlValueBoolean> YamlValueBooleanPtr;

class UTIL_DLL_API YamlValueInteger : public YamlValue
{
public:
    YamlValueInteger() : value(0) {}
    explicit YamlValueInteger(std::int64_t v) : value(v) {}

    /// 返回 eYamlTypeInteger。
    eYamlType getType() const { return eYamlTypeInteger; }

    /// 64 位有符号整数值。
    std::int64_t value;
};

typedef std::shared_ptr<YamlValueInteger> YamlValueIntegerPtr;

class UTIL_DLL_API YamlValueFloat : public YamlValue
{
public:
    YamlValueFloat() : value(0) {}
    explicit YamlValueFloat(double v) : value(v) {}

    /// 返回 eYamlTypeFloat。
    eYamlType getType() const { return eYamlTypeFloat; }

    /// 浮点数值。
    double value;
};

typedef std::shared_ptr<YamlValueFloat> YamlValueFloatPtr;

class UTIL_DLL_API YamlValueMap : public YamlValue
{
public:
    /// 返回 eYamlTypeMap。
    eYamlType getType() const { return eYamlTypeMap; }

    /// 按 key 查找节点；不存在时返回空的 YamlValuePtr。
    YamlValuePtr get(const std::string &key) const;

    /// 判断 key 是否存在。
    bool has(const std::string &key) const;

    /// Map 内容。YAML Map 的 key 统一按字符串处理。
    std::map<std::string, YamlValuePtr> value;
};

typedef std::shared_ptr<YamlValueMap> YamlValueMapPtr;

class UTIL_DLL_API YamlValueSequence : public YamlValue
{
public:
    /// 返回 eYamlTypeSequence。
    eYamlType getType() const { return eYamlTypeSequence; }

    /// Sequence 内容，顺序与 YAML 文件中的顺序一致。
    std::vector<YamlValuePtr> value;
};

typedef std::shared_ptr<YamlValueSequence> YamlValueSequencePtr;

/**
 * @brief 只读 YAML 节点访问门面。
 *
 * operator[] 用于安全访问：key 或 index 不存在、或者当前节点不是容器
 * 时，返回一个空节点，不抛异常。at() 和 atPath() 用于严格访问，遇到
 * 缺失节点或类型不匹配时抛出 TC_Yaml_Exception。
 *
 * asXXX() 对 null 或缺失节点返回调用者提供的默认值；节点存在但类型
 * 不匹配时抛出 TC_Yaml_Exception。YamlNode 不提供修改接口。
 */
class UTIL_DLL_API YamlNode
{
public:
    /// 创建一个不存在的空节点。
    YamlNode();

    /// 判断节点是否真实存在；null 节点存在但 isNull() 为 true。
    bool exists() const;

    /// 判断节点是否为空节点或 YAML null。
    bool isNull() const;

    /// 判断节点是否为 Map。
    bool isMap() const;

    /// 判断节点是否为 Sequence。
    bool isSequence() const;

    /// 返回 Map 或 Sequence 的元素数量；标量和空节点返回 0。
    size_t size() const;

    /// 安全读取 Map 子节点，不存在时返回空节点。
    YamlNode operator[](const std::string &key) const;

    /// 安全读取 Sequence 子节点，越界时返回空节点。
    YamlNode operator[](size_t index) const;

    /// 严格读取 Map 子节点。
    YamlNode at(const std::string &key) const;

    /// 严格读取 Sequence 子节点。
    YamlNode at(size_t index) const;

    /// 按点分隔路径严格读取，例如 "server.port"。
    YamlNode atPath(const std::string &path) const;

    /// 按点分隔路径安全读取，缺失时返回空节点。
    YamlNode getPath(const std::string &path) const;

    /// 读取字符串；缺失或 null 时返回 defaultValue。
    std::string asString(const std::string &defaultValue = std::string()) const;

    /// 读取 64 位整数；缺失或 null 时返回 defaultValue。
    std::int64_t asInt64(std::int64_t defaultValue = 0) const;

    /// 读取浮点数；整数节点也允许转换为 double。
    double asDouble(double defaultValue = 0.0) const;

    /// 读取布尔值；缺失或 null 时返回 defaultValue。
    bool asBool(bool defaultValue = false) const;

private:
    friend class TC_Yaml;

    YamlNode(const YamlValuePtr &value, const std::string &path);
    YamlNode child(const YamlValuePtr &value, const std::string &path) const;
    YamlNode missing(const std::string &path) const;
    YamlNode atPath(const std::string &path, bool strict) const;
    void throwType(const char *expected) const;

private:
    YamlValuePtr _value;
    std::string _path;
};

/**
 * @brief 面向配置文件的轻量 YAML 解析器。
 *
 * 支持基于缩进的 Map 和 Sequence、普通/单引号/双引号字符串、注释、
 * null/bool/integer/float 标量，以及 literal/folded 块字符串。
 *
 * Flow Collection、Tag、Anchor、Alias、复杂 key 和多文档输入会被明确
 * 拒绝。parse() 返回推荐使用的 YamlNode；getValue() 保留底层节点接口。
 */
class UTIL_DLL_API TC_Yaml
{
public:
    /// 解析字符串并返回只读访问门面。
    static YamlNode parse(const std::string &text);

    /// 解析字符缓冲区并返回只读访问门面。
    static YamlNode parse(const std::vector<char> &buffer);

    /// 以二进制方式读取文件后解析；文件无法打开时抛出异常。
    static YamlNode parseFile(const std::string &fileName);

    /// 解析字符串并返回底层节点树。
    static YamlValuePtr getValue(const std::string &text);

    /// 解析字符缓冲区并返回底层节点树。
    static YamlValuePtr getValue(const std::vector<char> &buffer);
};

}

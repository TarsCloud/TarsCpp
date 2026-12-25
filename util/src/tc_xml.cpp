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
#include "util/tc_xml.h"
#include "util/tc_common.h"

#include <math.h>
#include <sstream>
#include <iostream>
#include <iomanip>
#include <fstream>
#include <iterator>

namespace tars
{

namespace
{

string xmlNodePath(const string &path, const string &name)
{
    if (path.empty())
        return name;
    if (name.empty())
        return path;
    return path + "/" + name;
}

bool splitXmlPath(const string &path, vector<string> &parts)
{
    parts.clear();
    if (path.empty())
        return true;

    size_t begin = path[0] == '/' ? 1 : 0;
    while (begin < path.size())
    {
        size_t end = path.find('/', begin);
        if (end == string::npos)
            end = path.size();
        if (end == begin)
            return false;
        parts.push_back(path.substr(begin, end - begin));
        begin = end + 1;
    }
    return path[path.size() - 1] != '/';
}

}

#define FILTER_SPACE  while(isspace((int)reader.get())) {reader.skip();}
#define FILTER_NODENAME  while(lookup_node_name[(int)reader.get()]) {reader.skip();}
#define XML_PARSE_ERROR(what) { throw TC_Xml_Exception(what); }

// Node name (anything but space \n \r \t / > ? \0)
const unsigned char lookup_node_name[256] =
{
  // 0   1   2   3   4   5   6   7   8   9   A   B   C   D   E   F
     0,  1,  1,  1,  1,  1,  1,  1,  1,  0,  0,  1,  1,  0,  1,  1,  // 0
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 1
     0,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  0,  // 2
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  0,  0,  // 3
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 4
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 5
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 6
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 7
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 8
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 9
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // A
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // B
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // C
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // D
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // E
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1   // F
};

//// Text (i.e. PCDATA) (anything but < \0)
//const unsigned char lookup_text[256] =
//{
//  // 0   1   2   3   4   5   6   7   8   9   A   B   C   D   E   F
//     0,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 0
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 1
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 2
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  0,  1,  1,  1,  // 3
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 4
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 5
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 6
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 7
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 8
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 9
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // A
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // B
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // C
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // D
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // E
//     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1   // F
//};

// Text (i.e. PCDATA) that does not require processing when ws normalization is disabled
// (anything but < and \0; '&' is handled as an entity below)
const unsigned char lookup_text_pure_no_ws[256] =
{
  // 0   1   2   3   4   5   6   7   8   9   A   B   C   D   E   F
     0,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 0
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 1
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 2
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  0,  1,  1,  1,  // 3
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 4
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 5
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 6
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 7
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 8
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // 9
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // A
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // B
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // C
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // D
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  // E
     1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1   // F
};


// Digits (dec and hex, 255 denotes end of numeric character reference)
const unsigned char lookup_digits[256] =
{
  // 0   1   2   3   4   5   6   7   8   9   A   B   C   D   E   F
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // 0
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // 1
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // 2
     0,  1,  2,  3,  4,  5,  6,  7,  8,  9,255,255,255,255,255,255,  // 3
   255, 10, 11, 12, 13, 14, 15,255,255,255,255,255,255,255,255,255,  // 4
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // 5
   255, 10, 11, 12, 13, 14, 15,255,255,255,255,255,255,255,255,255,  // 6
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // 7
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // 8
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // 9
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // A
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // B
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // C
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // D
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,  // E
   255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255   // F
};

XmlValuePtr TC_Xml::getValue(const string& str)
{
    BufferXmlReader reader;
    XmlValueObjPtr p = new XmlValueObj();

    // Parse BOM, if any
    reader.setBuffer(str.c_str(), str.length());
    if ((unsigned char)reader.get(0) == 0xEF &&
        (unsigned char)reader.get(1) == 0xBB &&
        (unsigned char)reader.get(2) == 0xBF)
    {
        reader._pos += 3;      // Skup utf-8 bom
    }

    FILTER_SPACE;
    // Parse and append new child
    if (reader.get() == '<' && reader.get(1) == '?')
    {
        reader.skip(2);
        ignoreDeclaration(reader);
    }

    FILTER_SPACE;
    return getNode(reader);
}

XmlValuePtr TC_Xml::getValue(const vector<char>& buf)
{
    BufferXmlReader reader;
    XmlValueObjPtr p = new XmlValueObj();

    // Parse BOM, if any
    reader.setBuffer(buf);
    if ((unsigned char)reader.get(0) == 0xEF &&
        (unsigned char)reader.get(1) == 0xBB &&
        (unsigned char)reader.get(2) == 0xBF)
    {
        reader._pos += 3;      // Skup utf-8 bom
    }

    FILTER_SPACE;
    // Parse and append new child
    if (reader.get() == '<' && reader.get(1) == '?')
    {
        reader.skip(2);
        ignoreDeclaration(reader);
    }

    FILTER_SPACE;
    return getNode(reader);
}

XmlNode::XmlNode()
{
}

XmlNode::XmlNode(const XmlValuePtr &value, const string &path, const string &name)
: _value(value), _path(path), _name(name)
{
}

bool XmlNode::exists() const
{
    return static_cast<bool>(_value);
}

bool XmlNode::isText() const
{
    return exists() && _value->getType() == eXmlTypeString;
}

bool XmlNode::isElement() const
{
    return exists() && _value->getType() == eXmlTypeObj;
}

bool XmlNode::isArray() const
{
    return exists() && _value->getType() == eXmlTypeArray;
}

bool XmlNode::isCData() const
{
    return isText() && XmlValueStringPtr::dynamicCast(_value)->cdata;
}

size_t XmlNode::size() const
{
    if (!exists())
        return 0;
    if (isArray())
        return XmlValueArrayPtr::dynamicCast(_value)->value.size();
    if (isElement())
        return XmlValueObjPtr::dynamicCast(_value)->value.size();
    return 0;
}

XmlNode XmlNode::operator[](const string &name) const
{
    if (!isElement())
        return missing(xmlNodePath(_path, name), name);

    XmlValueObjPtr object = XmlValueObjPtr::dynamicCast(_value);
    map<string, XmlValuePtr>::const_iterator it = object->value.find(name);
    if (it == object->value.end())
        return missing(xmlNodePath(_path, name), name);
    return XmlNode(it->second, xmlNodePath(_path, name), name);
}

XmlNode XmlNode::operator[](size_t index) const
{
    if (!isArray())
        return missing(_path + "[" + TC_Common::tostr(index) + "]", _name);

    XmlValueArrayPtr array = XmlValueArrayPtr::dynamicCast(_value);
    if (index >= array->value.size())
        return missing(_path + "[" + TC_Common::tostr(index) + "]", _name);
    return XmlNode(array->value[index], _path + "[" + TC_Common::tostr(index) + "]", _name);
}

XmlNode XmlNode::at(const string &name) const
{
    XmlNode result = (*this)[name];
    if (!result.exists())
    {
        throw TC_Xml_Exception("XML node not found: " + xmlNodePath(_path, name));
    }
    return result;
}

XmlNode XmlNode::at(size_t index) const
{
    XmlNode result = (*this)[index];
    if (!result.exists())
    {
        throw TC_Xml_Exception("XML array index out of range: " + _path + "[" + TC_Common::tostr(index) + "]");
    }
    return result;
}

XmlNode XmlNode::atPath(const vector<string> &path) const
{
    return atPath(path, true);
}

XmlNode XmlNode::getPath(const vector<string> &path) const
{
    return atPath(path, false);
}

XmlNode XmlNode::atPath(const string &path) const
{
    vector<string> parts;
    if (!splitXmlPath(path, parts))
        throw TC_Xml_Exception("Invalid XML path: " + path);
    return atPath(parts, true);
}

XmlNode XmlNode::getPath(const string &path) const
{
    vector<string> parts;
    if (!splitXmlPath(path, parts))
        return XmlNode();
    return atPath(parts, false);
}

XmlNode XmlNode::atPath(const vector<string> &path, bool strict) const
{
    XmlNode result = *this;
    for (vector<string>::const_iterator it = path.begin(); it != path.end(); ++it)
    {
        result = strict ? result.at(*it) : result[*it];
        if (!strict && !result.exists())
            return result;
    }
    return result;
}

XmlNode XmlNode::missing(const string &path, const string &name) const
{
    return XmlNode(XmlValuePtr(), path, name);
}

string XmlNode::asString(const string &defaultValue) const
{
    if (!exists())
        return defaultValue;
    if (!isText())
        throw TC_Xml_Exception("XML node is not text: " + _path);
    return XmlValueStringPtr::dynamicCast(_value)->value;
}

string XmlNode::toXml(bool declaration) const
{
    if (!exists())
        return string();
    if (_name.empty())
        return TC_Xml::writeValue(_value, declaration);

    XmlValueObjPtr object = new XmlValueObj();
    object->value[_name] = _value;
    return TC_Xml::writeValue(object, declaration);
}

XmlNode TC_Xml::parse(const string &str)
{
    return XmlNode(getValue(str), string(), string());
}

XmlNode TC_Xml::parse(const vector<char> &buf)
{
    return XmlNode(getValue(buf), string(), string());
}

XmlNode TC_Xml::parseFile(const string &fileName)
{
    ifstream file(fileName.c_str(), ios::in | ios::binary);
    if (!file)
        throw TC_Xml_Exception("Failed to open XML file: " + fileName);

    vector<char> buffer((istreambuf_iterator<char>(file)), istreambuf_iterator<char>());
    return parse(buffer);
}

XmlValuePtr TC_Xml::getNode(BufferXmlReader& reader, const string& nodename)
{
    XmlValueObjPtr p = new XmlValueObj();
    while(1)
    {
        // 开始符号
        if (!reader.expect('<'))
        {
            return getValue(reader);
        }

        // 判断是否是注释
        if (ignoreComment(reader))
        {
            continue;
        }

        // CDATA
        if (reader.get(0) == '!' && reader.get(1) == '[' && reader.get(2) == 'C' && reader.get(3) == 'D' &&
            reader.get(4) == 'A' && reader.get(5) == 'T' && reader.get(6) == 'A' && reader.get(7) == '[')
        {
            reader.skip(8);
            return getCdata(reader);
        }

        // 判断是否是node结束符
        if (isEndNode(reader, nodename))
        {
            break;
        }

        // 取node名称
        FILTER_SPACE;
        size_t pos = reader.pos();
        FILTER_NODENAME;
        string name = string(reader._buf + pos, reader.pos() - pos);
        while(reader.read() != '>');
        if (reader.get(-2) == '/')
        {
            XmlValuePtr s = new XmlValueString();
            insertArray(name, s, p);
            FILTER_SPACE;
            continue;
        }

        // 取Node内容
        FILTER_SPACE;
        XmlValuePtr q = getNode(reader, name);
        insertArray(name, q, p);

        // 遇到尾部就退出
        FILTER_SPACE;
        if (reader.hasEnd())
        {
            break;
        }
    }

	if (p->value.size() == 0)  // node内容为空直接返回空字符对象
	{
		XmlValuePtr ss = new XmlValueString();
		return ss;
	}
    return p;
}

bool TC_Xml::isEndNode(BufferXmlReader& reader, const string& nodename)
{
	if (reader.get() == '/' && reader.get(1) != '>' && !nodename.empty())
    {
        size_t lastpos = reader.pos();
        size_t start   = 0;
        while (isspace(reader.get(start++)));
        size_t end  = start;
        while(lookup_node_name[(int)reader.get(++end)]);
        string backname = string(reader._buf + lastpos + start, end - start);
        if (backname == nodename)
        {
            while(reader.read() != '>');
            return true;
        }
    }
    return false;
}

XmlValueStringPtr TC_Xml::getCdata(BufferXmlReader& reader)
{
    size_t pos = reader.pos();
    XmlValueStringPtr p = new XmlValueString(true);
    while (reader.get() != ']' || reader.get(1) != ']' || reader.get(2) != '>')
    {
        reader.skip(1);
    }
    p->value = string(reader._buf + pos, reader.pos() - pos);
    reader.skip(3);
    while(reader.read() != '>');
    return p;
}

XmlValueStringPtr TC_Xml::getValue(BufferXmlReader& reader)
{
    XmlValueStringPtr p = new XmlValueString();
    FILTER_SPACE
    while (lookup_text_pure_no_ws[(int)reader.get()])
    {
        if (reader.get() != '&')
        {
            p->value.append(1, reader.read());
        }

        if (reader.get(1) == 'g' && reader.get(2) == 't' && reader.get(3) == ';')
        {
            p->value.append(1, '>');
            reader.skip(4);
            continue;
        }

        if (reader.get(1) == 'l' && reader.get(2) == 't' && reader.get(3) == ';')
        {
            p->value.append(1, '<');
            reader.skip(4);
            continue;
        }

        if (reader.get(1) == 'a' && reader.get(2) == 'm' && reader.get(3) == 'p' && reader.get(4) == ';')
        {
            p->value.append(1, '&');
            reader.skip(5);
            continue;
        }

        if (reader.get(1) == 'a' && reader.get(2) == 'p' && reader.get(3) == 'o' && reader.get(4) == 's' && reader.get(5) == ';')
        {
            p->value.append(1, '\'');
            reader.skip(6);
            continue;
        }

        if (reader.get(1) == 'q' && reader.get(2) == 'u' && reader.get(3) == 'o' && reader.get(4) == 's' && reader.get(5) == ';')
        {
            p->value.append(1, '"');
            reader.skip(6);
            continue;
        }

        // 中文转码
        if (reader.get(1) == '#')
        {
            unsigned long code = 0;
            if (reader.get(2) == 'x')
            {
                reader.skip(3);
                unsigned char digit = reader.get();
                while (lookup_digits[digit] != 0xFF)
                {
                    code = code * 16 + digit;
                    digit = (unsigned char)reader.read();
                }
            }
            else
            {
                reader.skip(2);
                unsigned char digit = reader.get();
                while (lookup_digits[digit] != 0xFF)
                {
                    code = code * 10 + digit;
                    digit = (unsigned char)reader.read();
                }
            }

            if (reader.read() != ';')
            {
                XML_PARSE_ERROR("expected ;");
            }

            // Insert UTF8 sequence
            char text[8] = {0};
            if (code < 0x80)    // 1 byte sequence
            {
                text[0] = static_cast<char>(code);
            }
            else if (code < 0x800)  // 2 byte sequence
            {
                text[1] = static_cast<char>((code | 0x80) & 0xBF); code >>= 6;
                text[0] = static_cast<char>(code | 0xc0);
            }
            else if (code < 0x10000)    // 3 byte sequence
            {
                text[2] = static_cast<char>((code | 0x80) & 0xBF); code >>= 6;
                text[1] = static_cast<char>((code | 0x80) & 0xBF); code >>= 6;
                text[0] = static_cast<char>(code | 0xE0);
            }
            else if (code < 0x110000)   // 4 byte sequence
            {
                text[3] = static_cast<unsigned char>((code | 0x80) & 0xBF); code >>= 6;
                text[2] = static_cast<unsigned char>((code | 0x80) & 0xBF); code >>= 6;
                text[1] = static_cast<unsigned char>((code | 0x80) & 0xBF); code >>= 6;
                text[0] = static_cast<unsigned char>(code | 0xF0);
            }
            else    // Invalid, only codes up to 0x10FFFF are allowed in Unicode
            {
                XML_PARSE_ERROR("invalid numeric character entity");
            }
            p->value.append(text);
        }

        if (reader.get() == '&')
        {
            XML_PARSE_ERROR("invalid XML entity");
        }
    }
    while(reader.read() != '>');
    return p;
}

void TC_Xml::insertArray(const string& name, XmlValuePtr& v, XmlValueObjPtr& p)
{
    if (p->value.find(name) == p->value.end())
    {
        p->value[name] = v;
    }
    else if (p->value[name]->getType() == v->getType())
    {
        XmlValueArrayPtr array = new XmlValueArray();
        array->push_back(p->value[name]);
        array->push_back(v);
        p->value[name] = array;
    }
    else if (p->value[name]->getType() == eXmlTypeArray)
    {
        XmlValueArrayPtr array = XmlValueArrayPtr::dynamicCast(p->value[name]);
        if (array->value.size() > 0 && array->value[0]->getType() == v->getType())
        {
            array->push_back(v);
            p->value[name] = array;
        }
    }
}

bool TC_Xml::ignoreComment(BufferXmlReader& reader)
{
    if (reader.get() == '!' && reader.get(1) == '-' &&  reader.get(2) == '-')
    {
        reader.skip(3);
        while (1)
        {
            if (reader.read() == '-' && reader.read() == '-' && reader.read() == '>')
            {
                return true;
            }
        }
    }
    return false;
}

void TC_Xml::ignoreDeclaration(BufferXmlReader& reader)
{
    if ((reader.get(0) == 'x' || reader.get(0) == 'X') &&
        (reader.get(1) == 'm' || reader.get(1) == 'M') &&
        (reader.get(2) == 'l' || reader.get(2) == 'L') &&
        isspace(reader.get(3)))
    {
        // '<?xml ' - xml declaration,  ignore it
        reader.skip(4);
        while (1)
        {
            if (reader.read() == '?' && reader.read() == '>')
            {
                return;
            }
        }
    }
    XML_PARSE_ERROR("unexpected xml head")
}

string TC_Xml::writeValue(const XmlValuePtr & p, bool bHead)
{
    ostringstream os;
    os << (bHead ? "<?xml version='1.0' encoding='utf-8'?>" : "");
    if(!p || p->getType() != eXmlTypeObj)
    {
        return os.str();
    }

    writeObj(os, XmlValueObjPtr::dynamicCast(p));
    return os.str();
}

void TC_Xml::writeValue(const XmlValuePtr& p, vector<char>& buf, bool bHead)
{
    if(!p || p->getType() != eXmlTypeObj)
    {
        return;
    }

    ostringstream os;
    os << (bHead ? "<?xml version='1.0' encoding='utf-8'?>" : "");
    writeObj(os, XmlValueObjPtr::dynamicCast(p));
	string s = os.str();
	buf.assign(s.begin(), s.end());
}

void TC_Xml::writeObj(std::ostream& os, const XmlValuePtr& p)
{
    if (p->getType() != eXmlTypeObj)
    {
        XML_PARSE_ERROR("not support but xmlobj")
    }

	os << "\n";
	XmlValueObjPtr q = XmlValueObjPtr::dynamicCast(p);
    for (map<string, XmlValuePtr>::const_iterator it = q->value.begin(); it != q->value.end(); it++)
    {
        switch (it->second->getType())
        {
            case eXmlTypeString:
                os << "<" << it->first << ">";
                writeString(os, it->second);
                os << "</" << it->first << ">\n";
                break;
            case eXmlTypeArray:
                writeArray(os, it->first, it->second);
                break;
            case eXmlTypeObj:
            default:
                os << "<" << it->first << ">";
                writeObj(os, it->second);
                os << "</" << it->first << ">\n";
        }
    }
}

void TC_Xml::writeString(std::ostream& os, const XmlValuePtr& p)
{
    XmlValueStringPtr q = XmlValueStringPtr::dynamicCast(p);
    if (q->cdata)
    {
        os << "<![CDATA[" << q->value << "]]>";
        return;
    }
    writeEChar(os, q->value);
}

void TC_Xml::writeArray(std::ostream& os, const string& name, const XmlValuePtr& p)
{
    XmlValueArrayPtr q = XmlValueArrayPtr::dynamicCast(p);
    for (size_t i = 0; i < q->value.size(); i++)
    {
        os << "<" << name << ">";
        if (q->value[i]->getType() == eXmlTypeString)
        {
            writeString(os, q->value[i]);
        }
        else
        {
            writeObj(os, q->value[i]);
        }
        os << "</" <<  name << ">\r\n";
    }
}

void TC_Xml::writeEChar(std::ostream& os, const string& data)
{
    string s(data);
    s = TC_Common::replace(s, "&", "&amp;");
    s = TC_Common::replace(s, "<", "&lt;");
    s = TC_Common::replace(s, ">", "&gt;");
    s = TC_Common::replace(s, "\'", "&apos;");
    s = TC_Common::replace(s, "\"", "&quot;");
    os << s;
}

//Xml里面定义的空白字符
bool TC_Xml::isspace(char c)
{
    if(c == ' ' || c == '\t' || c == '\r' || c == '\n')
        return true;
     return false;
}

}

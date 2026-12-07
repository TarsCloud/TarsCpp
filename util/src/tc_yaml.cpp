/**
 * Tencent is pleased to support the open source community by making Tars available.
 *
 * Copyright (C) 2016THL A29 Limited, a Tencent company. All rights reserved.
 *
 * Licensed under the BSD 3-Clause License.
 */
#include "util/tc_yaml.h"

#include <cerrno>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <utility>

namespace tars
{
namespace
{

// A line keeps offsets into the caller's buffer instead of copying its text.
// rawEnd is used by block scalars; codeEnd excludes comments and trailing space.
struct YamlLine
{
    size_t begin;
    size_t rawEnd;
    size_t codeEnd;
    size_t indent;
    size_t number;
};

inline bool isSpace(char c)
{
    return c == ' ' || c == '\t';
}
inline bool isDecimalDigit(char c)
{
    return c >= '0' && c <= '9';
}

inline bool isSequenceMarker(const char *data, const YamlLine &line)
{
    if (line.codeEnd <= line.begin + line.indent ||
        data[line.begin + line.indent] != '-')
    {
        return false;
    }

    const size_t pos = line.begin + line.indent + 1;
    return pos == line.codeEnd || isSpace(data[pos]);
}

inline size_t trimLeft(const char *data, size_t begin, size_t end)
{
    while (begin < end && isSpace(data[begin]))
    {
        ++begin;
    }
    return begin;
}

inline size_t trimRight(const char *data, size_t begin, size_t end)
{
    while (end > begin && isSpace(data[end - 1]))
    {
        --end;
    }
    return end;
}

inline bool equalIgnoreCase(const char *data, size_t begin, size_t end, const char *literal)
{
    size_t i = begin;
    size_t j = 0;
    while (i < end && literal[j] != 0)
    {
        char a = data[i];
        char b = literal[j];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
        if (a != b) return false;
        ++i;
        ++j;
    }
    return i == end && literal[j] == 0;
}

inline void appendUtf8(std::string &out, std::uint32_t codepoint)
{
    if (codepoint <= 0x7f)
    {
        out.push_back(static_cast<char>(codepoint));
    }
    else if (codepoint <= 0x7ff)
    {
        out.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    }
    else if (codepoint <= 0xffff)
    {
        if (codepoint >= 0xd800 && codepoint <= 0xdfff)
        {
            throw TC_Yaml_Exception("yaml string contains a UTF-16 surrogate");
        }
        out.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    }
    else if (codepoint <= 0x10ffff)
    {
        out.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
    }
    else
    {
        throw TC_Yaml_Exception("yaml string contains an invalid Unicode code point");
    }
}

inline int hexValue(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

const char *yamlTypeName(eYamlType type)
{
    switch (type)
    {
    case eYamlTypeNull: return "null";
    case eYamlTypeString: return "string";
    case eYamlTypeBoolean: return "boolean";
    case eYamlTypeInteger: return "integer";
    case eYamlTypeFloat: return "float";
    case eYamlTypeMap: return "map";
    case eYamlTypeSequence: return "sequence";
    }
    return "unknown";
}

std::string childPath(const std::string &path, const std::string &key)
{
    return path.empty() ? key : path + "." + key;
}

// The parser is intentionally line-oriented: YAML structure is determined by
// indentation, so retaining one compact record per physical line avoids
// repeatedly searching for line boundaries during recursive descent.
class YamlParser
{
public:
    YamlParser(const char *data, size_t length)
        : _data(data), _length(length), _index(0)
    {
        scanLines();
    }

    YamlValuePtr parse()
    {
        // Parse one root value and reject any non-blank content left behind.
        // This also makes multiple documents explicit rather than silently
        // returning only the first document.
        skipBlankLines();
        if (atEnd())
        {
            return std::make_shared<YamlValueNull>();
        }

        if (isDocumentStart(current()))
        {
            ++_index;
            skipBlankLines();
            if (atEnd())
            {
                return std::make_shared<YamlValueNull>();
            }
        }

        if (isDocumentEnd(current()))
        {
            fail(current(), 1, "document end marker before document content");
        }

        const size_t rootIndent = current().indent;
        YamlValuePtr root = parseNode(rootIndent);

        skipBlankLines();
        if (!atEnd())
        {
            if (isDocumentEnd(current()))
            {
                ++_index;
                skipBlankLines();
                if (!atEnd())
                {
                    fail(current(), 1, "multiple YAML documents are not supported");
                }
            }
            else
            {
                fail(current(), current().indent + 1, "unexpected content after root value");
            }
        }
        return root;
    }

private:
    void scanLines()
    {
        // This is the only pass that finds physical lines. Later stages use
        // offsets and never create temporary strings for ordinary scalars.
        size_t offset = 0;
        if (_length >= 3 && static_cast<unsigned char>(_data[0]) == 0xef &&
            static_cast<unsigned char>(_data[1]) == 0xbb &&
            static_cast<unsigned char>(_data[2]) == 0xbf)
        {
            offset = 3;
        }

        size_t lineNumber = 1;
        while (offset <= _length)
        {
            const size_t begin = offset;
            while (offset < _length && _data[offset] != '\n')
            {
                ++offset;
            }

            size_t rawEnd = offset;
            if (rawEnd > begin && _data[rawEnd - 1] == '\r')
            {
                --rawEnd;
            }

            size_t indent = 0;
            while (begin + indent < rawEnd && _data[begin + indent] == ' ')
            {
                ++indent;
            }
            if (begin + indent < rawEnd && _data[begin + indent] == '\t')
            {
                failAt(lineNumber, indent + 1, "tabs are not allowed for indentation");
            }

            const size_t contentBegin = begin + indent;
            size_t codeEnd = findComment(contentBegin, rawEnd);
            codeEnd = trimRight(_data, contentBegin, codeEnd);

            YamlLine line;
            line.begin = begin;
            line.rawEnd = rawEnd;
            line.codeEnd = codeEnd;
            line.indent = indent;
            line.number = lineNumber;
            _lines.push_back(line);

            if (offset == _length)
            {
                break;
            }
            ++offset;
            ++lineNumber;
        }
    }

    size_t findComment(size_t begin, size_t end) const
    {
        // '#' starts a comment only outside quotes and when separated from a
        // scalar. This preserves values such as "abc#def" and quoted '#'.
        char quote = 0;
        for (size_t i = begin; i < end; ++i)
        {
            const char c = _data[i];
            if (quote == '\'')
            {
                if (c == '\'' && i + 1 < end && _data[i + 1] == '\'')
                {
                    ++i;
                }
                else if (c == '\'')
                {
                    quote = 0;
                }
            }
            else if (quote == '"')
            {
                if (c == '\\')
                {
                    if (i + 1 < end) ++i;
                }
                else if (c == '"')
                {
                    quote = 0;
                }
            }
            else if (c == '\'' || c == '"')
            {
                quote = c;
            }
            else if (c == '#' && (i == begin || isSpace(_data[i - 1])))
            {
                return i;
            }
        }
        return end;
    }

    bool atEnd() const
    {
        return _index >= _lines.size();
    }

    const YamlLine &current() const
    {
        return _lines[_index];
    }

    bool isBlank(const YamlLine &line) const
    {
        return line.codeEnd <= line.begin + line.indent;
    }

    bool isPhysicalBlank(const YamlLine &line) const
    {
        return trimRight(_data, line.begin, line.rawEnd) == line.begin;
    }

    void skipBlankLines()
    {
        while (!atEnd() && isBlank(current()))
        {
            ++_index;
        }
    }

    bool isDocumentStart(const YamlLine &line) const
    {
        const size_t begin = line.begin + line.indent;
        return line.codeEnd - begin == 3 && _data[begin] == '-' &&
               _data[begin + 1] == '-' && _data[begin + 2] == '-';
    }

    bool isDocumentEnd(const YamlLine &line) const
    {
        const size_t begin = line.begin + line.indent;
        return line.codeEnd - begin == 3 && _data[begin] == '.' &&
               _data[begin + 1] == '.' && _data[begin + 2] == '.';
    }

    YamlValuePtr parseNode(size_t indent)
    {
        // At a given indentation a node is either a sequence, a map, or one
        // scalar. Child nodes are parsed only when their indentation grows.
        if (atEnd())
        {
            return std::make_shared<YamlValueNull>();
        }
        if (current().indent != indent)
        {
            fail(current(), current().indent + 1, "invalid indentation");
        }

        if (isSequenceMarker(_data, current()))
        {
            return parseSequence(indent);
        }

        size_t colon = 0;
        const size_t begin = current().begin + current().indent;
        if (findMappingColon(begin, current().codeEnd, colon))
        {
            return parseMap(indent);
        }

        const YamlLine line = current();
        ++_index;
        return parseScalar(line, begin, line.codeEnd);
    }

    YamlValuePtr parseMap(size_t indent)
    {
        YamlValueMapPtr object = std::make_shared<YamlValueMap>();
        parseMapEntries(*object, indent);
        return object;
    }

    void parseMapEntries(YamlValueMap &object, size_t indent)
    {
        // All entries in one map must have the same indentation. A greater
        // indentation belongs to the value of the preceding entry.
        while (true)
        {
            skipBlankLines();
            if (atEnd() || current().indent < indent)
            {
                return;
            }
            if (current().indent > indent)
            {
                fail(current(), current().indent + 1, "unexpected indentation in map");
            }

            const YamlLine line = current();
            const size_t begin = line.begin + indent;
            size_t colon = 0;
            if (!findMappingColon(begin, line.codeEnd, colon))
            {
                fail(line, indent + 1, "expected a map entry");
            }
            parseMapEntry(object, indent, line, begin, colon);
        }
    }

    void parseMapEntry(YamlValueMap &object, size_t parentIndent,
                       const YamlLine &line, size_t keyBegin, size_t colon)
    {
        // Parse the key before advancing the cursor so errors point to the
        // original line. An empty value is either a nested node or YAML null.
        const size_t keyEnd = trimRight(_data, keyBegin, colon);
        if (keyBegin == keyEnd)
        {
            fail(line, keyBegin - line.begin + 1, "map key cannot be empty");
        }

        const std::string key = parseKey(line, keyBegin, keyEnd);
        if (object.value.find(key) != object.value.end())
        {
            fail(line, keyBegin - line.begin + 1, "duplicate map key: " + key);
        }

        const size_t valueBegin = trimLeft(_data, colon + 1, line.codeEnd);
        const size_t valueEnd = trimRight(_data, valueBegin, line.codeEnd);
        ++_index;

        YamlValuePtr value;
        if (valueBegin == valueEnd)
        {
            skipBlankLines();
            if (!atEnd() && current().indent > parentIndent)
            {
                value = parseNode(current().indent);
            }
            else
            {
                value = std::make_shared<YamlValueNull>();
            }
        }
        else if (isBlockIndicator(valueBegin, valueEnd))
        {
            value = parseBlockScalar(parentIndent, valueBegin, valueEnd);
        }
        else
        {
            value = parseScalar(line, valueBegin, valueEnd);
        }

        object.value.emplace(std::move(key), value);
    }

    YamlValuePtr parseSequence(size_t indent)
    {
        // Sequence items may be scalars, nested blocks, or the first entry of
        // a map such as "- name: tars". Continuation map entries are consumed
        // at their own indentation level.
        YamlValueSequencePtr sequence = std::make_shared<YamlValueSequence>();

        while (true)
        {
            skipBlankLines();
            if (atEnd() || current().indent < indent)
            {
                return sequence;
            }
            if (current().indent > indent)
            {
                fail(current(), current().indent + 1, "unexpected indentation in sequence");
            }
            if (!isSequenceMarker(_data, current()))
            {
                fail(current(), indent + 1, "expected a sequence item");
            }

            const YamlLine line = current();
            const size_t valueBegin = trimLeft(_data, line.begin + indent + 1, line.codeEnd);
            const size_t valueEnd = trimRight(_data, valueBegin, line.codeEnd);

            if (valueBegin == valueEnd)
            {
                ++_index;
                skipBlankLines();
                if (!atEnd() && current().indent > indent)
                {
                    sequence->value.push_back(parseNode(current().indent));
                }
                else
                {
                    sequence->value.push_back(std::make_shared<YamlValueNull>());
                }
                continue;
            }

            size_t colon = 0;
            if (findMappingColon(valueBegin, valueEnd, colon))
            {
                YamlValueMapPtr item = std::make_shared<YamlValueMap>();
                parseMapEntry(*item, indent, line, valueBegin, colon);

                skipBlankLines();
                if (!atEnd() && current().indent > indent)
                {
                    if (!findMappingColon(current().begin + current().indent,
                                          current().codeEnd, colon))
                    {
                        fail(current(), current().indent + 1,
                             "expected a map entry after sequence map item");
                    }
                    parseMapEntries(*item, current().indent);
                }
                sequence->value.push_back(item);
            }
            else
            {
                ++_index;
                sequence->value.push_back(parseScalar(line, valueBegin, valueEnd));
            }
        }
    }

    std::string parseKey(const YamlLine &line, size_t begin, size_t end)
    {
        YamlValuePtr key = parseScalar(line, begin, end);
        if (!key || key->getType() != eYamlTypeString)
        {
            fail(line, begin - line.begin + 1, "only string map keys are supported");
        }
        return std::static_pointer_cast<YamlValueString>(key)->value;
    }

    YamlValuePtr parseScalar(const YamlLine &line, size_t begin, size_t end)
    {
        // Quoted values are always strings. Plain values are resolved in a
        // deterministic order: null, bool, integer, float, then string.
        begin = trimLeft(_data, begin, end);
        end = trimRight(_data, begin, end);
        if (begin == end)
        {
            return std::make_shared<YamlValueNull>();
        }

        if (_data[begin] == '\'' )
        {
            return std::make_shared<YamlValueString>(parseSingleQuoted(line, begin, end));
        }
        if (_data[begin] == '"')
        {
            return std::make_shared<YamlValueString>(parseDoubleQuoted(line, begin, end));
        }
        if (_data[begin] == '[' || _data[begin] == '{')
        {
            fail(line, begin - line.begin + 1, "flow collections are not supported");
        }

        if (equalIgnoreCase(_data, begin, end, "null") ||
            equalIgnoreCase(_data, begin, end, "~"))
        {
            return std::make_shared<YamlValueNull>();
        }
        if (equalIgnoreCase(_data, begin, end, "true"))
        {
            return std::make_shared<YamlValueBoolean>(true);
        }
        if (equalIgnoreCase(_data, begin, end, "false"))
        {
            return std::make_shared<YamlValueBoolean>(false);
        }

        std::int64_t integer = 0;
        bool integerSyntax = false;
        if (parseInteger(begin, end, integer, integerSyntax))
        {
            return std::make_shared<YamlValueInteger>(integer);
        }
        if (integerSyntax)
        {
            fail(line, begin - line.begin + 1, "integer value is out of range");
        }

        const std::string text(_data + begin, end - begin);
        if (text.find_first_of(".eE") != std::string::npos)
        {
            char *parsedEnd = 0;
            errno = 0;
            const double number = std::strtod(text.c_str(), &parsedEnd);
            if (parsedEnd == text.c_str() + text.size() && errno != ERANGE &&
                std::isfinite(number))
            {
                return std::make_shared<YamlValueFloat>(number);
            }
        }
        return std::make_shared<YamlValueString>(text);
    }

    bool parseInteger(size_t begin, size_t end, std::int64_t &result,
                      bool &integerSyntax) const
    {
        size_t pos = begin;
        bool negative = false;
        if (pos < end && (_data[pos] == '+' || _data[pos] == '-'))
        {
            negative = _data[pos] == '-';
            ++pos;
        }
        if (pos == end)
        {
            return false;
        }

        const size_t digitBegin = pos;
        std::uint64_t magnitude = 0;
        const std::uint64_t positiveLimit =
            static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
        const std::uint64_t negativeLimit = positiveLimit + 1;
        const std::uint64_t limit = negative ? negativeLimit : positiveLimit;

        while (pos < end && isDecimalDigit(_data[pos]))
        {
            integerSyntax = true;
            const unsigned digit = static_cast<unsigned>(_data[pos] - '0');
            if (magnitude > (limit - digit) / 10)
            {
                return false;
            }
            magnitude = magnitude * 10 + digit;
            ++pos;
        }

        if (pos == digitBegin || pos != end)
        {
            integerSyntax = false;
            return false;
        }

        if (negative)
        {
            if (magnitude == negativeLimit)
            {
                result = std::numeric_limits<std::int64_t>::min();
            }
            else
            {
                result = -static_cast<std::int64_t>(magnitude);
            }
        }
        else
        {
            result = static_cast<std::int64_t>(magnitude);
        }
        return true;
    }

    std::string parseSingleQuoted(const YamlLine &line, size_t begin, size_t end)
    {
        if (end <= begin + 1 || _data[end - 1] != '\'')
        {
            fail(line, begin - line.begin + 1, "unterminated single-quoted string");
        }

        std::string result;
        result.reserve(end - begin - 2);
        for (size_t pos = begin + 1; pos + 1 < end; ++pos)
        {
            if (_data[pos] == '\'' && pos + 1 < end - 1 && _data[pos + 1] == '\'')
            {
                result.push_back('\'');
                ++pos;
            }
            else
            {
                result.push_back(_data[pos]);
            }
        }
        return result;
    }

    std::string parseDoubleQuoted(const YamlLine &line, size_t begin, size_t end)
    {
        if (end <= begin + 1 || _data[end - 1] != '"')
        {
            fail(line, begin - line.begin + 1, "unterminated double-quoted string");
        }

        std::string result;
        result.reserve(end - begin - 2);
        for (size_t pos = begin + 1; pos + 1 < end; ++pos)
        {
            const char c = _data[pos];
            if (c != '\\')
            {
                if (c == '"')
                {
                    fail(line, pos - line.begin + 1, "unexpected quote in string");
                }
                result.push_back(c);
                continue;
            }

            if (++pos + 1 > end)
            {
                fail(line, pos - line.begin + 1, "incomplete escape sequence");
            }
            const char escaped = _data[pos];
            switch (escaped)
            {
            case '0': result.push_back('\0'); break;
            case 'a': result.push_back('\a'); break;
            case 'b': result.push_back('\b'); break;
            case 't': result.push_back('\t'); break;
            case 'n': result.push_back('\n'); break;
            case 'v': result.push_back('\v'); break;
            case 'f': result.push_back('\f'); break;
            case 'r': result.push_back('\r'); break;
            case 'e': result.push_back(0x1b); break;
            case '"': result.push_back('"'); break;
            case '\\': result.push_back('\\'); break;
            case '/': result.push_back('/'); break;
            case 'x':
            case 'u':
            case 'U':
            {
                const size_t digits = escaped == 'x' ? 2 : (escaped == 'u' ? 4 : 8);
                if (pos + digits >= end || pos + digits >= end - 1)
                {
                    fail(line, pos - line.begin + 1, "incomplete Unicode escape sequence");
                }
                std::uint32_t codepoint = 0;
                for (size_t i = 1; i <= digits; ++i)
                {
                    const int digit = hexValue(_data[pos + i]);
                    if (digit < 0)
                    {
                        fail(line, pos + i - line.begin + 1, "invalid Unicode escape sequence");
                    }
                    codepoint = (codepoint << 4) | static_cast<std::uint32_t>(digit);
                }
                appendUtf8(result, codepoint);
                pos += digits;
                break;
            }
            default:
                fail(line, pos - line.begin + 1, "unknown escape sequence");
            }
        }
        return result;
    }

    bool isBlockIndicator(size_t begin, size_t end) const
    {
        if (begin >= end || (_data[begin] != '|' && _data[begin] != '>'))
        {
            return false;
        }
        for (size_t pos = begin + 1; pos < end; ++pos)
        {
            if (_data[pos] != '-' && _data[pos] != '+') return false;
            if (pos > begin + 1) return false;
        }
        return true;
    }

    YamlValuePtr parseBlockScalar(size_t parentIndent, size_t begin, size_t end)
    {
        // Block content uses the first non-empty child indentation as its
        // baseline. Literal blocks preserve newlines; folded blocks replace
        // adjacent non-empty line breaks with spaces.
        const char style = _data[begin];
        bool strip = false;
        bool keep = false;
        if (begin + 1 < end)
        {
            strip = _data[begin + 1] == '-';
            keep = _data[begin + 1] == '+';
        }

        size_t blockIndent = std::numeric_limits<size_t>::max();
        for (size_t pos = _index; pos < _lines.size(); ++pos)
        {
            if (isPhysicalBlank(_lines[pos])) continue;
            if (_lines[pos].indent <= parentIndent) break;
            blockIndent = _lines[pos].indent;
            break;
        }

        std::string result;
        bool hasLine = false;
        bool previousBlank = false;
        while (_index < _lines.size())
        {
            const YamlLine &line = current();
            if (isPhysicalBlank(line))
            {
                result.push_back('\n');
                hasLine = true;
                previousBlank = true;
                ++_index;
                continue;
            }
            if (line.indent <= parentIndent)
            {
                break;
            }
            if (blockIndent == std::numeric_limits<size_t>::max() || line.indent < blockIndent)
            {
                fail(line, line.indent + 1, "invalid block scalar indentation");
            }

            const size_t contentBegin = line.begin + blockIndent;
            const size_t contentLength = line.rawEnd - contentBegin;
            if (style == '>' && hasLine && !previousBlank && !result.empty() &&
                result[result.size() - 1] == '\n')
            {
                result[result.size() - 1] = ' ';
            }
            result.append(_data + contentBegin, contentLength);
            result.push_back('\n');
            hasLine = true;
            previousBlank = false;
            ++_index;
        }

        if (strip)
        {
            size_t newSize = result.size();
            while (newSize > 0 && result[newSize - 1] == '\n') --newSize;
            result.resize(newSize);
        }
        else if (!keep && hasLine)
        {
            size_t newSize = result.size();
            while (newSize > 1 && result[newSize - 1] == '\n' &&
                   result[newSize - 2] == '\n') --newSize;
            result.resize(newSize);
        }
        return std::make_shared<YamlValueString>(result);
    }

    bool findMappingColon(size_t begin, size_t end, size_t &colon) const
    {
        // A colon is a mapping separator only outside quotes and when followed
        // by whitespace or the end of the line; this keeps URLs as scalars.
        char quote = 0;
        for (size_t pos = begin; pos < end; ++pos)
        {
            const char c = _data[pos];
            if (quote == '\'')
            {
                if (c == '\'' && pos + 1 < end && _data[pos + 1] == '\'') ++pos;
                else if (c == '\'') quote = 0;
            }
            else if (quote == '"')
            {
                if (c == '\\' && pos + 1 < end) ++pos;
                else if (c == '"') quote = 0;
            }
            else if (c == '\'' || c == '"')
            {
                quote = c;
            }
            else if (c == ':' && (pos + 1 == end || isSpace(_data[pos + 1])))
            {
                colon = pos;
                return true;
            }
        }
        return false;
    }

    void fail(const YamlLine &line, size_t column, const std::string &message) const
    {
        failAt(line.number, column, message);
    }

    static void failAt(size_t line, size_t column, const std::string &message)
    {
        std::ostringstream out;
        out << "yaml parse error at line " << line << ", column " << column << ": " << message;
        throw TC_Yaml_Exception(out.str());
    }

private:
    const char *_data;
    size_t _length;
    std::vector<YamlLine> _lines;
    size_t _index;
};

}

YamlValuePtr YamlValueMap::get(const std::string &key) const
{
    std::map<std::string, YamlValuePtr>::const_iterator it = value.find(key);
    return it == value.end() ? YamlValuePtr() : it->second;
}

bool YamlValueMap::has(const std::string &key) const
{
    return value.find(key) != value.end();
}

YamlNode::YamlNode()
{
}

YamlNode::YamlNode(const YamlValuePtr &value, const std::string &path)
    : _value(value), _path(path)
{
}

bool YamlNode::exists() const
{
    return static_cast<bool>(_value);
}

bool YamlNode::isNull() const
{
    return !_value || _value->getType() == eYamlTypeNull;
}

bool YamlNode::isMap() const
{
    return _value && _value->getType() == eYamlTypeMap;
}

bool YamlNode::isSequence() const
{
    return _value && _value->getType() == eYamlTypeSequence;
}

size_t YamlNode::size() const
{
    if (isMap())
    {
        return std::static_pointer_cast<YamlValueMap>(_value)->value.size();
    }
    if (isSequence())
    {
        return std::static_pointer_cast<YamlValueSequence>(_value)->value.size();
    }
    return 0;
}

YamlNode YamlNode::child(const YamlValuePtr &value, const std::string &path) const
{
    return YamlNode(value, path);
}

YamlNode YamlNode::missing(const std::string &path) const
{
    return YamlNode(YamlValuePtr(), path);
}

YamlNode YamlNode::operator[](const std::string &key) const
{
    const std::string path = childPath(_path, key);
    if (!isMap())
    {
        return missing(path);
    }

    const YamlValueMapPtr object = std::static_pointer_cast<YamlValueMap>(_value);
    std::map<std::string, YamlValuePtr>::const_iterator it = object->value.find(key);
    return it == object->value.end() ? missing(path) : child(it->second, path);
}

YamlNode YamlNode::operator[](size_t index) const
{
    const std::string path = childPath(_path, std::to_string(index));
    if (!isSequence())
    {
        return missing(path);
    }

    const YamlValueSequencePtr sequence = std::static_pointer_cast<YamlValueSequence>(_value);
    return index >= sequence->value.size() ? missing(path) : child(sequence->value[index], path);
}

YamlNode YamlNode::at(const std::string &key) const
{
    if (!isMap())
    {
        throwType("map");
    }

    YamlNode node = (*this)[key];
    if (!node.exists())
    {
        throw TC_Yaml_Exception("yaml node does not exist at path: " + node._path);
    }
    return node;
}

YamlNode YamlNode::at(size_t index) const
{
    if (!isSequence())
    {
        throwType("sequence");
    }

    YamlNode node = (*this)[index];
    if (!node.exists())
    {
        throw TC_Yaml_Exception("yaml node does not exist at path: " + node._path);
    }
    return node;
}

YamlNode YamlNode::atPath(const std::string &path) const
{
    return atPath(path, true);
}

YamlNode YamlNode::getPath(const std::string &path) const
{
    return atPath(path, false);
}

YamlNode YamlNode::atPath(const std::string &path, bool strict) const
{
    if (path.empty())
    {
        return *this;
    }

    YamlNode node = *this;
    size_t begin = 0;
    while (begin <= path.size())
    {
        const size_t dot = path.find('.', begin);
        const size_t end = dot == std::string::npos ? path.size() : dot;
        if (begin == end)
        {
            if (strict)
            {
                throw TC_Yaml_Exception("invalid empty component in YAML path: " + path);
            }
            return YamlNode();
        }

        const std::string key = path.substr(begin, end - begin);
        node = strict ? node.at(key) : node[key];
        if (dot == std::string::npos)
        {
            break;
        }
        begin = dot + 1;
    }
    return node;
}

void YamlNode::throwType(const char *expected) const
{
    std::ostringstream out;
    out << "yaml node at path '" << (_path.empty() ? "<root>" : _path)
        << "' is not a " << expected;
    if (_value)
    {
        out << " (actual type: " << yamlTypeName(_value->getType()) << ")";
    }
    else
    {
        out << " (value is missing)";
    }
    throw TC_Yaml_Exception(out.str());
}

std::string YamlNode::asString(const std::string &defaultValue) const
{
    if (!_value || _value->getType() == eYamlTypeNull)
    {
        return defaultValue;
    }
    if (_value->getType() != eYamlTypeString)
    {
        throwType("string");
    }
    return std::static_pointer_cast<YamlValueString>(_value)->value;
}

std::int64_t YamlNode::asInt64(std::int64_t defaultValue) const
{
    if (!_value || _value->getType() == eYamlTypeNull)
    {
        return defaultValue;
    }
    if (_value->getType() != eYamlTypeInteger)
    {
        throwType("integer");
    }
    return std::static_pointer_cast<YamlValueInteger>(_value)->value;
}

double YamlNode::asDouble(double defaultValue) const
{
    if (!_value || _value->getType() == eYamlTypeNull)
    {
        return defaultValue;
    }
    if (_value->getType() == eYamlTypeInteger)
    {
        return static_cast<double>(std::static_pointer_cast<YamlValueInteger>(_value)->value);
    }
    if (_value->getType() != eYamlTypeFloat)
    {
        throwType("float");
    }
    return std::static_pointer_cast<YamlValueFloat>(_value)->value;
}

bool YamlNode::asBool(bool defaultValue) const
{
    if (!_value || _value->getType() == eYamlTypeNull)
    {
        return defaultValue;
    }
    if (_value->getType() != eYamlTypeBoolean)
    {
        throwType("boolean");
    }
    return std::static_pointer_cast<YamlValueBoolean>(_value)->value;
}

YamlNode TC_Yaml::parse(const std::string &text)
{
    return YamlNode(getValue(text), std::string());
}

YamlNode TC_Yaml::parse(const std::vector<char> &buffer)
{
    return YamlNode(getValue(buffer), std::string());
}

YamlNode TC_Yaml::parseFile(const std::string &fileName)
{
    std::ifstream input(fileName.c_str(), std::ios::in | std::ios::binary);
    if (!input)
    {
        throw TC_Yaml_Exception("failed to open YAML file: " + fileName);
    }

    const std::string text((std::istreambuf_iterator<char>(input)),
                           std::istreambuf_iterator<char>());
    return parse(text);
}

YamlValuePtr TC_Yaml::getValue(const std::string &text)
{
    return YamlParser(text.data(), text.size()).parse();
}

YamlValuePtr TC_Yaml::getValue(const std::vector<char> &buffer)
{
    return YamlParser(buffer.empty() ? 0 : &buffer[0], buffer.size()).parse();
}

}

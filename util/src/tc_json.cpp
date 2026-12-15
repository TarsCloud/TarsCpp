#include "util/tc_json.h"

#include <cmath>
#if defined(__APPLE__)
#include <xlocale.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <cstdlib>
#include <locale.h>
#endif
#include <array>
#include <type_traits>
#include <cstddef>
#include <new>
#include <locale>

// Select only instructions guaranteed by the compiler target. ARM64EC
// also defines x64 compatibility macros, so exclude it from the SSE path.
#if !defined(TARS_JSON_PORTABLE)
# if defined(__aarch64__) && defined(__ARM_NEON)
#  define TARS_JSON_NEON 1
# elif defined(_M_ARM64) && !defined(_M_ARM64EC)
#  define TARS_JSON_NEON 1
# elif !defined(_M_ARM64EC) && (defined(__SSE2__) || defined(_M_X64) || \
       (defined(_M_IX86_FP) && _M_IX86_FP >= 2))
#  define TARS_JSON_SSE2 1
# endif
#endif

#if defined(TARS_JSON_SSE2)
#include <emmintrin.h>
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#elif defined(TARS_JSON_NEON)
#if defined(_MSC_VER) && !defined(__clang__)
#include <arm64_neon.h>
#else
#include <arm_neon.h>
#endif
#endif
#include <cfenv>
#include <cstring>
#if defined(__linux__) || defined(__APPLE__)
#include <langinfo.h>
#else
#include <clocale>
#endif
#include <ctgmath>
#include <fstream>
#include <iterator>
#include <sstream>
#include <iostream>
#include <iomanip>
#include "util/tc_common.h"
#include "util/tc_port.h"

namespace tars
{

#if defined(_WIN32) && (defined(UTIL_DLL_EXPORT) || defined(__MINGW32__))
// A DLL may be unloaded before worker threads exit. Do not register
// thread-local destructors whose code would then be unmapped. MinGW
// also uses this path to avoid re-entering emulated TLS at thread exit.

template<class T> static T *makeNode() { return new T(); }
void JsonValue::releaseNode() { delete this; }
static void beginDocument() {}
#else
namespace
{
// Cache raw storage only. Nodes still run their normal constructors and
// destructors and may outlive the parser or be released on another thread.
struct FreeBlock { FreeBlock *next; };

struct NodeCache;
thread_local NodeCache *activeCache = nullptr;
thread_local bool cacheDestroyed = false;

#ifndef TARS_JSON_CACHE_KIB
#define TARS_JSON_CACHE_KIB 384
#endif
struct NodeCache
{
	static constexpr size_t maxBytes = size_t(TARS_JSON_CACHE_KIB) * 1024;
	// Ordinary new supplies fundamental alignment. Equal-sized built-in
	// nodes can share storage after the previous object's lifetime ends.
	using Largest = std::aligned_union<0, JsonValueNum, JsonValueString,
		JsonValueBoolean, JsonValueObj, JsonValueArray, JsonValueNull>::type;
	static constexpr size_t slots = sizeof(Largest) / alignof(FreeBlock) + 1;
	struct Bin
	{
		FreeBlock *head = nullptr;
		size_t count = 0;
		size_t unused = 0;
		size_t previous = 0;

		void *pop()
		{
			auto *block = head;
			head = block->next;
			unused = std::min(unused, --count);
			return block;
		}
		~Bin() { while (head) ::operator delete(pop()); }
	};
	Bin bins[slots];
	size_t cachedBytes = 0;
	bool full = false;

	template<class T> Bin &bin()
	{
		static_assert(alignof(T) <= alignof(std::max_align_t), "over-aligned node");
		static_assert(sizeof(T) % alignof(FreeBlock) == 0, "invalid node size");
		return bins[sizeof(T) / alignof(FreeBlock)];
	}

	// Under pressure release only blocks that stayed idle across two documents.
	// Alternating document shapes can then reuse both sets of blocks.
	void advance()
	{
		for (size_t i = 1; i < slots; ++i)
		{
			auto &b = bins[i];
			const size_t trim = full ? std::min(b.previous, b.unused) : 0;
			b.previous = b.unused - trim;
			cachedBytes -= trim * i * alignof(FreeBlock);
			for (size_t n = trim; n; --n) ::operator delete(b.pop());
			b.unused = b.count;
		}
		full = false;
	}

	NodeCache() { activeCache = this; }
	~NodeCache()
	{
		activeCache = nullptr;
		cacheDestroyed = true;
	}
};
}

static void beginDocument()
{
	if (activeCache) activeCache->advance();
}

template<class T> static T *makeNode()
{
	const size_t size = sizeof(T);
	if (!activeCache && !cacheDestroyed)
	{
		static thread_local NodeCache cache;
		(void)cache;
	}
	if (!activeCache) return new T();
	auto &bin = activeCache->bin<T>();
	if (!bin.head) return new T();
	auto *block = bin.pop();
	activeCache->cachedBytes -= size;
	try { return ::new (block) T(); }
	catch (...) { ::operator delete(block); throw; }
}

template<class T> static void recycle(T *node)
{
	// Only exact built-in types reach here. External subclasses always use
	// their virtual destructor and their own deallocation function.
	node->~T();
	if (sizeof(T) > NodeCache::maxBytes - activeCache->cachedBytes)
	{
		activeCache->full = true;
		::operator delete(node);
		return;
	}
	auto &bin = activeCache->bin<T>();
	bin.head = ::new (node) FreeBlock{bin.head};
	++bin.count;
	activeCache->cachedBytes += sizeof(T);
}

void JsonValue::releaseNode()
{
	if (activeCache)
	{
		// A different RTTI address across DSOs simply bypasses the cache.
		const std::type_info *type = &typeid(*this);
		if (type == &typeid(JsonValueNum))
			return recycle(static_cast<JsonValueNum*>(this));
		if (type == &typeid(JsonValueString))
			return recycle(static_cast<JsonValueString*>(this));
		if (type == &typeid(JsonValueObj))
			return recycle(static_cast<JsonValueObj*>(this));
		if (type == &typeid(JsonValueBoolean))
			return recycle(static_cast<JsonValueBoolean*>(this));
		if (type == &typeid(JsonValueArray))
			return recycle(static_cast<JsonValueArray*>(this));
		if (type == &typeid(JsonValueNull))
			return recycle(static_cast<JsonValueNull*>(this));
	}
	delete this;
}
#endif

#define FILTER_SPACE while(isspace((int)c)) {c=reader.read();}

vector<JsonValuePtr>::iterator JsonValueArray::find(eJsonType type, const string &e)
{
	if(type != eJsonTypeNum && type != eJsonTypeBoolean && type != eJsonTypeString)
	{
		return value.end();
	}

	for(auto it = value.begin(); it != value.end(); ++it)
	{
		auto i = *it;

		if (i->getType() == type)
		{
			switch(type)
			{
			case eJsonTypeNum:
			{
				JsonValueNumPtr v = JsonValueNumPtr::dynamicCast(i);
				if (v->isInt && v->lvalue == TC_Common::strto<int64_t>(e))
				{
					return it;
				}
				else if (!v->isInt &&
						 TC_Common::equal(v->value, TC_Common::strto<double>(e)))
				{
					return it;
				}
				break;
			}
			case eJsonTypeString:
			{
				JsonValueStringPtr v = JsonValueStringPtr::dynamicCast(i);

				if(v->value == e)
				{
					return it;
				}

				break;
			}
			case eJsonTypeBoolean:
			{
				JsonValueBooleanPtr v = JsonValueBooleanPtr::dynamicCast(i);
				bool b = (TC_Port::strncasecmp(e.c_str(), "true", e.length()) == 0);

				if(v->value == b)
				{
					return it;
				}
				break;
			}
			default:
				break;
			}
		}
	}

	return value.end();
}

vector<JsonValuePtr>::iterator  JsonValueArray::find(const JsonValuePtr &e)
{
	auto type = e->getType();

	if(type != eJsonTypeNum && type != eJsonTypeBoolean && type != eJsonTypeString)
	{
		return value.end();
	}

	for(auto it = value.begin(); it != value.end(); ++it)
	{
		auto i = *it;

		if (i->getType() == type)
		{
			switch(type)
			{
			case eJsonTypeNum:
			{
				JsonValueNumPtr v = JsonValueNumPtr::dynamicCast(i);
				JsonValueNumPtr y = JsonValueNumPtr::dynamicCast(e);
				if (v->isInt && v->lvalue == y->lvalue)
				{
					return it;
				}
				else if (!v->isInt && TC_Common::equal(v->value, y->value))
				{
					return it;
				}
				break;
			}
			case eJsonTypeString:
			{
				JsonValueStringPtr v = JsonValueStringPtr::dynamicCast(i);
				JsonValueStringPtr y = JsonValueStringPtr::dynamicCast(e);

				if(v->value == y->value)
				{
					return it;
				}

				break;
			}
			case eJsonTypeBoolean:
			{
				JsonValueBooleanPtr v = JsonValueBooleanPtr::dynamicCast(i);
				JsonValueBooleanPtr y = JsonValueBooleanPtr::dynamicCast(e);

				if(v->value == y->value)
				{
					return it;
				}
				break;
			}
			default:
				break;
			}
		}
	}

	return value.end();
}

JsonValuePtr TC_Json::getValue(BufferJsonReader & reader)
{
	char c=reader.read();
	FILTER_SPACE;

	switch(c)
	{
		case '{':
			return getObj(reader);
			break;
		case '[':
			return getArray(reader);
			break;
		case '"':
			//case '\'':
			return getString(reader,c);
			break;
		case 'T':
		case 't':
		case 'F':
		case 'f':
			return getBoolean(reader,c);
			break;
		case '0':
		case '1':
		case '2':
		case '3':
		case '4':
		case '5':
		case '6':
		case '7':
		case '8':
		case '9':
		case '-':
			return getNum(reader,c);
			break;
		case 'n':
		case 'N':
			return getNull(reader,c);
		default:
			char s[64];
			snprintf(s, sizeof(s), "buffer overflow when peekBuf, over %u.", (uint32_t)(uint32_t)reader.getCur());
			throw TC_Json_Exception(s);
	}
}

JsonValuePtr TC_Json::getObj(BufferJsonReader & reader)
{
	auto *p = makeNode<JsonValueObj>();
	JsonValuePtr owner(p);
	bool bFirst=true;
	while(1)
	{
		char c=reader.read();
		FILTER_SPACE;
		if(c == '}' && bFirst)
		{
			return owner;
		}
		bFirst=false;

		if(c != '"')
		{
			char s[64];
			snprintf(s, sizeof(s), "get obj error(key is not string)[pos:%u]", (uint32_t)reader.getCur());
			throw TC_Json_Exception(s);
		}
		string key;
		readString(reader, '"', key);
		c=reader.read();
		FILTER_SPACE;
		if(c != ':')
		{
			char s[64];
			snprintf(s, sizeof(s), "get obj error(: not find)[pos:%u]", (uint32_t)reader.getCur());
			throw TC_Json_Exception(s);
		}
		JsonValuePtr pValue=getValue(reader);
		p->value[std::move(key)] = std::move(pValue);

		c=reader.read();
		FILTER_SPACE;

		if(c == ',')
			continue;
		if(c == '}')
			return owner;

		char s[64];
		snprintf(s, sizeof(s), "get obj error(, not find)[pos:%u]", (uint32_t)reader.getCur());
		throw TC_Json_Exception(s);
	}
}

JsonValuePtr TC_Json::getArray(BufferJsonReader & reader)
{
	auto *p = makeNode<JsonValueArray>();
	JsonValuePtr owner(p);
	bool bFirst=true;
	while(1)
	{
		char c;
		if(bFirst)
		{
			c=reader.read();
			FILTER_SPACE;
			if(c == ']')
			{
				return owner;
			}
			reader.back();
		}
		bFirst=false;

		if (p->value.empty())
			p->value.reserve(2);
		else if (p->value.size() == 2)
			p->value.reserve(8);
		p->value.push_back(getValue(reader));

		c=reader.read();
		FILTER_SPACE;
		if(c == ',')
			continue;
		if(c == ']')
			return owner;

		char s[64];
		snprintf(s, sizeof(s), "get vector error(, not find )[pos:%u]", (uint32_t)reader.getCur());
		throw TC_Json_Exception(s);
	}
}

JsonValuePtr TC_Json::getString(BufferJsonReader & reader,char head)
{
	auto *p = makeNode<JsonValueString>();
	JsonValuePtr owner(p);
	readString(reader, head, p->value);
	return owner;
}

namespace
{
// Return the first delimiter or escape. Never load past the supplied buffer,
// which may be an unterminated vector and may contain embedded zero bytes.
inline const char *findStringStop(const char *p, const char *end, char quote)
{
#if defined(TARS_JSON_SSE2) || defined(TARS_JSON_NEON)
	while (end - p >= 16)
	{
#if defined(TARS_JSON_SSE2)
		const __m128i bytes = _mm_loadu_si128(reinterpret_cast<const __m128i *>(p));
		const __m128i stops = _mm_or_si128(_mm_cmpeq_epi8(bytes, _mm_set1_epi8(quote)),
		                                   _mm_cmpeq_epi8(bytes, _mm_set1_epi8('\\')));
		const unsigned mask = static_cast<unsigned>(_mm_movemask_epi8(stops));
		if (mask)
		{
#if defined(_MSC_VER)
			unsigned long index;
			_BitScanForward(&index, mask);
			return p + index;
#elif defined(__GNUC__) || defined(__clang__)
			return p + __builtin_ctz(mask);
#else
			break;
#endif
		}
#else
		const uint8x16_t bytes = vld1q_u8(reinterpret_cast<const uint8_t *>(p));
		const uint8x16_t stops = vorrq_u8(vceqq_u8(bytes, vdupq_n_u8(quote)),
		                                  vceqq_u8(bytes, vdupq_n_u8('\\')));
		if (vmaxvq_u8(stops))
			break;
#endif
		p += 16;
	}
#endif
	// Locate the first hit in a matching block, or scan the remaining tail.
	while (p != end && *p != quote && *p != '\\')
		++p;
	return p;
}
}

void TC_Json::readString(BufferJsonReader &reader, char head, string &out)
{
	const char *end = reader._buf + reader._buf_len;
	for (;;)
	{
		const char *start = reader.getPoint();
		// Consecutive escapes have no ordinary bytes to append.
		const char *stop = start != end && (*start == '\\' || *start == head)
			? start : findStringStop(start, end, head);
		reader._cur += stop - start;
		// Keep the reader's original exception and byte offset on truncation.
		const char marker = reader.read();
		if (stop != start)
			out.append(start, stop - start);
		if (marker == head)
			return;

		const char c = reader.read();
		if(c == '\\' || c == '\"' || c == '/')
			out.append(1,c);
		else if(c == 'b')
			out.append(1,'\b');
		else if(c == 'f')
			out.append(1,'\f');
		else if(c == 'n')
			out.append(1,'\n');
		else if(c == 'r')
			out.append(1,'\r');
		else if(c == 't')
			out.append(1,'\t');
		else if(c == 'u')
		{
			uint32_t iCode=getHex(reader);

			if (iCode < 0x00080)
			{
				out.append(1,(char)(iCode & 0xFF));
			}
			else if (iCode < 0x00800)
			{
				out.append(1,(char)(0xC0 + ((iCode >> 6) & 0x1F)));
				out.append(1,(char)(0x80 + (iCode & 0x3F)));
			}
			else
			{
				out.append(1,(char)(0xE0 + ((iCode >> 12) & 0x0F)));
				out.append(1,(char)(0x80 + ((iCode >> 6) & 0x3F)));
				out.append(1,(char)(0x80 + (iCode & 0x3F)));
			}
		}
	}
}

JsonValuePtr TC_Json::getNum(BufferJsonReader &reader, char head)
{
	const char *start = reader.getPoint() - 1;
	const char *end = reader._buf + reader._buf_len;
	const bool negative = head == '-';
	const char *it = start + negative;
	const auto digit = [](char c) { return c >= '0' && c <= '9'; };
	const auto invalid = [&]() {
		return TC_Json_Exception("get num error[pos:" +
			TC_Common::tostr(static_cast<size_t>(it - reader._buf)) + "]");
	};
	if (it == end || !digit(*it)) throw invalid();

	const uint64_t limit = uint64_t(INT64_MAX) + negative;
	uint64_t magnitude = 0;
	bool overflow = false;
	do
	{
		const unsigned d = *it++ - '0';
		if (magnitude > limit / 10 || (magnitude == limit / 10 && d > limit % 10))
			overflow = true;
		if (!overflow) magnitude = magnitude * 10 + d;
	} while (it != end && digit(*it));

	const char *point = it;
	const bool decimal = it != end && *it == '.';
	if (decimal)
	{
		++it;
		if (it == end || !digit(*it)) throw invalid();
		do { ++it; } while (it != end && digit(*it));
	}
	const bool exponent = it != end && (*it == 'e' || *it == 'E');
	if (exponent)
	{
		++it;
		if (it != end && (*it == '+' || *it == '-')) ++it;
		if (it == end || !digit(*it)) throw invalid();
		do { ++it; } while (it != end && digit(*it));
	}
	reader._cur = it - reader._buf;
	const bool integer = !decimal && !exponent;
	if (integer && overflow) throw invalid();

	auto *p = makeNode<JsonValueNum>();
	JsonValuePtr owner(p);
	p->isInt = integer;
	if (integer)
	{
		p->lvalue = magnitude > uint64_t(INT64_MAX) ? INT64_MIN :
			(negative ? -int64_t(magnitude) : int64_t(magnitude));
		p->value = static_cast<double>(p->lvalue);
		return owner;
	}

	// With at most 15 digits both operands are exact doubles. A single
	// division rounds once, including for negative values and signed zero.
	if (decimal && !exponent && it - start - negative <= 16)
	{
		uint64_t divisor = 1;
		for (const char *d = point + 1; d != it; ++d)
		{
			magnitude = magnitude * 10 + (*d - '0');
			divisor *= 10;
		}
		p->value = (negative ? -double(magnitude) : double(magnitude)) / double(divisor);
		p->lvalue = JsonValueNum::integerPart(p->value);
		return owner;
	}

	// Longer decimals and exponents need the complete token.
#if defined(__APPLE__) || (defined(__linux__) && !defined(__ANDROID__))
	struct NumericLocale
	{
		locale_t value = newlocale(LC_NUMERIC_MASK, "C", nullptr);
		~NumericLocale() { if (value) freelocale(value); }
	};
	static const NumericLocale locale;
	char token[128];
	if (locale.value)
	{
		// libc++ streams report failure for valid subnormals and underflow.
		if (size_t(it - start) < sizeof(token))
		{
			std::memcpy(token, start, it - start);
			token[it - start] = 0;
			p->value = strtod_l(token, nullptr, locale.value);
		}
		else
		{
			p->value = strtod_l(string(start, it).c_str(), nullptr, locale.value);
		}
		if (!std::isfinite(p->value)) throw invalid();
	}
	else
#endif
	{
		std::istringstream input(string(start, it));
		input.imbue(std::locale::classic());
		if (!(input >> p->value) || !std::isfinite(p->value)) throw invalid();
	}
	p->lvalue = JsonValueNum::integerPart(p->value);
	return owner;
}

JsonValuePtr TC_Json::getBoolean(BufferJsonReader & reader,char c)
{
	bool bOk=false;
	bool bValue;
	if(c=='t'||c=='T')
	{
		c=reader.read();
		if(c=='r'||c=='R')
		{
			c=reader.read();
			if(c=='u'||c=='U')
			{
				c=reader.read();
				if(c=='e'||c=='E')
				{
					bValue=true;
					bOk=true;
				}
			}
		}
	}
	else if(c=='f'||c=='F')
	{
		c=reader.read();
		if(c=='a'||c=='A')
		{
			c=reader.read();
			if(c=='l'||c=='L')
			{
				c=reader.read();
				if(c=='s'||c=='S')
				{
					c=reader.read();
					if(c=='e'||c=='E')
					{
						bValue=false;
						bOk=true;
					}
				}
			}
		}
	}

	if(!bOk)
	{
		char s[64];
		snprintf(s, sizeof(s), "get bool error[pos:%u]", (uint32_t)reader.getCur());
		throw TC_Json_Exception(s);
	}

	auto *p = makeNode<JsonValueBoolean>();
	JsonValuePtr owner(p);
	p->value=bValue;
	return owner;
}

JsonValuePtr TC_Json::getNull(BufferJsonReader & reader,char c)
{
	assert(c=='n' || c=='N');
	bool bOk=false;
	c=reader.read();
	if(c=='u'||c=='U')
	{
		c=reader.read();
		if(c=='l'||c=='L')
		{
			c=reader.read();
			if(c=='l'||c=='L')
			{
				bOk=true;
			}
		}
	}
	if(!bOk)
	{
		char s[64];
		snprintf(s, sizeof(s), "get NULL error[pos:%u]", (uint32_t)reader.getCur());
		throw TC_Json_Exception(s);
	}
	return makeNode<JsonValueNull>();
}

uint32_t TC_Json::getHex(BufferJsonReader & reader)
{
	uint32_t iCode=0;
	char c;
	for(int iLoop=0;iLoop<4;iLoop++)
	{
		c=reader.read();
		if(c>='a'&&c<='f')
			iCode=iCode*16+c-'a'+10;
		else if(c>='A'&&c<='F')
			iCode=iCode*16+c-'A'+10;
		else if(c>='0'&&c<='9')
			iCode=iCode*16+c-'0';
		else
		{
			char s[64];
			snprintf(s, sizeof(s), "get string error3(\\u)[pos:%u]", (uint32_t)reader.getCur());
			throw TC_Json_Exception(s);
		}
	}
	return iCode;
}


string TC_Json::writeValue(const JsonValuePtr & p, bool withSpace)
{
	string ostr;
	writeValue(p, ostr, withSpace);
	return ostr;
}

namespace
{
struct VectorOutput
{
	vector<char>& buf;
	bool plainStrings;

	void append(const char *data, size_t size)
	{
		if (size == 0)
			return;
		if (size <= 2)
		{
			buf.push_back(data[0]);
			if (size == 2)
				buf.push_back(data[1]);
			return;
		}
		buf.insert(buf.end(), data, data + size);
	}

	void push_back(char c) { buf.push_back(c); }
	void operator+=(const char *s) { append(s, std::char_traits<char>::length(s)); }
	void operator+=(const string &s) { append(s.data(), s.size()); }
};

template<class Output>
void writeNode(const JsonValuePtr &p, Output &out, bool withSpace, size_t prefix = 0);

#if defined(FE_TONEAREST) && !defined(TARS_JSON_PORTABLE)
bool usesDecimalPoint()
{
#if defined(__linux__) || defined(__APPLE__)
	const char *point = nl_langinfo(RADIXCHAR);
#else
	const auto *locale = std::localeconv();
	const char *point = locale ? locale->decimal_point : nullptr;
#endif
	return point && point[0] == '.' && point[1] == '\0';
}
#endif

inline char *prependDigits(char *pos, uint64_t digits)
{
	do
	{
		*--pos = '0' + digits % 10;
		digits /= 10;
	} while (digits);
	return pos;
}

template<class Output>
void writeDouble(double value, Output &out)
{
#if defined(FE_TONEAREST) && !defined(TARS_JSON_PORTABLE)
	// Half-integers are exactly representable in this range. Only a
	// product rounded onto a midpoint can hide which side it came from.
	if (std::fabs(value) < 5e8 && std::fegetround() == FE_TONEAREST &&
	    usesDecimalPoint())
	{
		const double magnitude = std::fabs(value);
		const double scaled = magnitude * 1000000.0;
		double rounded = std::nearbyint(scaled);
		if (std::fabs(scaled - rounded) == 0.5)
		{
			// Recover the exact product error.
			const double error = std::fma(magnitude, 1000000.0, -scaled);
			// CRT versions differ on exact ties. Preserve the local formatter.
			if (error == 0)
			{
				out += TC_Common::tostr(value);
				return;
			}
			rounded = scaled + (error > 0 ? 0.5 : -0.5);
		}
		uint64_t digits = static_cast<uint64_t>(rounded);
		char buf[32];
		char *end = buf + sizeof(buf);
		char *pos = end;
		for (int i = 0; i < 6; ++i)
		{
			if (digits % 10 || pos != end)
				*--pos = '0' + digits % 10;
			digits /= 10;
		}
		if (pos != end)
			*--pos = '.';
		pos = prependDigits(pos, digits);
		if (std::signbit(value))
			*--pos = '-';
		out.append(pos, end - pos);
		return;
	}
#endif
	out += TC_Common::tostr(value);
}

// Extra bytes emitted for each escaped input byte, shared by sizing and writing.
const std::array<unsigned char, 256> &escapeSizes()
{
	static const std::array<unsigned char, 256> sizes = [] {
		std::array<unsigned char, 256> table = {};
		for (int i = 0; i < 32; ++i) table[i] = 5;
		for (unsigned char c : { '\b', '\f', '\n', '\r', '\t', '"', '\\', '/' }) table[c] = 1;
		return table;
	}();
	return sizes;
}

struct StringSize
{
	size_t bytes;
	size_t limit;
	bool plainStrings;

	void append(const char *, size_t n)
	{
		if (n > limit - bytes) throw std::length_error("JSON too large");
		bytes += n;
	}
	void push_back(char) { append(nullptr, 1); }
	void operator+=(const char *s) { append(s, std::strlen(s)); }
	void operator+=(const string &s) { append(s.data(), s.size()); }
};

template<class Output>
void writeEscapedString(const string &s, Output &ostr)
{
	const auto &escapeExtra = escapeSizes();
	ostr.push_back('"');
	const char *start = s.data();
	const char *end = start + s.size();
	for (const char *it = start; it != end; ++it)
	{
#if defined(TARS_JSON_SSE2) || defined(TARS_JSON_NEON)
		// Unsigned comparison keeps UTF-8 bytes on the ordinary path.
		while (end - it >= 16)
		{
#if defined(TARS_JSON_SSE2)
			const __m128i bytes = _mm_loadu_si128(reinterpret_cast<const __m128i *>(it));
			const __m128i controls = _mm_cmpeq_epi8(bytes, _mm_min_epu8(bytes, _mm_set1_epi8(31)));
			const __m128i quotes = _mm_cmpeq_epi8(bytes, _mm_set1_epi8('"'));
			const __m128i slashes = _mm_or_si128(_mm_cmpeq_epi8(bytes, _mm_set1_epi8('/')),
			                                    _mm_cmpeq_epi8(bytes, _mm_set1_epi8('\\')));
			const int mask = _mm_movemask_epi8(_mm_or_si128(_mm_or_si128(controls, quotes), slashes));
			if (mask)
				break;
#else
			const uint8x16_t bytes = vld1q_u8(reinterpret_cast<const uint8_t *>(it));
			const uint8x16_t controls = vcltq_u8(bytes, vdupq_n_u8(32));
			const uint8x16_t quotes = vceqq_u8(bytes, vdupq_n_u8('"'));
			const uint8x16_t slashes = vorrq_u8(vceqq_u8(bytes, vdupq_n_u8('/')),
			                                   vceqq_u8(bytes, vdupq_n_u8('\\')));
			if (vmaxvq_u8(vorrq_u8(vorrq_u8(controls, quotes), slashes)))
				break;
#endif
			it += 16;
		}
#endif
		// Skip ordinary bytes in groups without reading past the string.
		while (end - it >= 4)
		{
			const auto *bytes = reinterpret_cast<const unsigned char *>(it);
			if (escapeExtra[bytes[0]] | escapeExtra[bytes[1]] |
			    escapeExtra[bytes[2]] | escapeExtra[bytes[3]])
				break;
			it += 4;
		}
		if (it == end)
			break;
		const unsigned char c = *it;
		if (!escapeExtra[c])
			continue;

		ostr.append(start, it - start);
		start = it + 1;
		switch(*it)
		{
			case '"':
				ostr += "\\\"";
				break;
			case '\\':
				ostr += "\\\\";
				break;
			case '/':
				ostr += "\\/";
				break;
			case '\b':
				ostr += "\\b";
				break;
			case '\f':
				ostr += "\\f";
				break;
			case '\n':
				ostr += "\\n";
				break;
			case '\r':
				ostr += "\\r";
				break;
			case '\t':
				ostr += "\\t";
				break;
			default:
			{
				static const char hex[] = "0123456789abcdef";
				ostr += "\\u00";
				ostr.push_back(hex[c >> 4]);
				ostr.push_back(hex[c & 15]);
				break;
			}
		}
	}
	ostr.append(start, end - start);
	ostr.push_back('"');
}

void writeString(const string &s, string &out)
{
	writeEscapedString(s, out);
}

void writeString(const string &s, StringSize &out)
{
	const size_t start = out.bytes;
	writeEscapedString(s, out);
	if (out.bytes - start - 2 != s.size()) out.plainStrings = false;
}

void writeString(const string &s, VectorOutput &out)
{
	if (!out.plainStrings) return writeEscapedString(s, out);
	// The sizing pass already checked every byte.
	out.push_back('"');
	out.append(s.data(), s.size());
	out.push_back('"');
}

template<class Output>
void writeNum(const JsonValueNum &p, Output& ostr)
{
	if (std::isnan(p.value) || (!p.isInt && std::isinf(p.value)))
		ostr += "null";
	else if (p.isInt)
	{
		if (static_cast<uint64_t>(p.lvalue) < 10)
		{
			ostr.push_back(static_cast<char>('0' + p.lvalue));
			return;
		}
		char buf[21];
		char *end = buf + sizeof(buf);
		char *pos = end;
		uint64_t digits = static_cast<uint64_t>(p.lvalue);
		if (p.lvalue < 0)
			digits = 0 - digits;
		pos = prependDigits(pos, digits);
		if (p.lvalue < 0)
			*--pos = '-';
		ostr.append(pos, end - pos);
	}
	else
		writeDouble(p.value, ostr);
}


template<class Output>
void writeObj(const JsonValueObj &p, Output& ostr, bool withSpace, size_t prefix)
{
	ostr.push_back('{');
	if (withSpace) ostr.push_back(' ');
	unordered_map<string,JsonValuePtr>::const_iterator it(p.value.begin()), it_end(p.value.end());
	while (it != it_end)
	{
		writeString(it->first, ostr);
		ostr.push_back(':');
		if (withSpace) ostr.push_back(' ');
		writeNode(it->second, ostr, false, prefix);
		if(++it != it_end)
		{
			ostr.push_back(',');
			if (withSpace) ostr.push_back(' ');
		}
	}
	if (withSpace) ostr.push_back(' ');
	ostr.push_back('}');
}

// Estimate from the current payload. Escapes can still grow the result.
size_t stringArrayBytes(const JsonValueArray &array)
{
	if (array.value.size() < 32) return 0;
	size_t bytes = 1;
	for (const auto &item : array.value)
	{
		const JsonValue *node = item.get();
		if (!node || typeid(*node) != typeid(JsonValueString)) return 0;
		const size_t length = static_cast<const JsonValueString&>(*node).value.size();
		if (length > SIZE_MAX - 3 || bytes > SIZE_MAX - 3 - length) return 0;
		bytes += length + 3;
	}
	return bytes;
}

template<class Buffer>
void reserveStrings(const JsonValueArray &array, Buffer &out)
{
	if ((out.capacity() - out.size()) / 3 >= array.value.size()) return;
	const size_t bytes = stringArrayBytes(array);
	if (bytes > out.capacity() - out.size() && bytes <= out.max_size() - out.size())
		out.reserve(out.size() + bytes);
}

void reserveStrings(const JsonValueArray &, StringSize &) {}

void reserveStrings(const JsonValueArray &array, VectorOutput &out)
{
	reserveStrings(array, out.buf);
}

template<class Output>
void writeArray(const JsonValueArray &p, Output& ostr, bool withSpace, size_t prefix)
{
	reserveStrings(p, ostr);
	ostr.push_back('[');
	if (withSpace) ostr.push_back(' ');
	vector<JsonValuePtr>::const_iterator it(p.value.begin()), it_end(p.value.end());
	while (it != it_end)
	{
		writeNode(*it, ostr, false, prefix);
		if (++it != it_end)
		{
			ostr.push_back(',');
			if (withSpace) ostr.push_back(' ');
		}
	}
	if (withSpace) ostr.push_back(' ');
	ostr.push_back(']');
}

template<class Output>
void writeBoolean(const JsonValueBoolean &p, Output& ostr)
{
	if(p.value)
		ostr += "true";
	else
		ostr += "false";
}

template<class T>
const T &nodeAs(const JsonValuePtr &node)
{
	const JsonValue *raw = node.get();
	if (&typeid(*raw) == &typeid(T))
		return *static_cast<const T*>(raw);
	// The caller owns the node. Preserve the original checked conversion
	// and TC_AutoPtrNull_Exception for application-defined types.
	return *TC_AutoPtr<T>::dynamicCast(node);
}

template<class Output>
void writeNode(const JsonValuePtr & p, Output& ostr, bool withSpace, size_t prefix)
{
	if(!p)
	{
		ostr += "null";
		return;
	}
	switch(p->getType())
	{
		case eJsonTypeString :
			{
				const string &value = nodeAs<JsonValueString>(p).value;
				// A parent may already have appended delimiters to this node.
				// Only the original prefix belongs to the input, even for shared nodes.
				if (static_cast<const void*>(&value) == static_cast<const void*>(&ostr))
					writeString(value.substr(0, prefix), ostr);
				else
					writeString(value, ostr);
			}
			break;
		case eJsonTypeNum:
			writeNum(nodeAs<JsonValueNum>(p), ostr);
			break;
		case eJsonTypeObj:
			writeObj(nodeAs<JsonValueObj>(p), ostr, withSpace, prefix);
			break;
		case eJsonTypeArray:
		    writeArray(nodeAs<JsonValueArray>(p), ostr, withSpace, prefix);
			break;
		case eJsonTypeBoolean:
			writeBoolean(nodeAs<JsonValueBoolean>(p), ostr);
			break;
        case eJsonTypeNull:
            ostr += "null";
            break;
		default:
			assert(false);
	}
}


// Only exact built-in strings and flat arrays of them are guaranteed
// not to allocate or invoke application code after the exact reserve.
bool canReplaceInPlace(const JsonValue *node)
{
	if (!node) return false;
	if (typeid(*node) == typeid(JsonValueString)) return true;
	if (typeid(*node) != typeid(JsonValueArray)) return false;
	for (const auto &item : static_cast<const JsonValueArray *>(node)->value)
		if (!item || typeid(*item.get()) != typeid(JsonValueString)) return false;
	return true;
}

}

void TC_Json::writeValue(const JsonValuePtr &p, vector<char> &buf, bool withSpace)
{
	const size_t old = buf.size();
	if (old)
	{
		if ((buf.capacity() - old < old || old >= 65536) &&
		    canReplaceInPlace(p.get()))
		{
			StringSize size = {0, buf.max_size(), true};
			writeNode(p, size, withSpace);
			buf.reserve(size.bytes);
			buf.clear();
			VectorOutput out = {buf, size.plainStrings};
			writeNode(p, out, withSpace);
			return;
		}

		// A nearly full large buffer may be followed by a tiny document.
		// Avoid growing it just to preserve the old bytes during serialization.
		if (old >= 65536 && buf.capacity() - old < 4096)
		{
			vector<char> next;
			VectorOutput out = {next, false};
			writeNode(p, out, withSpace);
			if (next.capacity() <= buf.capacity())
				buf.assign(next.begin(), next.end());
			else
				buf.swap(next);
			return;
		}
	}

	// Reuse capacity and roll back any partial suffix.
	VectorOutput out = {buf, false};
	try
	{
		writeNode(p, out, withSpace);
	}
	catch (...)
	{
		buf.resize(old);
		throw;
	}
	if (old)
		buf.erase(buf.begin(), buf.begin() + old);
}

void TC_Json::writeValue(const JsonValuePtr &p, string &out, bool withSpace)
{
	writeNode(p, out, withSpace, out.size());
}

JsonValuePtr TC_Json::getValue(const string & str)
{
	beginDocument();
	BufferJsonReader reader;
	reader.setBuffer(str.c_str(),str.length());
	return getValue(reader);
}

JsonValuePtr TC_Json::getValue(const vector<char>& buf)
{
	beginDocument();
	BufferJsonReader reader;
	reader.setBuffer(buf);
	return getValue(reader);
}

namespace
{

const char *jsonTypeName(eJsonType type)
{
	switch (type)
	{
	case eJsonTypeString: return "string";
	case eJsonTypeNum: return "number";
	case eJsonTypeObj: return "object";
	case eJsonTypeArray: return "array";
	case eJsonTypeBoolean: return "boolean";
	case eJsonTypeNull: return "null";
	}
	return "unknown";
}

string jsonChildPath(const string &path, const string &key)
{
	return path.empty() ? key : path + "." + key;
}

bool splitJsonPath(const string &path, vector<string> &parts)
{
	if (path.empty())
	{
		return true;
	}

	size_t begin = 0;
	while (begin <= path.size())
	{
		const size_t dot = path.find('.', begin);
		const size_t end = dot == string::npos ? path.size() : dot;
		if (begin == end)
		{
			return false;
		}
		parts.push_back(path.substr(begin, end - begin));
		if (dot == string::npos)
		{
			break;
		}
		begin = dot + 1;
	}
	return true;
}

}

JsonNode::JsonNode()
{
}

JsonNode::JsonNode(const JsonValuePtr &value, const string &path)
	: _value(value), _path(path)
{
}

bool JsonNode::exists() const
{
	return _value.get() != NULL;
}

bool JsonNode::isNull() const
{
	return !_value.get() || _value->getType() == eJsonTypeNull;
}

bool JsonNode::isString() const
{
	return _value.get() && _value->getType() == eJsonTypeString;
}

bool JsonNode::isNumber() const
{
	return _value.get() && _value->getType() == eJsonTypeNum;
}

bool JsonNode::isBoolean() const
{
	return _value.get() && _value->getType() == eJsonTypeBoolean;
}

bool JsonNode::isObject() const
{
	return _value.get() && _value->getType() == eJsonTypeObj;
}

bool JsonNode::isArray() const
{
	return _value.get() && _value->getType() == eJsonTypeArray;
}

size_t JsonNode::size() const
{
	if (isObject())
	{
		return JsonValueObjPtr::dynamicCast(_value)->value.size();
	}
	if (isArray())
	{
		return JsonValueArrayPtr::dynamicCast(_value)->value.size();
	}
	return 0;
}

JsonNode JsonNode::child(const JsonValuePtr &value, const string &path) const
{
	return JsonNode(value, path);
}

JsonNode JsonNode::missing(const string &path) const
{
	return JsonNode(JsonValuePtr(), path);
}

JsonNode JsonNode::operator[](const string &key) const
{
	const string path = jsonChildPath(_path, key);
	if (!isObject())
	{
		return missing(path);
	}

	JsonValueObjPtr object = JsonValueObjPtr::dynamicCast(_value);
	unordered_map<string, JsonValuePtr>::const_iterator it = object->value.find(key);
	return it == object->value.end() ? missing(path) : child(it->second, path);
}

JsonNode JsonNode::operator[](size_t index) const
{
	const string path = jsonChildPath(_path, TC_Common::tostr(index));
	if (!isArray())
	{
		return missing(path);
	}

	JsonValueArrayPtr array = JsonValueArrayPtr::dynamicCast(_value);
	return index >= array->value.size() ? missing(path) : child(array->value[index], path);
}

JsonNode JsonNode::at(const string &key) const
{
	if (!_value.get())
	{
		throw TC_Json_Exception("json node does not exist at path: " + jsonChildPath(_path, key));
	}
	if (!isObject())
	{
		throwType("object");
	}

	JsonNode node = (*this)[key];
	if (!node.exists())
	{
		throw TC_Json_Exception("json node does not exist at path: " + node._path);
	}
	return node;
}

JsonNode JsonNode::at(size_t index) const
{
	if (!_value.get())
	{
		throw TC_Json_Exception("json node does not exist at path: " +
			jsonChildPath(_path, TC_Common::tostr(index)));
	}
	if (!isArray())
	{
		throwType("array");
	}

	JsonNode node = (*this)[index];
	if (!node.exists())
	{
		throw TC_Json_Exception("json node does not exist at path: " + node._path);
	}
	return node;
}

JsonNode JsonNode::atPath(const vector<string> &path) const
{
	return atPath(path, true);
}

JsonNode JsonNode::getPath(const vector<string> &path) const
{
	return atPath(path, false);
}

JsonNode JsonNode::atPath(const string &path) const
{
	vector<string> parts;
	if (!splitJsonPath(path, parts))
	{
		throw TC_Json_Exception("invalid empty component in JSON path: " + path);
	}
	return atPath(parts, true);
}

JsonNode JsonNode::getPath(const string &path) const
{
	vector<string> parts;
	if (!splitJsonPath(path, parts))
	{
		return JsonNode();
	}
	return atPath(parts, false);
}

JsonNode JsonNode::atPath(const vector<string> &path, bool strict) const
{
	JsonNode node = *this;
	for (vector<string>::const_iterator it = path.begin(); it != path.end(); ++it)
	{
		node = strict ? node.at(*it) : node[*it];
	}
	return node;
}

void JsonNode::throwType(const char *expected) const
{
	ostringstream out;
	out << "json node at path '" << (_path.empty() ? "<root>" : _path)
		<< "' is not a " << expected;
	if (_value.get())
	{
		out << " (actual type: " << jsonTypeName(_value->getType()) << ")";
	}
	else
	{
		out << " (value is missing)";
	}
	throw TC_Json_Exception(out.str());
}

string JsonNode::asString(const string &defaultValue) const
{
	if (!_value.get() || _value->getType() == eJsonTypeNull)
	{
		return defaultValue;
	}
	if (!isString())
	{
		throwType("string");
	}
	return JsonValueStringPtr::dynamicCast(_value)->value;
}

int64_t JsonNode::asInt64(int64_t defaultValue) const
{
	if (!_value.get() || _value->getType() == eJsonTypeNull)
	{
		return defaultValue;
	}
	if (!isNumber() || !JsonValueNumPtr::dynamicCast(_value)->isInt)
	{
		throwType("integer");
	}
	return JsonValueNumPtr::dynamicCast(_value)->lvalue;
}

double JsonNode::asDouble(double defaultValue) const
{
	if (!_value.get() || _value->getType() == eJsonTypeNull)
	{
		return defaultValue;
	}
	if (!isNumber())
	{
		throwType("number");
	}
	return JsonValueNumPtr::dynamicCast(_value)->value;
}

bool JsonNode::asBool(bool defaultValue) const
{
	if (!_value.get() || _value->getType() == eJsonTypeNull)
	{
		return defaultValue;
	}
	if (!isBoolean())
	{
		throwType("boolean");
	}
	return JsonValueBooleanPtr::dynamicCast(_value)->value;
}

string JsonNode::toJson(bool withSpace) const
{
	return TC_Json::writeValue(_value, withSpace);
}

JsonNode TC_Json::parse(const string &str)
{
	return JsonNode(getValue(str), string());
}

JsonNode TC_Json::parse(const vector<char> &buf)
{
	return JsonNode(getValue(buf), string());
}

JsonNode TC_Json::parseFile(const string &fileName)
{
	ifstream input(fileName.c_str(), ios::in | ios::binary);
	if (!input)
	{
		throw TC_Json_Exception("failed to open JSON file: " + fileName);
	}

	const string text((istreambuf_iterator<char>(input)), istreambuf_iterator<char>());
	return parse(text);
}

//json里面定义的空白字符
bool TC_Json::isspace(char c)
{
	if(c == ' ' || c == '\t' || c == '\r' || c == '\n')
		return true;
	return false;
}

// 两个json串合并
string TC_Json::mergeJson(const string& jsonLow, const string& jsonHigh)
{
	string ret;
	mergeJson(jsonLow, jsonHigh, ret);
	return ret;
}

void TC_Json::mergeJson(const string& jsonLow, const string& jsonHigh, string& jsonRet)
{
	JsonValuePtr p1 =TC_Json::getValue(jsonLow);
	JsonValuePtr p2 =TC_Json::getValue(jsonHigh);
	if (p1->getType() != eJsonTypeObj || p2->getType() != eJsonTypeObj)
	{
		throw TC_Json_Exception("Error: mergeing json string must be two json object string");
	}
	vector<string> path;
    mergeObj(p2, p1, path);
	jsonRet = TC_Json::writeValue(p1);
}

void TC_Json::mergeObj(JsonValuePtr from, JsonValuePtr to, vector<string>& path)
{
	if (from->getType() != eJsonTypeObj)
	{
		JsonValuePtr tmp = to;
		for (size_t i = 0; i < path.size() - 1; i++)
		{
			JsonValueObjPtr obj = JsonValueObjPtr::dynamicCast(tmp);
			if (obj->value.find(path[i]) == obj->value.end())
			{
				JsonValuePtr p = makeNode<JsonValueObj>();
				obj->value[path[i]] = p;
			}
			tmp = obj->value[path[i]];
		}
		JsonValueObjPtr::dynamicCast(tmp)->value[path[path.size()-1]] = from;
		path.pop_back();
	}
	else
	{
		JsonValueObjPtr fromObj = JsonValueObjPtr::dynamicCast(from);
		for (auto it = fromObj->value.begin(); it != fromObj->value.end(); it++)
		{
			path.push_back(it->first);
			mergeObj(it->second, to, path);
		}
	}
}

//////////////////////////////////////////////////////
void TC_JsonWriteOstream::writeValue(const JsonValuePtr & p, ostream& ostr, bool withSpace)
{
	if(!p)
	{
		ostr << "null";
		return;
	}
	switch(p->getType())
	{
		case eJsonTypeString :
			writeString(JsonValueStringPtr::dynamicCast(p), ostr);
			break;
		case eJsonTypeNum:
			writeNum(JsonValueNumPtr::dynamicCast(p), ostr);
			break;
		case eJsonTypeObj:
			writeObj(JsonValueObjPtr::dynamicCast(p), ostr, withSpace);
			break;
		case eJsonTypeArray:
			writeArray(JsonValueArrayPtr::dynamicCast(p), ostr, withSpace);
			break;
		case eJsonTypeBoolean:
			writeBoolean(JsonValueBooleanPtr::dynamicCast(p), ostr);
			break;
		default:
			assert(false);
	}
}

void TC_JsonWriteOstream::writeString(const JsonValueStringPtr & p, ostream& sReturn)
{
	writeString(p->value, sReturn);
}

void TC_JsonWriteOstream::writeString(const string & s, ostream& sReturn)
{
	sReturn << "\"";
	std::string::const_iterator it(s.begin()),
		itEnd(s.end());
	for (; it != itEnd; ++it)
	{
		switch(*it)
		{
			case '"':
				sReturn << "\\\"";
				break;
			case '\\':
				sReturn << "\\\\";
				break;
			case '/':
				sReturn <<"\\/";
				break;
			case '\b':
				sReturn << "\\b";
				break;
			case '\f':
				sReturn << "\\f";
				break;
			case '\n':
				sReturn << "\\n";
				break;
			case '\r':
				sReturn << "\\r";
				break;
			case '\t':
				sReturn << "\\t";
				break;
			default:
			{
				if((unsigned char)(*it)<0x20)
				{
					char buf[16];
					snprintf(buf,sizeof(buf),"\\u%04x",(unsigned char)*it);
					sReturn << string(buf,6);
				}
				else
				{
					sReturn << *it;
				}
				break;
			}
		}
	}
	sReturn << "\"";
}


void TC_JsonWriteOstream::writeNum(const JsonValueNumPtr & p, ostream& ostr)
{
	if (!p->isInt)
	{
		ostr << TC_Common::tostr(p->value);
	}
	else
	{
		ostr << (int64_t)p->lvalue;
	}
}


void TC_JsonWriteOstream::writeObj(const JsonValueObjPtr & p, ostream& ostr, bool withSpace)
{
	ostr << "{" << (withSpace ? " " : "");
	unordered_map<string,JsonValuePtr>::const_iterator it(p->value.begin()), it_end(p->value.end());
	while (it != it_end)
	{
		writeString(it->first, ostr);
		ostr << ":" << (withSpace ? " " : "");
		writeValue(it->second, ostr);
		if(++it != it_end)
		{
		    ostr << "," << (withSpace ? " " : "");
		}
	}
	ostr << (withSpace ? " " : "") << "}";
}

void TC_JsonWriteOstream::writeArray(const JsonValueArrayPtr & p, ostream& ostr, bool withSpace)
{
    ostr << "[" << (withSpace ? " " : "");
	vector<JsonValuePtr>::const_iterator it(p->value.begin()), it_end(p->value.end());
	while (it != it_end)
	{
		writeValue(*it, ostr);
		if (++it != it_end)
		{
		    ostr << "," << (withSpace ? " " : "");
		}
	}
	ostr << (withSpace ? " " : "") << "]";
}

void TC_JsonWriteOstream::writeBoolean(const JsonValueBooleanPtr & p, ostream& ostr)
{
	if(p->value)
		ostr << "true";
	else
		ostr << "false";
}

}


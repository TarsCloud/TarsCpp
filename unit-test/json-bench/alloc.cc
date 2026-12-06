// Single-threaded allocation probe, kept separate from the timing benchmark.
#include "util/tc_json.h"
#include <cstdlib>
#include <iostream>
#include <new>

static size_t allocations;
static unsigned failLargeAllocation;
static size_t largeAllocations;
static size_t rejectAt;

void *operator new(size_t bytes)
{
    if (rejectAt && bytes >= rejectAt) throw std::bad_alloc();
    if (bytes >= 65536) ++largeAllocations;
    if (bytes >= 65536 && failLargeAllocation && --failLargeAllocation == 0)
        throw std::bad_alloc();
    void *p = std::malloc(bytes ? bytes : 1);
    if (!p)
        throw std::bad_alloc();
    ++allocations;
    return p;
}

void operator delete(void *p) noexcept { std::free(p); }
#if defined(__cpp_sized_deallocation)
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
#endif

void run(const char *name, const std::string &item)
{
    std::string input = "[";
    for (int i = 0; i < 1000; ++i)
        input += item + ",";
    input.back() = ']';
    allocations = 0;
    tars::TC_Json::getValue(input);
    const size_t first = allocations;
    allocations = 0;
    auto root = tars::TC_Json::getValue(input);
    const size_t parse = allocations;
    std::vector<char> buf;
    tars::TC_Json::writeValue(root, buf);
    allocations = 0;
    tars::TC_Json::writeValue(root, buf);
    const size_t write = allocations;
    allocations = 0;
    tars::TC_Json::writeValue(root, buf);
    const size_t steady = allocations;
    std::cout << name << " allocations: initial=" << first << ", warm=" << parse
              << ", reused vector=" << write << ", steady vector=" << steady << '\n';
}

// Fail the initial allocation or a later growth after partial serialization.
bool rollback(size_t oldSize, unsigned failAt)
{
    tars::JsonValueArrayPtr node = new tars::JsonValueArray;
    // Exercise vector allocation directly. A shared standard library can
    // allocate string storage outside the executable's operator new.
    for (int i = 0; i < 32; ++i)
        node->value.push_back(new tars::JsonValueString(std::string(4096, '\n')));
    // A mixed array can fail after writing a partial suffix.
    node->value.push_back(new tars::JsonValueNull);
    std::vector<char> output(oldSize, '!');
    output.front() = 0;
    const std::vector<char> original = output;
    bool failed = false;
    failLargeAllocation = failAt;
    try { tars::TC_Json::writeValue(node, output); }
    catch (const std::bad_alloc &) { failed = true; }
    failLargeAllocation = 0;
    if (!failed || output != original)
        std::cerr << "rollback failed, old size " << oldSize << ", allocation " << failAt << '\n';
    return failed && output == original;
}

bool changingSizes()
{
    using namespace tars;
    std::vector<char> out(8 * 1024 * 1024, 'x');
    failLargeAllocation = 1;
    TC_Json::writeValue(JsonValuePtr(), out);
    failLargeAllocation = 0;
    if (std::string(out.begin(), out.end()) != "null") return false;

    JsonValueStringPtr text = new JsonValueString(std::string(260000, 'a'));
    TC_Json::writeValue(text, out);
    text->value += 'b';
    largeAllocations = 0;
    TC_Json::writeValue(text, out);
    if (largeAllocations != 0 || out.size() != text->value.size() + 2) return false;

    tars::JsonValueArrayPtr array = new tars::JsonValueArray;
    for (int i = 0; i < 1000; ++i)
        array->value.push_back(new tars::JsonValueString(std::string(256, 'a')));
    tars::TC_Json::writeValue(array, out);
    tars::JsonValueStringPtr::dynamicCast(array->value.back())->value += 'b';
    largeAllocations = 0;
    tars::TC_Json::writeValue(array, out);
    if (largeAllocations != 0 || out.size() != 259002) return false;

    array->value.front() = new JsonValueString("x");
    out.resize(300000);
    largeAllocations = 0;
    rejectAt = 500000;
    TC_Json::writeValue(array, out);
    rejectAt = 0;
    if (largeAllocations != 0 || out.size() != 258747) return false;

    text->value.assign(65536, '\0');
    TC_Json::writeValue(text, out);
    largeAllocations = 0;
    TC_Json::writeValue(text, out);
    if (largeAllocations != 0 || out.size() != 393218) return false;

    // Force a tight buffer. Failure of the exact reserve must leave the
    // original bytes intact even after part of the replacement was written.
    std::vector<char>(out).swap(out);
    const std::vector<char> original = out;
    text->value.assign(100000, '\0');
    failLargeAllocation = 1;
    bool failed = false;
    try { TC_Json::writeValue(text, out); }
    catch (const std::bad_alloc &) { failed = true; }
    failLargeAllocation = 0;
    return failed && out == original;
}

std::string repeated(const char *item, int count)
{
    std::string s = "[";
    while (count--) { s += item; s += ','; }
    s.back() = ']';
    return s;
}

bool grouped()
{
    std::string input = repeated("1", 6000);
    input.back() = ',';
    input += repeated("\"abc\"", 6000).substr(1);
    for (int i = 0; i < 5; ++i) tars::TC_Json::getValue(input);
    allocations = 0;
    tars::TC_Json::getValue(input);
    const size_t count = allocations;
    std::cout << "grouped allocations " << count << '\n';
    // This bound includes libstdc++ vector growth and depends on node sizes
    // and destruction order. Other configurations still report the count.
#if defined(TARS_JSON_EXPECT_CACHE) && (!defined(TARS_JSON_CACHE_KIB) || TARS_JSON_CACHE_KIB == 384) && defined(__GLIBCXX__) && defined(__x86_64__) && !defined(_GLIBCXX_DEBUG) && _GLIBCXX_USE_CXX11_ABI
    return count < 3000;
#else
    return true;
#endif
}

bool switching()
{
    const std::string numbers = repeated("1", 16000);
    const std::string strings = repeated("\"abc\"", 4000);
    tars::TC_Json::getValue(numbers);
    for (int i = 0; i < 16; ++i) tars::TC_Json::getValue(strings);
    allocations = 0;
    tars::TC_Json::getValue(strings);
    std::cout << "string allocations after numeric load " << allocations << '\n';
    // MSVC debug iterators can allocate a proxy for each std::string.
#if defined(TARS_JSON_EXPECT_CACHE) && (!defined(TARS_JSON_CACHE_KIB) || TARS_JSON_CACHE_KIB >= 384) && (!defined(_ITERATOR_DEBUG_LEVEL) || _ITERATOR_DEBUG_LEVEL == 0)
    return allocations < 100;
#else
    return true;
#endif
}

bool alternating()
{
    const std::string numbers = repeated("123", 10000);
    const std::string strings = repeated("\"abc\"", 6000);
    auto pair = [&] {
        tars::TC_Json::getValue(numbers);
        tars::TC_Json::getValue(strings);
    };
    for (int i = 0; i < 8; ++i) pair();
    allocations = 0;
    for (int i = 0; i < 4; ++i) pair();
    const size_t count = allocations;
    std::cout << "allocations per alternating pair " << count / 4.0 << '\n';
    // On this ABI the 384 KiB cache holds only part of the two documents.
    // Leave room for vector growth but catch eviction of every other type.
#if defined(TARS_JSON_EXPECT_CACHE) && (!defined(TARS_JSON_CACHE_KIB) || TARS_JSON_CACHE_KIB == 384) && defined(__GLIBCXX__) && defined(__x86_64__) && !defined(_GLIBCXX_DEBUG) && _GLIBCXX_USE_CXX11_ABI
    return count < 4 * 10000;
#else
    return true;
#endif
}

bool mixedReuse()
{
    using namespace tars;
    std::string input = "{";
    for (int i = 0; i < 2000; ++i)
        input += "\"" + std::to_string(i) + R"(":{"id":123,"name":"alice","active":true},)";
    input.back() = '}';
    auto root = TC_Json::getValue(input);
    const std::string expected = TC_Json::writeValue(root);
    std::vector<char> out(expected.size(), '!');
    for (int i = 0; i < 4; ++i) TC_Json::writeValue(root, out);
    largeAllocations = 0;
    for (int i = 0; i < 8; ++i) TC_Json::writeValue(root, out);
    if (largeAllocations || std::string(out.begin(), out.end()) != expected) return false;

    // A small mixed object following a large result must not reserve the old size.
    auto tiny = TC_Json::getValue(std::string(R"({"items":[1,true,null]})"));
    out.assign(8 * 1024 * 1024, 'x');
    out.resize(out.capacity());
    largeAllocations = 0;
    TC_Json::writeValue(tiny, out);
    return !largeAllocations && std::string(out.begin(), out.end()) == R"({"items":[1,true,null]})";
}

bool arrayReserveFailure()
{
    using namespace tars;
    JsonValueArrayPtr array = new JsonValueArray;
    JsonValueStringPtr text = new JsonValueString(std::string(32768, '\0'));
    array->value.push_back(text);
    array->value.push_back(text);
    std::vector<char> out(65536, '!');
    out.front() = 0;
    const auto original = out;
    failLargeAllocation = 1;
    bool failed = false;
    try { TC_Json::writeValue(array, out, true); }
    catch (const std::bad_alloc &) { failed = true; }
    failLargeAllocation = 0;
    if (!failed || out != original) return false;
    TC_Json::writeValue(array, out, true);
    return std::string(out.begin(), out.end()) == TC_Json::writeValue(array, true);
}

int main(int argc, char **argv)
{
    if (argc > 1 && std::string(argv[1]) == "alternating") return alternating() ? 0 : 1;
    if (argc > 1 && std::string(argv[1]) == "mixedReuse") return mixedReuse() ? 0 : 1;
    if (argc > 1 && std::string(argv[1]) == "arrayReserveFailure") return arrayReserveFailure() ? 0 : 1;
    if (argc > 1 && std::string(argv[1]) == "grouped") return grouped() ? 0 : 1;
    if (argc > 1 && std::string(argv[1]) == "switch") return switching() ? 0 : 1;
    if (argc > 1 && std::string(argv[1]) == "sizes") return changingSizes() ? 0 : 1;
    if (argc > 1 && std::string(argv[1]) == "rollback")
        return rollback(3, 1) && rollback(65536, 1) && rollback(65536, 2) ? 0 : 1;
    if (argc == 1 || std::string(argv[1]) == "nested")
        run("nested", "[1,2,3,4,5,6,7,8]");
    else if (std::string(argv[1]) == "records")
        run("records", R"({"id":123,"name":"alice","active":true,"score":12.75,"tags":["a","b"],"extra":null})");
    else
        run("mixed", R"({"id":123,"name":"alice","active":true})");
}

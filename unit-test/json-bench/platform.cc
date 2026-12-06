#include "util/tc_json.h"
#include "util/tc_common.h"
#include <cfenv>
#include <clocale>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <thread>

using namespace tars;

// Declared after the public header, as in a client with a custom arena.
struct Arena
{
    alignas(JsonValueString) unsigned char storage[sizeof(JsonValueString)];
    bool released = false;
};

void *operator new(size_t size, Arena &arena)
{
    if (size > sizeof(arena.storage)) throw std::bad_alloc();
    return arena.storage;
}

void operator delete(void *, Arena &arena) noexcept { arena.released = true; }

namespace
{
void check(bool ok, const char *message)
{
    if (!ok)
        throw std::runtime_error(message);
}

void expect(const JsonValuePtr &node, const string &expected)
{
    string out = "prefix";
    TC_Json::writeValue(node, out);
    check(out == "prefix" + expected, "string output mismatch");
    vector<char> buf(100, 'x');
    TC_Json::writeValue(node, buf);
    check(string(buf.begin(), buf.end()) == expected, "vector output mismatch");
}

void number(double value)
{
    JsonValueNumPtr n = new JsonValueNum();
    n->value = value;
    expect(n, std::isfinite(value) ? TC_Common::tostr(value) : "null");
}

void numbers()
{
    for (double x : {0.0, -0.0, 0.0000005, -0.0000005, 0.0078125, 0.0234375,
                     1.2345675, 9.9999995, 499999999.9999995, 5e8})
    {
        number(x);
        number(std::nextafter(x, -1e10));
        number(std::nextafter(x, 1e10));
    }
    number((std::numeric_limits<double>::max)());
    number(std::numeric_limits<double>::infinity());
    number(std::numeric_limits<double>::quiet_NaN());
    std::mt19937 rng(42);
    for (int i = 1; i <= 5000; ++i)
        number((double(rng()) - 2147483648.0) / i);

#if defined(FE_DOWNWARD)
    const int saved = std::fegetround();
    if (saved != -1 && std::fesetround(FE_DOWNWARD) == 0)
    {
        number(-1.23456789);
        check(std::fesetround(saved) == 0, "cannot restore rounding mode");
    }
#endif
    const string original = std::setlocale(LC_NUMERIC, nullptr);
    bool tested = false;
    for (const char *name : {"de_DE.UTF-8", "de_DE", "German_Germany.1252", "fr_FR.UTF-8"})
    {
        if (std::setlocale(LC_NUMERIC, name) && std::localeconv()->decimal_point[0] == ',')
        {
            number(1.25);
            number(-0.0);
            tested = true;
            break;
        }
    }
    check(std::setlocale(LC_NUMERIC, original.c_str()) != nullptr, "cannot restore locale");
    std::cout << "decimal comma locale: " << (tested ? "passed" : "unavailable") << '\n';
}

void escapes()
{
    const string hex = "0123456789abcdef";
    for (int offset = 0; offset <= 65; ++offset)
    {
        for (int c = 0; c < 256; ++c)
        {
            const string left(offset, 'a'), right(33, 'z');
            string encoded(1, char(c));
            switch (c)
            {
            case '"': case '/': case '\\': encoded.insert(0, "\\"); break;
            case '\b': encoded = "\\b"; break;
            case '\f': encoded = "\\f"; break;
            case '\n': encoded = "\\n"; break;
            case '\r': encoded = "\\r"; break;
            case '\t': encoded = "\\t"; break;
            default:
                if (c < 32)
                    encoded = string("\\u00") + hex[c / 16] + hex[c % 16];
            }
            const string raw = left + char(c) + right;
            const string quoted = "\"" + left + encoded + right + "\"";
            expect(JsonValuePtr(new JsonValueString(raw)), quoted);
            check(JsonValueStringPtr::dynamicCast(TC_Json::getValue(quoted))->value == raw,
                  "byte round trip mismatch");
        }
    }
}

void arrayComparisons()
{
    auto array = JsonValueArrayPtr::dynamicCast(TC_Json::getValue("[1.25,true]"));
    check(array->find(eJsonTypeNum, "1.2500005") == array->value.begin(),
          "numeric lookup within default tolerance failed");
    check(array->find(eJsonTypeNum, "1.250002") == array->value.end(),
          "numeric lookup exceeded default tolerance");
    check(array->find(eJsonTypeBoolean, "TrUe") == array->value.begin() + 1,
          "case-insensitive boolean lookup failed");
}

void readBoundaries()
{
    for (size_t offset = 0; offset <= 65; ++offset)
    {
        const string prefix(offset, 'p');
        const string raw = prefix + R"(\u4e2d\"\\\u0000)" + "尾";
        const string expected = prefix + "中\"\\" + char(0) + "尾";
        const string input = "{\"" + raw + "\":[\"" + raw + "\",true]}";
        const vector<char> bytes(input.begin(), input.end());
        auto obj = JsonValueObjPtr::dynamicCast(TC_Json::getValue(bytes));
        auto array = JsonValueArrayPtr::dynamicCast(obj->value.at(expected));
        check(array->value.size() == 2, "cursor lost after escaped string");
        check(JsonValueStringPtr::dynamicCast(array->value[0])->value == expected,
              "escaped string decoded incorrectly");

        // Give the parser exactly the available bytes, without a sentinel.
        const string quoted = "\"" + raw + "\"";
        for (size_t n = 1; n < quoted.size(); ++n)
        {
            const vector<char> truncated(quoted.begin(), quoted.begin() + n);
            bool rejected = false;
            try { TC_Json::getValue(truncated); }
            catch (const TC_Json_Exception &e)
            {
                rejected = string(e.what()).find("over " + std::to_string(n) + ".") != string::npos;
            }
            check(rejected, "truncated string accepted or wrong error offset");
        }
    }
}

struct Throwing : JsonValueString
{
    Throwing() { throw std::runtime_error("constructor"); }
};

struct InvalidNode : JsonValue
{
    eJsonType getType() override { return eJsonTypeString; }
};

struct ClientString : JsonValueString
{
    explicit ClientString(bool &flag) : destroyed(flag) {}
    ~ClientString() override { destroyed = true; }
    bool &destroyed;
};

void compatibility()
{
    Arena arena;
    auto *local = new (arena) JsonValueString("local");
    check(local->value == "local", "custom placement");
    local->~JsonValueString();
    try { new (arena) Throwing; }
    catch (const std::runtime_error &) {}
    check(arena.released, "placement cleanup skipped");

    auto array = JsonValueArrayPtr::dynamicCast(TC_Json::getValue("[1,2]"));
    array->value.push_back(new JsonValueString(string(512, 'x')));
    array->value.push_back(new InvalidNode);
    const vector<char> original = {'a', 0, 'b'};
    vector<char> output = original;
    bool rejected = false;
    try { TC_Json::writeValue(array, output); }
    catch (const TC_AutoPtrNull_Exception &) { rejected = true; }
    check(rejected && output == original, "exception type or vector rollback");
    array->value.pop_back();
    array->value.pop_back();
    TC_Json::writeValue(array, output);
    check(string(output.begin(), output.end()) == "[1,2]", "vector replacement");

    bool destroyed = false;
    { JsonValuePtr client = new ClientString(destroyed); expect(client, "\"\""); }
    check(destroyed, "client destructor skipped");
    JsonValuePtr root = TC_Json::getValue("null");
    const JsonValue *raw = root.get();
    check(typeid(*raw) == typeid(JsonValueNull), "public dynamic type changed");
    TC_AutoPtr<TC_HandleBase> base = std::move(root);
    base = nullptr;
#if defined(__cpp_aligned_new)
    struct alignas(64) Aligned : JsonValueString {};
    JsonValuePtr aligned = new Aligned;
    check(reinterpret_cast<uintptr_t>(aligned.get()) % 64 == 0, "client alignment");
#endif
}

void overwriteRollback()
{
    const auto array = JsonValueArrayPtr::dynamicCast(TC_Json::getValue("[1]"));
    array->value.push_back(new JsonValueString(string(90000, 'x') + "\n"));
    const string expected = TC_Json::writeValue(array, true);
    for (size_t n : {size_t(0), size_t(65535), size_t(65536), size_t(65537), size_t(200000)})
    {
        vector<char> buf(n, 'a');
        if (n) buf[n / 2] = 0;
        const vector<char> old = buf;
        array->value.push_back(new InvalidNode);
        bool rejected = false;
        try { TC_Json::writeValue(array, buf, true); }
        catch (const TC_AutoPtrNull_Exception &) { rejected = true; }
        check(rejected && buf == old, "large overwrite rollback");
        array->value.pop_back();
        TC_Json::writeValue(array, buf, true);
        check(string(buf.begin(), buf.end()) == expected, "large overwrite");
        const size_t capacity = buf.capacity();
        TC_Json::writeValue(JsonValuePtr(), buf);
        check(string(buf.begin(), buf.end()) == "null" && buf.capacity() >= capacity,
              "shrinking overwrite lost capacity");
        TC_Json::writeValue(array, buf, true);
        check(string(buf.begin(), buf.end()) == expected, "regrowing overwrite");
    }
}

void replacementBoundaries()
{
    vector<char> buf;
    for (size_t n : {253, 254, 255, 256, 65533, 65534, 65535, 1100000})
    {
        buf.resize(90000);
        JsonValuePtr value = new JsonValueString(string(n, 'x'));
        TC_Json::writeValue(value, buf);
        check(string(buf.begin(), buf.end()) == TC_Json::writeValue(value), "replacement boundary");
    }
}

void changingLoad()
{
    vector<std::thread> workers;
    vector<int> passed(4);
    for (size_t id = 0; id < passed.size(); ++id)
        workers.emplace_back([&, id] {
            string numbers = "[", strings = "[";
            for (int i = 0; i < 12000; ++i) numbers += "1,";
            for (int i = 0; i < 4000; ++i) strings += "\"abc\",";
            numbers.back() = strings.back() = ']';
            const string grouped = numbers.substr(0, numbers.size() - 1) + "," + strings.substr(1);
            const vector<char> bytes(grouped.begin(), grouped.end());
            vector<char> out(100000, '!');
            for (int i = 0; i < 8; ++i)
            {
                TC_Json::writeValue(TC_Json::getValue(bytes), out);
                if (string(out.begin(), out.end()) != grouped) return;
                const string &input = (id + i) % 2 ? numbers : strings;
                TC_Json::writeValue(TC_Json::getValue(input), out);
                if (string(out.begin(), out.end()) != input) return;
            }
            passed[id] = 1;
        });
    for (auto &worker : workers) worker.join();
    for (int ok : passed) check(ok != 0, "changing thread load");
}

void concurrentHandoff()
{
    const string input = R"([{"a":[1,true,null,"text"]}])";
    vector<JsonValuePtr> trees(4);
    vector<std::thread> workers;
    for (size_t i = 0; i < trees.size(); ++i)
        workers.emplace_back([&, i] {
            for (int j = 0; j < 100; ++j)
                trees[i] = TC_Json::getValue(input);
        });
    for (auto &worker : workers) worker.join();
    workers.clear();
    vector<int> passed(trees.size());
    for (size_t i = 0; i < trees.size(); ++i)
        workers.emplace_back([&, i] {
            TC_Json::getValue("null");
            vector<char> out;
            TC_Json::writeValue(trees[i], out);
            trees[i] = nullptr;
            if (string(out.begin(), out.end()) != input) return;
            for (int j = 0; j < 100; ++j)
            {
                TC_Json::writeValue(TC_Json::getValue(input), out);
                if (string(out.begin(), out.end()) != input) return;
            }
            passed[i] = 1;
        });
    for (auto &worker : workers) worker.join();
    for (int ok : passed) check(ok != 0, "cross-thread reuse");
}

void ownership()
{
    JsonValueStringPtr original = new JsonValueString("moved");
    JsonValuePtr moved(std::move(original));
    check(!original && moved->getRef() == 1, "converting move lost ownership");
    JsonValuePtr node;
    std::thread producer([&] {
        auto array = JsonValueArrayPtr::dynamicCast(TC_Json::getValue(R"([{"x":"中文"},null])"));
        node = std::move(array->value.front());
    });
    producer.join();
    expect(node, R"({"x":"中文"})");
    node = new (std::nothrow) JsonValueString("client");
    expect(node, "\"client\"");
    bool threw = false;
    try { delete new (std::nothrow) Throwing; }
    catch (const std::runtime_error &) { threw = true; }
    check(threw, "constructor exception lost");
    expect(TC_Json::getValue(R"({"a":1,"\u0061":2})"), R"({"a":2})");
    bool rejected = false;
    try { TC_Json::getValue("[1,"); }
    catch (const TC_Json_Exception &) { rejected = true; }
    check(rejected, "malformed input accepted");
}
}

int main()
{
    try
    {
        numbers();
        escapes();
        readBoundaries();
        arrayComparisons();
        ownership();
        compatibility();
        overwriteRollback();
        replacementBoundaries();
        changingLoad();
        concurrentHandoff();
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}

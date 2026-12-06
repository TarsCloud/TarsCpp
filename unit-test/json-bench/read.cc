// Parse only. Input construction and output verification stay outside timing.
#include "util/tc_json.h"
#include <chrono>
#include <functional>
#include <iostream>
#include <stdexcept>

using namespace tars;

void measure(const string &name, const string &item, size_t count = 1000)
{
    string input = "[";
    for (size_t i = 0; i < count; ++i)
        input += item + ",";
    input.back() = ']';
    const vector<char> bytes(input.begin(), input.end());
    const auto canonical = TC_Json::writeValue(TC_Json::getValue(bytes));
    if (canonical != input)
        throw std::runtime_error("round trip failed for " + name);

    const int iterations = 40;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < iterations; ++i)
        TC_Json::getValue(bytes);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    std::cout << name << ' ' << std::hash<string>()(canonical) << ' '
              << std::chrono::duration<double, std::micro>(elapsed).count() / iterations << '\n';
}

int main()
{
    measure("short", "\"alice\"");
    measure("boundary", "\"" + string(16, 'x') + "\"");
    measure("plain256", "\"" + string(256, 'x') + "\"");
    measure("plain4096", "\"" + string(4096, 'x') + "\"", 64);
    string utf8;
    for (int i = 0; i < 64; ++i)
        utf8 += "中文";
    measure("utf8", "\"" + utf8 + "\"");
    measure("sparse", "\"" + string(127, 'x') + "\\n" + string(127, 'y') + "\"");
    measure("dense", R"("a\nb\t\/\u0001\"中文\\")");
    measure("longkey", "{\"" + string(256, 'k') + "\":true}");
    measure("object", R"({"name":"alice"})");
}

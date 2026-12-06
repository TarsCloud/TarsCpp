#include "util/tc_json.h"
#include <ctime>
#include <chrono>
#include <algorithm>
#include <vector>
#include <iostream>
#include <functional>
#include <stdexcept>

using namespace tars;

template<class F>
double measure(F fn)
{
    fn();
#ifdef TARS_JSON_WALL_CLOCK
    std::vector<double> samples;
    for (int round = 0; round < 7; ++round)
    {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 30; ++i)
            fn();
        const auto elapsed = std::chrono::steady_clock::now() - start;
        samples.push_back(std::chrono::duration<double, std::micro>(elapsed).count() / 30);
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
#else
    const auto start = std::clock();
    for (int i = 0; i < 100; ++i)
        fn();
    return 1e6 * (std::clock() - start) / CLOCKS_PER_SEC / 100;
#endif
}

void run(const std::string &name, const std::string &item)
{
    std::string input = "[";
    for (int i = 0; i < 1000; ++i)
        input += item + ",";
    input.back() = ']';
    const auto root = TC_Json::getValue(input);
    const auto output = TC_Json::writeValue(root);
    const double parse = measure([&]{ TC_Json::getValue(input); });
    const double write = measure([&]{ TC_Json::writeValue(root); });
    std::vector<char> buf;
    const double vec = measure([&]{ TC_Json::writeValue(root, buf); });
    if (std::string(buf.begin(), buf.end()) != output)
        throw std::runtime_error("vector output mismatch");
    std::cout << name << ' ' << std::hash<std::string>()(output)
              << ' ' << parse << ' ' << write << ' ' << vec << '\n';
}

int main(int argc, char **argv)
{
#ifdef TARS_JSON_WALL_CLOCK
#ifdef TARS_JSON_PORTABLE
    std::cout << "portable";
#else
    std::cout << "native";
#endif
    std::cout << " | case hash parse_us string_us vector_us\n";
#endif
    const auto selected = [&](const char *name, const std::string &item) {
        if (argc == 1 || name == std::string(argv[1]))
            run(name, item);
    };
    selected("int", "123456789");
    selected("double", "123.456");
    selected("rounding", "1.2345675");
    selected("nested", "[1,2,3,4,5,6,7,8]");
    selected("mixed", R"({"id":123,"name":"alice","active":true})");
    selected("records", R"({"id":123,"name":"alice","active":true,"score":12.75,"tags":["a","b"],"extra":null})");
    selected("keys", R"({"long_field_name_0001":null,"long_field_name_0002":null})");
    selected("plain", "\"" + std::string(256, 'a') + "\"");
    selected("escaped", R"("a\nb\t\/\u0001\"中文\\")");
}

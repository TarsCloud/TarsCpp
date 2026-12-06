#include "util/tc_json.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace tars;

namespace {
template<class F> double median(F run)
{
    std::vector<double> times;
    for (int i = 0; i < 7; ++i)
    {
        const auto start = std::chrono::steady_clock::now();
        run();
        times.push_back(std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - start).count());
    }
    std::sort(times.begin(), times.end());
    return times[3];
}

void strings(bool uniform)
{
    JsonValueArrayPtr array = new JsonValueArray;
    for (int i = 0; i < 4096; ++i)
        array->value.push_back(new JsonValueString(std::string(uniform || !i ? 64 : 2, 'a')));
    const std::string expected = TC_Json::writeValue(array);
    std::string out = expected;
    const double elapsed = median([&] {
        for (int i = 0; i < 100; ++i)
        {
            out.clear();
            TC_Json::writeValue(array, out);
        }
    });
    if (uniform)
    {
        std::vector<char> bytes;
        const double clearTime = median([&] {
            for (int i = 0; i < 100; ++i)
            {
                bytes.clear();
                TC_Json::writeValue(array, bytes);
            }
        });
        if (std::string(bytes.begin(), bytes.end()) != expected)
            throw std::runtime_error("cleared vector mismatch");
        std::cout << "cleared_vector_us " << clearTime / 100 << '\n';
    }
    if (out != expected) throw std::runtime_error("reused string mismatch");
    std::cout << (uniform ? "uniform" : "skewed") << "_reuse_us " << elapsed / 100 << '\n';
}

void switched(int workers)
{
    string numbers = "[", strings = "[";
    for (int i = 0; i < 16000; ++i) numbers += "1,";
    for (int i = 0; i < 4000; ++i) strings += "\"abc\",";
    numbers.back() = strings.back() = ']';
    const double elapsed = median([&] {
        std::vector<std::thread> threads;
        for (int i = 0; i < workers; ++i)
            threads.emplace_back([&] {
                TC_Json::getValue(numbers);
                for (int j = 0; j < 64; ++j)
                    TC_Json::getValue(strings);
                if (TC_Json::writeValue(TC_Json::getValue(strings)) != strings)
                    throw std::runtime_error("changed load mismatch");
            });
        for (auto &worker : threads) worker.join();
    });
    std::cout << workers << "_threads_switch_us_per_batch " << elapsed / workers << '\n';
}

void parallel(int workers)
{
    std::string input = "[";
    for (int i = 0; i < 1000; ++i)
        input += R"({"id":123,"name":"alice","active":true},)";
    input.back() = ']';
    const std::string expected = TC_Json::writeValue(TC_Json::getValue(input));
    const double elapsed = median([&] {
        std::vector<std::thread> threads;
        for (int i = 0; i < workers; ++i)
            threads.emplace_back([&] {
                for (int j = 0; j < 32; ++j)
                    if (TC_Json::writeValue(TC_Json::getValue(input)) != expected)
                        throw std::runtime_error("parallel round trip mismatch");
            });
        for (auto &thread : threads) thread.join();
    });
    std::cout << workers << "_threads_docs_per_sec " << workers * 32e6 / elapsed << '\n';
}
}

int main()
{
    std::string grouped = "[";
    for (int i = 0; i < 6000; ++i) grouped += "1,";
    for (int i = 0; i < 6000; ++i) grouped += "\"abc\",";
    grouped.back() = ']';
    if (TC_Json::writeValue(TC_Json::getValue(grouped)) != grouped)
        throw std::runtime_error("grouped mismatch");
    const double elapsed = median([&] {
        for (int i = 0; i < 32; ++i) TC_Json::getValue(grouped);
    });
    std::cout << "grouped_us " << elapsed / 32 << '\n';
    strings(false);
    strings(true);
    parallel(1);
    parallel(4);
    switched(1);
    switched(4);
}

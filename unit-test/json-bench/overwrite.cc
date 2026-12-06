// Alternate different payloads so repeated writes cannot skip identical bytes.
#include "util/tc_json.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>

using namespace tars;

namespace {
void run(const char *name, const string &a, const string &b, bool clear = false)
{
    const JsonValuePtr nodes[] = {TC_Json::getValue(a), TC_Json::getValue(b)};
    const string expected[] = {TC_Json::writeValue(nodes[0]), TC_Json::writeValue(nodes[1])};
    vector<char> buf(1, '!');
    for (int i = 0; i < 4; ++i)
    {
        TC_Json::writeValue(nodes[i % 2], buf);
        if (string(buf.begin(), buf.end()) != expected[i % 2])
            throw std::runtime_error(name);
    }
    const int count = expected[0].size() < 1024 ? 20000 : 100;
    vector<double> times;
    for (int round = 0; round < 9; ++round)
    {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < count; ++i)
        {
            if (clear) buf.clear();
            TC_Json::writeValue(nodes[i % 2], buf);
        }
        times.push_back(std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - start).count() / count);
    }
    std::sort(times.begin(), times.end());
    std::cout << name << ' ' << times[times.size()/2] << '\n';
}

string makeArray(size_t n, const string &item)
{
    string input = "[";
    for (size_t i = 0; i < n; ++i) input += item + ",";
    input.back() = ']';
    return input;
}
}

int main()
{
    const string a = makeArray(1000, "\"" + string(256, 'a') + "\"");
    const string b = makeArray(1000, "\"" + string(256, 'b') + "\"");
    run("small", "[1,true]", "[2,false]");
    run("mixed", makeArray(1000, R"({"id":1,"name":"alice","active":true})"),
                 makeArray(1000, R"({"id":2,"name":"bob","active":false})"));
    run("records", makeArray(1000, R"({"id":123,"name":"alice","active":true,"score":12.75,"tags":["a","b"],"extra":null})"),
                   makeArray(1000, R"({"id":456,"name":"carol","active":true,"score":13.75,"tags":["c","d"],"extra":null})"));
    run("plain64", makeArray(256, "\"" + string(256, 'a') + "\""),
                   makeArray(256, "\"" + string(256, 'b') + "\""));
    run("shortFirst", a.substr(0, 3) + a.substr(258), b.substr(0, 3) + b.substr(258));
    string dense = "\"";
    for (int i = 0; i < 65536; ++i) dense += "\\u0000";
    dense += '"';
    run("dense", dense, dense);
    run("plain", a, b);
    run("onebyte", a, b.substr(0, b.size() - 2) + "x\"]");
    run("multiMB", makeArray(4096, "\"" + string(512, 'a') + "\""),
                   makeArray(4096, "\"" + string(512, 'b') + "\""));
    run("cleared", a, b, true);
    run("resize", a, makeArray(500, "\"" + string(256, 'x') + "\""));
    run("shrink", a, "null");
    run("large", "\"" + string(1024 * 1024, 'a') + "\"", "\"" + string(1024 * 1024, 'b') + "\"");
}

// Standalone Linux comparison. Run one workload per process for peak RSS.
#include "util/tc_json.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <sys/resource.h>
#include <new>
using namespace tars;
static size_t calls, bytes;
void *operator new(size_t n)
{
    void *p = std::malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    ++calls;
    bytes += n;
    return p;
}
void operator delete(void *p) noexcept { std::free(p); }
#if defined(__cpp_sized_deallocation)
void operator delete(void *p, size_t) noexcept { std::free(p); }
#endif
static string arrayOf(const string &item, int n)
{
    string s = "[";
    while (n--) { s += item; s += ','; }
    s.back() = ']';
    return s;
}
int main(int argc, char **argv)
{
    if (argc != 2) return 1;
    const string mode = argv[1];
    string a, b;
    JsonValuePtr roots[2];
    vector<char> out;
    if (mode == "switch") { a = arrayOf("123", 10000); b = arrayOf("\"abc\"", 6000); }
    else if (mode == "decimal") a = arrayOf("123.45", 4000);
    else if (mode == "exp") a = arrayOf("1.2345e2", 4000);
    else if (mode == "mixed") a = arrayOf(R"({"id":123,"name":"alice","active":true,"score":12.75,"tags":["a","b"],"extra":null})", 1000);
    else if (mode == "object")
    {
        a = "{";
        for (int i = 0; i < 2000; ++i)
            a += "\"" + std::to_string(i) + R"(":{"id":123,"name":"alice","active":true},)";
        a.back() = '}';
        out.resize(a.size());
    }
    else if (mode == "reuse" || mode == "tight") { a = arrayOf("\"" + string(512,'a') + "\"", 4096); out.reserve(mode == "reuse" ? 5000000 : a.size()); }
    else if (mode == "shrink") { a = "\"" + string(2097152,'a') + "\""; b = "null"; }
    else return 1;
    const bool write = mode == "object" || mode == "mixed" || mode == "tight" || mode == "reuse" || mode == "shrink";
    if (write)
    {
        roots[0] = TC_Json::getValue(a);
        roots[1] = b.empty() ? roots[0] : TC_Json::getValue(b);
        for (auto &root : roots)
        {
            TC_Json::writeValue(root, out);
            if (string(out.begin(), out.end()) != TC_Json::writeValue(root)) return 2;
        }
    }
    auto run = [&](int i) {
        if (write) TC_Json::writeValue(roots[i % 2], out);
        else TC_Json::getValue(i % 2 && !b.empty() ? b : a);
    };
    for (int i = 0; i < 10; ++i) run(i);
    double times[9];
    const size_t c = calls, n = bytes;
    for (double &t : times)
    {
        auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 100; ++i) run(i);
        t = std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/100;
    }
    const double allocations = (calls-c)/900., allocated = (bytes-n)/900.;
    std::sort(times,times+9);
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    std::cout << mode << ' ' << times[4] << ' ' << allocations << ' ' << allocated
              << ' ' << usage.ru_maxrss << ' ' << out.capacity() << '\n';
}

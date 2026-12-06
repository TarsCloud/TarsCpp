// Count intrusive reference operations independently of allocator and CPU noise.
#include "util/tc_autoptr.h"
#include <iostream>
#include <utility>
#include <vector>

struct Counter
{
    int increments = 0;
    int decrements = 0;
    void incRef() { ++increments; }
    void decRef() { ++decrements; }
};

int main()
{
    Counter node;
    {
        std::vector<tars::TC_AutoPtr<Counter>> items;
        for (int i = 0; i < 1024; ++i)
        {
            tars::TC_AutoPtr<Counter> item(&node);
            items.push_back(std::move(item));
        }
        tars::TC_AutoPtr<Counter> last;
        last = std::move(items.back());
    }
    std::cout << "reference increments=" << node.increments
              << ", decrements=" << node.decrements << '\n';
    return node.increments == node.decrements ? 0 : 1;
}

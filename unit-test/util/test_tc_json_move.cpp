#include "util/tc_json.h"
#include "gtest/gtest.h"
#include <memory>
#include <thread>
#include <type_traits>

using namespace tars;

namespace
{
struct Tracked : JsonValueString
{
    explicit Tracked(int &count) : destroyed(count) {}
    ~Tracked() override { ++destroyed; }
    int &destroyed;
};

static_assert(std::is_nothrow_move_constructible<JsonValuePtr>::value, "vector must move");
static_assert(std::is_nothrow_move_assignable<JsonValuePtr>::value, "move must not throw");

TEST(JsonOwnership, moveAndCopy)
{
    int destroyed = 0;
    {
        JsonValueStringPtr a = new Tracked(destroyed);
        JsonValueStringPtr b(std::move(a));
        EXPECT_FALSE(a);
        EXPECT_EQ(1, b->getRef());
        JsonValuePtr c(std::move(b));
        EXPECT_FALSE(b);
        JsonValuePtr copy = c;
        EXPECT_EQ(2, c->getRef());
        copy = std::move(c);
        EXPECT_FALSE(c);
        EXPECT_EQ(1, copy->getRef());
        copy = std::move(copy);
        ASSERT_TRUE(copy);
        JsonValueStringPtr replacement = new Tracked(destroyed);
        copy = std::move(replacement);
        EXPECT_FALSE(replacement);
        EXPECT_EQ(1, destroyed);
        EXPECT_EQ(1, copy->getRef());
        EXPECT_EQ("\"\"", TC_Json::writeValue(copy));
        copy = JsonValuePtr();
        EXPECT_FALSE(copy);
    }
    EXPECT_EQ(2, destroyed);
}

TEST(JsonOwnership, moveFromOwnedChild)
{
    JsonValuePtr root = TC_Json::getValue("[42]");
    auto *array = dynamic_cast<JsonValueArray*>(root.get());
    ASSERT_TRUE(array);
    root = std::move(array->value.front());
    EXPECT_EQ("42", TC_Json::writeValue(root));
    EXPECT_EQ(1, root->getRef());
}

TEST(JsonOwnership, releaseAfterProducerExit)
{
    JsonValuePtr child;
    std::thread producer([&] {
        auto root = JsonValueArrayPtr::dynamicCast(TC_Json::getValue("[{\"a\":1},null]"));
        child = root->value.front();
    });
    producer.join();
    EXPECT_EQ("{\"a\":1}", TC_Json::writeValue(child));
    std::thread consumer([&] {
        TC_Json::getValue("[true,1,\"text\"]");
        child = nullptr;
        for (int i = 0; i < 100; ++i)
            EXPECT_EQ("{}", TC_Json::writeValue(TC_Json::getValue("{}")));
    });
    consumer.join();
    EXPECT_FALSE(child);
}

struct LateRelease
{
    JsonValuePtr node;
    bool *released = nullptr;
    ~LateRelease()
    {
        // This destructor runs after the cache initialized by the test.
        node = TC_Json::getValue("[false]");
        if (released) *released = TC_Json::writeValue(node) == "[false]";
    }
};

#if defined(__MINGW32__)
// MinGW can free emulated TLS before invoking C++ thread-local destructors.
// Keep the node alive until Windows invokes its thread-exit callback.
void NTAPI releaseJsonOnExit(void *value)
{
    delete static_cast<LateRelease *>(value);
}
#endif

TEST(JsonOwnership, threadTeardown)
{
    bool released = false;
#if defined(__MINGW32__)
    const DWORD slot = FlsAlloc(releaseJsonOnExit);
    ASSERT_NE(FLS_OUT_OF_INDEXES, slot);
    std::thread worker([&] {
        std::unique_ptr<LateRelease> late(new LateRelease);
        late->released = &released;
        late->node = TC_Json::getValue("[1,2,3]");
        ASSERT_TRUE(FlsSetValue(slot, late.get()));
        late.release();
    });
    worker.join();
    EXPECT_TRUE(released);
    EXPECT_TRUE(FlsFree(slot));
#else
    std::thread worker([&] {
        static thread_local LateRelease late;
        late.released = &released;
        late.node = TC_Json::getValue("[1,2,3]");
    });
    worker.join();
    EXPECT_TRUE(released);
#endif
}

TEST(JsonOwnership, reuseAfterFailureAndEviction)
{
    string input = "[";
    for (int i = 0; i < 12000; ++i)
        input += "123,";
    EXPECT_THROW(TC_Json::getValue(input), TC_Json_Exception);
    input.back() = ']';
    EXPECT_EQ(input, TC_Json::writeValue(TC_Json::getValue(input)));
    auto empty = TC_Json::getValue("\"\"");
    EXPECT_EQ(typeid(JsonValueString), typeid(*empty));
    EXPECT_EQ("\"\"", TC_Json::writeValue(empty));
}
}

namespace
{
struct CustomString : JsonValueString
{
    char extra[256];
};

TEST(JsonOwnership, externalSubclassAndPlacement)
{
    JsonValuePtr node = new CustomString();
    EXPECT_EQ("\"\"", TC_Json::writeValue(node));
    alignas(JsonValueString) unsigned char storage[sizeof(JsonValueString)];
    JsonValuePtr optional = new (std::nothrow) JsonValueString("ok");
    ASSERT_TRUE(optional);
    auto *placed = new (storage) JsonValueString("local");
    EXPECT_EQ("local", placed->value);
    placed->~JsonValueString();
}

TEST(JsonOwnership, concurrentIndependentTrees)
{
    std::vector<std::thread> workers;
    for (int i = 0; i < 4; ++i)
    {
        workers.emplace_back([] {
            const std::string input = R"([{"a":[1,true,"x",null]}])";
            for (int j = 0; j < 200; ++j)
                EXPECT_EQ(input, TC_Json::writeValue(TC_Json::getValue(input)));
        });
    }
    for (auto &worker : workers)
        worker.join();
}
}

namespace
{
TEST(JsonOwnership, borrowedAndBaseReferences)
{
    int destroyed = 0;
    Tracked *raw = new Tracked(destroyed);
    raw->setNoDelete(true);
    {
        JsonValuePtr owner = raw;
        TC_AutoPtr<TC_HandleBase> base = owner;
        EXPECT_EQ(2, raw->getRef());
    }
    EXPECT_EQ(0, destroyed);
    EXPECT_EQ(0, raw->getRef());
    raw->setNoDelete(false);
    {
        JsonValuePtr owner = raw;
        TC_AutoPtr<TC_HandleBase> base = std::move(owner);
        EXPECT_EQ(1, base->getRef());
    }
    EXPECT_EQ(1, destroyed);
}

TEST(JsonOwnership, sharedReadAndLastRelease)
{
    const string expected = R"([1,"text",true,null])";
    JsonValuePtr root = TC_Json::getValue(expected);
    std::vector<std::thread> workers;
    for (int i = 0; i < 4; ++i)
    {
        workers.emplace_back([root, expected] {
            for (int j = 0; j < 200; ++j)
            {
                JsonValuePtr copy = root;
                EXPECT_EQ(expected, TC_Json::writeValue(copy));
            }
        });
    }
    root = nullptr;
    for (auto &worker : workers)
        worker.join();
}

TEST(JsonOwnership, rollbackAfterPartialVectorWrite)
{
    struct Invalid : JsonValue
    {
        eJsonType getType() override { return eJsonTypeNum; }
    };
    JsonValueArrayPtr array = new JsonValueArray;
    array->value.push_back(new JsonValueString(string(4096, 'x')));
    array->value.push_back(new Invalid);
    const vector<char> original = {'a', 0, 'b'};
    vector<char> output = original;
    EXPECT_THROW(TC_Json::writeValue(array, output), TC_AutoPtrNull_Exception);
    EXPECT_EQ(original, output);
    array->value.pop_back();
    TC_Json::writeValue(array, output);
    EXPECT_EQ(TC_Json::writeValue(array), string(output.begin(), output.end()));
}
}

TEST(JsonOwnership, largeVectorCommitAndRollback)
{
    struct Invalid : JsonValue
    {
        eJsonType getType() override { return eJsonTypeString; }
    };
    JsonValueArrayPtr array = new JsonValueArray;
    array->value.push_back(new JsonValueString(string(160000, 'a')));
    vector<char> output(100000, '\0');
    output.back() = '!';
    const vector<char> original = output;
    array->value.push_back(new Invalid);
    EXPECT_THROW(TC_Json::writeValue(array, output), TC_AutoPtrNull_Exception);
    EXPECT_EQ(original, output);
    array->value.pop_back();
    TC_Json::writeValue(array, output, true);
    EXPECT_EQ(TC_Json::writeValue(array, true), string(output.begin(), output.end()));
    TC_Json::writeValue(JsonValuePtr(), output);
    EXPECT_EQ("null", string(output.begin(), output.end()));
}

TEST(JsonOwnership, changeTypesAndReleaseOnDifferentThreads)
{
    string numbers = "[", strings = "[";
    for (int i = 0; i < 16000; ++i) numbers += "1,";
    for (int i = 0; i < 4000; ++i) strings += "\"abc\",";
    numbers.back() = strings.back() = ']';

    vector<JsonValuePtr> roots(4);
    vector<std::thread> workers;
    for (size_t i = 0; i < roots.size(); ++i)
        workers.emplace_back([&, i] {
            TC_Json::getValue(numbers);
            roots[i] = TC_Json::getValue(strings);
        });
    for (auto &worker : workers) worker.join();
    workers.clear();

    for (size_t i = 0; i < roots.size(); ++i)
        workers.emplace_back([&, i] {
            TC_Json::getValue(numbers);
            EXPECT_EQ(strings, TC_Json::writeValue(roots[i]));
            roots[i] = nullptr;
            for (int j = 0; j < 6; ++j)
                EXPECT_EQ(strings, TC_Json::writeValue(TC_Json::getValue(strings)));
            EXPECT_EQ(numbers, TC_Json::writeValue(TC_Json::getValue(numbers)));
        });
    for (auto &worker : workers) worker.join();
}

TEST(JsonOwnership, overwriteChangingTextLengths)
{
    vector<char> output(1024 * 1024, '!');
    for (size_t length : {65534, 65535, 260000, 260001, 1, 0, 260000})
    {
        JsonValuePtr node = new JsonValueString(string(length, 'x') + string("\n\0", 2));
        TC_Json::writeValue(node, output);
        EXPECT_EQ(TC_Json::writeValue(node), string(output.begin(), output.end()));
    }
}

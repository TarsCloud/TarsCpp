//
// Created by jarod on 2020/2/20.
//

#include "util/tc_network_buffer.h"
#include "util/tc_thread_queue.h"
#include "util/tc_logger.h"
#include "gtest/gtest.h"
#include <thread>

using namespace tars;

class UtilNetworkBufferTest : public testing::Test
{
public:
	//添加日志
	static void SetUpTestCase()
	{
//		cout<<"SetUpTestCase"<<endl;
	}
	static void TearDownTestCase()
	{
//		cout<<"TearDownTestCase"<<endl;
	}
	virtual void SetUp()   //TEST跑之前会执行SetUp
	{
//		cout<<"SetUp"<<endl;
	}
	virtual void TearDown() //TEST跑完之后会执行TearDown
	{
//		cout<<"TearDown"<<endl;
	}
};

TEST_F(UtilNetworkBufferTest, testBuffer1)   //此时使用的是TEST_F宏
{
	uint32_t a = 10;
	vector<char> buffer(a, 'a');

	uint32_t b = htonl(a);

	TC_NetWorkBuffer nb(NULL);
	nb.addBuffer((const char *) &b, sizeof(b));
	nb.addBuffer(buffer);

	uint32_t c = nb.getValueOf4();

	ASSERT_TRUE(c == a);

	ASSERT_TRUE(nb.moveHeader(sizeof(b)));

	vector<char> resBuffer;
	ASSERT_TRUE(nb.getHeader(c, resBuffer));

	ASSERT_TRUE(buffer == resBuffer);
}

TEST_F(UtilNetworkBufferTest, testBuffer2)   //此时使用的是TEST_F宏
{
	uint32_t a = 10;
	vector<char> buffer(a, 'a');

	uint32_t b = htonl(a);

	TC_NetWorkBuffer nb(NULL);
	nb.addBuffer((const char *) &b, 1);
	nb.addBuffer((const char *) &b + 1, 3);
	nb.addBuffer(buffer);

	uint32_t c = nb.getValueOf4();

	ASSERT_TRUE(c == a);

	ASSERT_TRUE(nb.moveHeader(sizeof(b)));

	vector<char> resBuffer;
	ASSERT_TRUE(nb.getHeader(c, resBuffer));
	ASSERT_TRUE(buffer == resBuffer);
}

TEST_F(UtilNetworkBufferTest, testBuffer3)   //此时使用的是TEST_F宏
{
	uint32_t a = 10;
	vector<char> buffer(a, 'a');

	uint32_t b = htonl(a);

	TC_NetWorkBuffer nb(NULL);
	nb.addBuffer((const char *) &b, 3);
	nb.addBuffer((const char *) &b + 3, 1);
	nb.addBuffer(buffer.data(), 5);
	nb.addBuffer(buffer.data() + 5, a - 5);

	uint32_t c = nb.getValueOf4();

	ASSERT_TRUE(c == a);

	ASSERT_TRUE(nb.moveHeader(sizeof(c)));

	vector<char> resBuffer;
	ASSERT_TRUE(nb.getHeader(c, resBuffer));
	ASSERT_TRUE(buffer == resBuffer);
}

TEST_F(UtilNetworkBufferTest, testBuffer4)   //此时使用的是TEST_F宏
{
	uint32_t a = 10;
	vector<char> buffer(a, 'a');

	uint32_t b = htonl(a);

	TC_NetWorkBuffer nb(NULL);
	nb.addBuffer((const char*)&b, 2);
	nb.addBuffer((const char*)&b + 2, 1);
	nb.addBuffer((const char*)&b + 3, 1);
	nb.addBuffer(buffer.data(), 3);
	nb.addBuffer(buffer.data() + 3, 4);
	nb.addBuffer(buffer.data() + 3, a - 3 - 4);

	uint32_t c = nb.getValueOf4();

	ASSERT_TRUE(c == a);

	ASSERT_TRUE(nb.moveHeader(sizeof(c)));

	vector<char> resBuffer;
	ASSERT_TRUE(nb.getHeader(c, resBuffer));
	ASSERT_TRUE(buffer == resBuffer);
}

TEST_F(UtilNetworkBufferTest, testBuffer5)   //此时使用的是TEST_F宏
{
	uint16_t a = 10;
	vector<char> buffer(a, 10);

	uint16_t b = htons(a);

	TC_NetWorkBuffer nb(NULL);
	nb.addBuffer((const char *) &b, sizeof(b));
	nb.addBuffer(buffer);

	uint16_t c = nb.getValueOf2();

	ASSERT_TRUE(c == a);

	ASSERT_TRUE(nb.moveHeader(sizeof(b)));

	vector<char> resBuffer;
	ASSERT_TRUE(nb.getHeader(c, resBuffer));
	ASSERT_TRUE(buffer == resBuffer);

}

TEST_F(UtilNetworkBufferTest, testBuffer6)   //此时使用的是TEST_F宏
{
	uint16_t a = 10;
	vector<char> buffer(a, 10);

	uint16_t b = htons(a);

	TC_NetWorkBuffer nb(NULL);
	nb.addBuffer((const char*)&b, 1);
	nb.addBuffer((const char*)&b + 1, 1);
	nb.addBuffer(buffer);

	uint16_t c = nb.getValueOf2();

	ASSERT_TRUE(c == a);

	ASSERT_TRUE(nb.moveHeader(sizeof(b)));

	vector<char> resBuffer;
	ASSERT_TRUE(nb.getHeader(c, resBuffer));
	ASSERT_TRUE(buffer == resBuffer);
}

TEST_F(UtilNetworkBufferTest, testBuffer7)   //此时使用的是TEST_F宏
{
	uint16_t a = 10;
	vector<char> buffer(a, 10);

	uint16_t b = htons(a);

	TC_NetWorkBuffer nb(NULL);

	nb.addBuffer((const char*)&b, 2);
	nb.addBuffer(buffer.data(), 5);
	nb.addBuffer(buffer.data() + 5, a - 5);

	uint16_t c = nb.getValueOf2();

	ASSERT_TRUE(c == a);

	ASSERT_TRUE(nb.moveHeader(sizeof(c)));

	vector<char> resBuffer;
	ASSERT_TRUE(nb.getHeader(c, resBuffer));
	ASSERT_TRUE(buffer == resBuffer);
}

TEST_F(UtilNetworkBufferTest, testBuffer8)   //此时使用的是TEST_F宏
{
	uint16_t a = 10;
	vector<char> buffer(a, 10);

	uint16_t b = htons(a);

	TC_NetWorkBuffer nb(NULL);
	nb.addBuffer((const char*)&b, 1);
	nb.addBuffer((const char*)&b + 1, 1);
	nb.addBuffer(buffer.data(), 3);
	nb.addBuffer(buffer.data() + 3, 4);
	nb.addBuffer(buffer.data() + 3, a - 3 - 4);

	uint16_t c = nb.getValueOf2();

	ASSERT_TRUE(c == a);

	ASSERT_TRUE(nb.moveHeader(sizeof(c)));

	vector<char> resBuffer;
	ASSERT_TRUE(nb.getHeader(c, resBuffer));
	ASSERT_TRUE(buffer == resBuffer);
}

TEST_F(UtilNetworkBufferTest, testIterator)
{
	TC_NetWorkBuffer buff(NULL);
	buff.addBuffer("GET www.qq.com/a/b?name=value&ccc=ddd HTTP/1.1\r\n");
	buff.addBuffer("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n");
	buff.addBuffer("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n");
	buff.addBuffer("Accept-Encoding: gzip\r\n");
	buff.addBuffer("Connection: close\r\n");
	buff.addBuffer("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	TC_NetWorkBuffer::buffer_iterator it = buff.begin();

//	cout << "testIterator-------------------------------------" << endl;
	ostringstream  os;
	while(it != buff.end())
	{
		os << *it;
		++it;
	}

	ASSERT_TRUE(os.str() == buff.getBuffersString());
}

TEST_F(UtilNetworkBufferTest, testIteratorRandom)
{
	TC_NetWorkBuffer buff(NULL);
	buff.addBuffer("GET www.qq.com/a/b?name=value&ccc=ddd HTTP/1.1\r\n");
	buff.addBuffer("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n");
	buff.addBuffer("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n");
	buff.addBuffer("Accept-Encoding: gzip\r\n");
	buff.addBuffer("Connection: close\r\n");
	buff.addBuffer("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

//	cout << "testIteratorRandom-------------------------------------" << endl;

	TC_NetWorkBuffer::buffer_iterator it = buff.begin();

//	for(size_t i = 0; i < buff.getBufferLength(); ++i)
//	{
//		cout << *(it + i);
//	}

	ASSERT_TRUE((it + 10) - (it + 5) == 5);
	ASSERT_TRUE((it + 44) - (it + 12 ) == 32);
	ASSERT_TRUE((it + 54) - (it + 2) == 52);
	ASSERT_TRUE((it + 111111) == buff.end());
	ASSERT_TRUE((it - 111111) == buff.end());

}

TEST_F(UtilNetworkBufferTest, testFind)
{
	vector<string> sbuff;
	sbuff.push_back("GET www.qq.com/a/b?name=value&ccc=ddd HTTP/1.1\r\n");
	sbuff.push_back("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n");
	sbuff.push_back("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n");
	sbuff.push_back("Accept-Encoding: gzip\r\n");
	sbuff.push_back("Connection: close\r\n");
	sbuff.push_back("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	string header;
	for(auto s : sbuff)
	{
		header += s;
	}

	string s = header + "abccccddddddd";

	TC_NetWorkBuffer buff(NULL);
	buff.addBuffer(s.c_str(), s.size());

	string headerBuf;

	headerBuf = buff.getPrefixBuffer<string>("xxx", 3);
	ASSERT_TRUE(headerBuf.empty());

	string find = "Accept-Encoding:";
	auto it = std::search(buff.begin(), buff.end(), find.c_str(), find.c_str() + find.size());
	ASSERT_TRUE(it != buff.end());
	ASSERT_TRUE(it - buff.begin() == sbuff[0].size() + sbuff[1].size() + sbuff[2].size());

	find = "accept-encoding:";
	it = std::search(buff.begin(), buff.end(), find.c_str(), find.c_str() + find.size(), [](char x, char y){return toupper(x) == toupper(y);});
	ASSERT_TRUE(it != buff.end());
	ASSERT_TRUE(it - buff.begin() == sbuff[0].size() + sbuff[1].size() + sbuff[2].size());

	string sep = "\r\n\r\n";

	headerBuf = buff.getPrefixBuffer<string>(sep.c_str(), sep.size());

	ASSERT_TRUE(header == headerBuf + sep);

	sep = "\r\n";
	headerBuf = buff.getPrefixBuffer<string>(sep.c_str(), sep.size());
	ASSERT_TRUE(sbuff[0] == headerBuf + sep);
	buff.moveHeader(sbuff[0].size());

	headerBuf = buff.getPrefixBuffer<string>(sep.c_str(), sep.size());
	ASSERT_TRUE(sbuff[1] == headerBuf + sep);
	buff.moveHeader(sbuff[1].size());

	headerBuf = buff.getPrefixBuffer<string>(sep.c_str(), sep.size());
	ASSERT_TRUE(sbuff[2] == headerBuf + sep);
	buff.moveHeader(sbuff[2].size());

	headerBuf = buff.getPrefixBuffer<string>(sep.c_str(), sep.size());
	ASSERT_TRUE(sbuff[3] == headerBuf + sep);
	buff.moveHeader(sbuff[3].size());
}

TEST_F(UtilNetworkBufferTest, testAlloc)
{
	string buffer(100, 'a' );
	TC_NetWorkBuffer::Buffer buff;
	buff.addBuffer(buffer);

	ASSERT_TRUE(buff.capacity() == buffer.size());
	ASSERT_TRUE(buff.readIdx() == 0);
	ASSERT_TRUE(buff.writeIdx() == buffer.size());
	ASSERT_TRUE(buff.length() == buffer.size());
	ASSERT_TRUE(buff.left() == 0);

	buff.addReadIdx(10);

	ASSERT_TRUE(buff.readIdx() == 10);
	ASSERT_TRUE(buff.length() == buffer.size()-10);

	buff.compact();
	ASSERT_TRUE(buff.readIdx() == 0);
	ASSERT_TRUE(buff.writeIdx() == buffer.size() - 10);
	ASSERT_TRUE(buff.length() == buffer.size()-10);

	buff.addReadIdx(15);
	buff.expansion(120);
	ASSERT_TRUE(buff.readIdx() == 0);
	ASSERT_TRUE(buff.writeIdx() == buffer.size() - 10 - 15);

	buff.addBuffer(buffer);
	ASSERT_TRUE(buff.capacity() == 175);
	ASSERT_TRUE(buff.readIdx() == 0);

}

TEST_F(UtilNetworkBufferTest, testGetOrCreateBuffer)
{
	TC_NetWorkBuffer buff(NULL);

	shared_ptr<TC_NetWorkBuffer::Buffer> data;

	{
		data = buff.getOrCreateBuffer(100, 300);

		ASSERT_TRUE(buff.listSize() == 1);
		ASSERT_TRUE(data->capacity() == 300);
		ASSERT_TRUE(data->readIdx() == 0);
		ASSERT_TRUE(data->length() == 0);

	}

	LOG_CONSOLE_DEBUG << endl;
	{
		data->addWriteIdx(50);

		data = buff.getOrCreateBuffer(100, 300);

		ASSERT_TRUE(buff.listSize() == 1);
		ASSERT_TRUE(data->capacity() == 300);
		ASSERT_TRUE(data->readIdx() == 0);
		ASSERT_TRUE(data->length() == 50);

	}

	{
		data->addWriteIdx(200);
		data->addReadIdx(200);

		data = buff.getOrCreateBuffer(100, 300);

		ASSERT_TRUE(buff.listSize() == 1);
		ASSERT_TRUE(data->capacity() == 300);
		ASSERT_TRUE(data->readIdx() == 0);
		ASSERT_TRUE(data->length() == 50);

	}

	{
		data->addWriteIdx(200);
		data = buff.getOrCreateBuffer(100, 300);

		ASSERT_TRUE(buff.listSize() == 2);
		ASSERT_TRUE(data->capacity() == 300);
		ASSERT_TRUE(data->readIdx() == 0);
		ASSERT_TRUE(data->length() == 0);

	}

	{
		buff.clearBuffers();
		ASSERT_TRUE(buff.listSize() == 0);
	}

	buff.clearBuffers();

	string a(794, 'a');
	buff.addBuffer(a.c_str(), a.size());

	string b(6307, 'b');
	buff.addBuffer(b.c_str(), b.size());
}

TEST_F(UtilNetworkBufferTest, testCompact)
{
	srand(time(NULL));

	shared_ptr<TC_NetWorkBuffer::Buffer> data = std::make_shared<TC_NetWorkBuffer::Buffer>();

	vector<char> buff;

	for (size_t i = 0; i < 50; i++)
	{
		buff.push_back('a' + rand() % 26);
	}
	data->addBuffer(buff);

	data->addReadIdx(10);

	data->compact();

	ASSERT_TRUE(TC_Port::strncasecmp(data->buffer(), &buff[10], data->length()) == 0);
}

TEST_F(UtilNetworkBufferTest, appendAfterPartialAndFullConsumption)
{
	TC_NetWorkBuffer::Buffer b("abcd", 4);
	b.addReadIdx(2);
	b.addBuffer("EFG", 3);
	ASSERT_EQ(5u, b.length());
	EXPECT_EQ(5u, b.capacity());
	EXPECT_EQ(0u, b.readIdx());
	EXPECT_EQ("cdEFG", string(b.buffer(), b.length()));

	b.addReadIdx(3);
	b.addBuffer("123", 3); // Compact within the existing allocation.
	EXPECT_EQ("FG123", string(b.buffer(), b.length()));
	b.addReadIdx(5);
	b.addBuffer("abcdef", 6);
	EXPECT_EQ("abcdef", string(b.buffer(), b.length()));
	EXPECT_EQ(6u, b.capacity());
	EXPECT_THROW(b.addBuffer("x", SIZE_MAX), TC_NetWorkBuffer_Exception);
	EXPECT_EQ("abcdef", string(b.buffer(), b.length()));
}

TEST_F(UtilNetworkBufferTest, fixedHeadersAcrossEveryBoundary)
{
	const char bytes[] = {1, 2, 3, 4};
	for (size_t split = 0; split <= sizeof(bytes); ++split)
	{
		TC_NetWorkBuffer in(nullptr);
		in.addBuffer("!", 1);
		if (split) in.addBuffer(bytes, split);
		if (split < sizeof(bytes))
			in.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(bytes + split, sizeof(bytes) - split));
		ASSERT_TRUE(in.moveHeader(1)); // Also exercise unaligned contiguous headers.
		EXPECT_EQ(1u, in.getValueOf1());
		EXPECT_EQ(0x0102u, in.getValueOf2());
		EXPECT_EQ(0x01020304u, in.getValueOf4());
		EXPECT_EQ(4u, in.getBufferLength());
		ASSERT_TRUE(in.moveHeader(3));
		EXPECT_EQ(0u, in.getValueOf2());
		EXPECT_EQ(0u, in.getValueOf4());
	}
}

TEST_F(UtilNetworkBufferTest, copyHeaderPreservesBinaryDataAndFailureSemantics)
{
	TC_NetWorkBuffer in(nullptr);
	in.getOrCreateBuffer(1, 8); // Empty leading block.
	in.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>("a\0", 2));
	in.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>("bcd", 3));
	string s("old");
	vector<char> v(1, 'x');
	EXPECT_FALSE(in.getHeader(6, s));
	EXPECT_FALSE(in.getHeader(6, v));
	EXPECT_EQ("old", s);
	EXPECT_EQ(vector<char>(1, 'x'), v);
	ASSERT_TRUE(in.getHeader(4, s));
	ASSERT_TRUE(in.getHeader(4, v));
	EXPECT_EQ(string("a\0bc", 4), s);
	EXPECT_EQ(s, string(v.begin(), v.end()));
	EXPECT_EQ(5u, in.getBufferLength());
	ASSERT_TRUE(in.moveHeader(2));
	ASSERT_TRUE(in.getHeader(2, s));
	ASSERT_TRUE(in.getHeader(2, v));
	EXPECT_EQ("bc", s);
	EXPECT_EQ("bc", string(v.begin(), v.end()));
	EXPECT_TRUE(in.getHeader(0, s));
	EXPECT_TRUE(in.getHeader(0, v));
	EXPECT_TRUE(s.empty());
	EXPECT_TRUE(v.empty());
}

TEST_F(UtilNetworkBufferTest, fragmentedAndCoalescedFrames)
{
	TC_NetWorkBuffer in(nullptr);
	vector<char> out;
	const char frames[] = {0,0,0,7,'a',0,'b',0,0,0,4};
	for (size_t i = 0; i < 6; ++i)
		in.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(frames+i, 1));
	EXPECT_EQ(TC_NetWorkBuffer::PACKET_LESS, in.parseBufferOf4(out, 4, 10));
	EXPECT_EQ(6u, in.getBufferLength());
	in.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(frames+6, 5));
	EXPECT_EQ(TC_NetWorkBuffer::PACKET_FULL, in.parseBufferOf4(out, 4, 10));
	EXPECT_EQ(string("a\0b", 3), string(out.begin(), out.end()));
	EXPECT_EQ(TC_NetWorkBuffer::PACKET_FULL, in.parseBufferOf4(out, 4, 10));
	EXPECT_TRUE(out.empty());
	EXPECT_TRUE(in.empty());
	in.addBuffer(frames, 4);
	EXPECT_EQ(TC_NetWorkBuffer::PACKET_ERR, in.parseBufferOf4(out, 4, 6));
	EXPECT_EQ(4u, in.getBufferLength());
}

TEST_F(UtilNetworkBufferTest, consumeManyBlocks)
{
	TC_NetWorkBuffer in(nullptr);
	for (size_t i = 0; i < 32768; ++i)
		in.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>("x", 1));
	auto last = make_shared<TC_NetWorkBuffer::Buffer>("yz", 2);
	in.addBuffer(last);
	EXPECT_FALSE(in.moveHeader(32771));
	EXPECT_TRUE(in.moveHeader(0));
	EXPECT_EQ(32770u, in.getBufferLength());
	ASSERT_TRUE(in.moveHeader(32769));
	EXPECT_EQ(1u, in.listSize());
	EXPECT_EQ(1u, last->readIdx());
	EXPECT_EQ("z", in.getBuffersString());
	ASSERT_TRUE(in.moveHeader(1));
	EXPECT_TRUE(last->empty());
	EXPECT_TRUE(in.empty());
}

TEST_F(UtilNetworkBufferTest, singleBlockReuseAndExternalLifetime)
{
	TC_NetWorkBuffer in(nullptr);
	in.addBuffer("first", 5);
	weak_ptr<TC_NetWorkBuffer::Buffer> cached = in.getBuffer();
	ASSERT_EQ(1u, in.listSize());
	ASSERT_TRUE(in.moveHeader(5));
	EXPECT_EQ(0u, in.listSize());
	EXPECT_FALSE(in.getBuffer());
	in.addBuffer("again", 5);
	EXPECT_EQ(cached.lock(), in.getBuffer());

	auto held = in.getBuffer();
	in.clearBuffers();
	in.addBuffer("next", 4);
	EXPECT_NE(held, in.getBuffer());
	EXPECT_EQ("again", string(held->buffer(), held->length()));
	EXPECT_EQ("next", in.getBuffersString());
}

TEST_F(UtilNetworkBufferTest, promoteTailAndReleaseExternalBlocks)
{
	TC_NetWorkBuffer in(nullptr);
	auto first = make_shared<TC_NetWorkBuffer::Buffer>("ab", 2);
	auto second = make_shared<TC_NetWorkBuffer::Buffer>("cde", 3);
	weak_ptr<TC_NetWorkBuffer::Buffer> released = first;
	in.addBuffer(first);
	in.addBuffer(second);
	first.reset();
	ASSERT_TRUE(in.moveHeader(3));
	EXPECT_TRUE(released.expired());
	EXPECT_EQ(second, in.getBuffer());
	EXPECT_EQ(1u, in.listSize());
	EXPECT_EQ(1u, second->readIdx());
	EXPECT_EQ(second->buffer(), in.getBufferPointer().first);
	EXPECT_EQ("de", in.getBuffersString());
	in.clearBuffers();
	EXPECT_EQ(0u, in.listSize());
	EXPECT_EQ("de", string(second->buffer(), second->length()));
}

TEST_F(UtilNetworkBufferTest, iteratorAcrossInlineBlockAndEmptyTail)
{
	TC_NetWorkBuffer in(nullptr);
	in.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>("ab", 2));
	auto it = in.begin();
	in.getOrCreateBuffer(1, 1); // Empty middle block.
	in.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>("cd", 2));
	in.getOrCreateBuffer(1, 1); // Empty trailing block.
	EXPECT_EQ(4u, in.listSize());
	EXPECT_EQ('a', *it++);
	EXPECT_EQ('b', *it);
	EXPECT_EQ('c', *++it);
	EXPECT_TRUE(it == in.begin() + 2);
	EXPECT_EQ('d', *++it);
	EXPECT_TRUE(++it == in.end());
	EXPECT_TRUE(it++ == in.end());
	EXPECT_TRUE(in.find("bc", 2) == in.begin() + 1);
	EXPECT_EQ("abcd", string(in.begin(), in.end()));
	EXPECT_TRUE(in.moveHeader(4));
	EXPECT_TRUE(in.begin() == in.end());
	in.compute();
	EXPECT_EQ(0u, in.listSize());
}

TEST_F(UtilNetworkBufferTest, computeAndMergeBackToSingleBlock)
{
	TC_NetWorkBuffer in(nullptr);
	in.getOrCreateBuffer(1, 1);
	auto a = make_shared<TC_NetWorkBuffer::Buffer>("abc", 3);
	auto b = make_shared<TC_NetWorkBuffer::Buffer>("def", 3);
	in.addBuffer(a);
	in.addBuffer(b);
	a->addReadIdx(1);
	in.compute();
	ASSERT_EQ(a, in.getBuffer());
	ASSERT_EQ(5u, in.getBufferLength());
	EXPECT_EQ(2u, in.listSize());
	const char* merged = in.mergeBuffers();
	ASSERT_NE(nullptr, merged);
	EXPECT_EQ("bcdef", string(merged, 5));
	EXPECT_EQ(1u, in.listSize());
	EXPECT_EQ(merged, in.mergeBuffers());
	EXPECT_EQ("bc", string(a->buffer(), a->length()));
	EXPECT_EQ("def", string(b->buffer(), b->length()));
	in.clearBuffers();
	EXPECT_EQ(nullptr, in.mergeBuffers());
}

TEST_F(UtilNetworkBufferTest, repeatedSingleAndMultiBlockTransitions)
{
	TC_NetWorkBuffer in(nullptr);
	for (int i = 0; i < 1000; ++i)
	{
		auto first = in.getOrCreateBuffer(2, 2);
		first->addBuffer("ab", 2);
		in.addLength(2);
		auto tail = in.getOrCreateBuffer(2, 4);
		tail->addBuffer("cd", 2);
		in.addLength(2);
		EXPECT_EQ(tail, in.getOrCreateBuffer(2, 4));
		ASSERT_EQ(2u, in.listSize());
		ASSERT_TRUE(in.moveHeader(2));
		EXPECT_EQ(tail, in.getBuffer());
		EXPECT_EQ("cd", in.getHeader<string>(2));
		ASSERT_TRUE(in.moveHeader(2));
		ASSERT_EQ(0u, in.listSize());
	}
}

TEST_F(UtilNetworkBufferTest, advanceAcrossBlockBoundaries)
{
    TC_NetWorkBuffer buf(nullptr);
    for (const string part : {"abc", "d", "efgh", "ij"})
        buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(part.data(), part.size()));
    const string data = "abcdefghij";
    for (size_t start = 0; start <= data.size(); ++start)
    {
        for (size_t step = 0; step <= data.size()+1; ++step)
        {
            auto pos = buf.begin() + start;
            pos += step;
            if (start + step >= data.size())
                EXPECT_TRUE(pos == buf.end());
            else
                EXPECT_EQ(data[start + step], *pos);
        }
    }
    auto pos = buf.end();
    pos += static_cast<size_t>(-3);
    EXPECT_EQ('h', *pos);
}

TEST_F(UtilNetworkBufferTest, copyAndAssignBinaryQueues)
{
    TC_NetWorkBuffer src(nullptr);
    src.addBuffer("abc");
    TC_NetWorkBuffer copy(src);
    TC_NetWorkBuffer assigned(nullptr);
    assigned = src;
    src.clearBuffers();
    EXPECT_EQ("abc", copy.getBuffersString());
    EXPECT_EQ("abc", assigned.getBuffersString());
    copy.clearBuffers();
    EXPECT_EQ("abc", assigned.getBuffersString());
}

TEST_F(UtilNetworkBufferTest, inlineStorageAndPooledBufferLifecycle)
{
    TC_NetWorkBuffer::Buffer buf;
    const string small(64, 'a');
    buf.addBuffer(small);
    EXPECT_EQ(64u, buf.capacity());
    EXPECT_EQ(64u, buf.length());
    EXPECT_EQ(0u, buf.left());

    buf.addReadIdx(16);
    buf.expansion(128);
    EXPECT_EQ(128u, buf.capacity());
    EXPECT_EQ(0u, buf.readIdx());
    EXPECT_EQ(48u, buf.length());

    const string extra(100, 'b');
    buf.addBuffer(extra);
    EXPECT_EQ(148u, buf.capacity());
    EXPECT_EQ(string(48, 'a') + extra, string(buf.buffer(), buf.length()));

    const string large(400, 'c');
    buf.addBuffer(large);
    EXPECT_EQ(548u, buf.capacity());
    EXPECT_EQ(string(48, 'a') + extra + large, string(buf.buffer(), buf.length()));

    // Same-thread reuse and cross-thread release of pooled buffers
    for (int i = 0; i < 32; ++i)
    {
        auto pooled = TC_NetWorkBuffer::Buffer::makePooled();
        pooled->addBuffer("pooled-payload", 14);
        EXPECT_EQ("pooled-payload", string(pooled->buffer(), pooled->length()));
    }

    auto crossThreadBuf = TC_NetWorkBuffer::Buffer::makePooled();
    crossThreadBuf->addBuffer("cross-thread", 12);
    std::thread consumer([crossThreadBuf]() mutable {
        EXPECT_EQ("cross-thread", string(crossThreadBuf->buffer(), crossThreadBuf->length()));
        crossThreadBuf.reset();
    });
    crossThreadBuf.reset();
    consumer.join();
}

TEST_F(UtilNetworkBufferTest, threadQueuePopFrontBatch)
{
    TC_ThreadQueue<int> queue;
    std::deque<int> out;
    EXPECT_EQ(0u, queue.pop_front_batch(out, 10));
    EXPECT_TRUE(out.empty());

    for (int i = 0; i < 5; ++i)
    {
        queue.push_back(i);
    }
    EXPECT_EQ(0u, queue.pop_front_batch(out, 0));
    EXPECT_EQ(5u, queue.size());

    // Partial batch preserves FIFO order
    EXPECT_EQ(3u, queue.pop_front_batch(out, 3));
    ASSERT_EQ(3u, out.size());
    EXPECT_EQ(0, out[0]);
    EXPECT_EQ(1, out[1]);
    EXPECT_EQ(2, out[2]);
    EXPECT_EQ(2u, queue.size());

    // Non-empty out appends remaining elements
    EXPECT_EQ(2u, queue.pop_front_batch(out, 10));
    ASSERT_EQ(5u, out.size());
    EXPECT_EQ(3, out[3]);
    EXPECT_EQ(4, out[4]);
    EXPECT_TRUE(queue.empty());

    // Empty out with size <= maxCount takes swap fast path
    out.clear();
    for (int i = 10; i < 14; ++i)
    {
        queue.push_back(i);
    }
    EXPECT_EQ(4u, queue.pop_front_batch(out, 8));
    ASSERT_EQ(4u, out.size());
    EXPECT_EQ(10, out[0]);
    EXPECT_EQ(13, out[3]);
    EXPECT_TRUE(queue.empty());
}

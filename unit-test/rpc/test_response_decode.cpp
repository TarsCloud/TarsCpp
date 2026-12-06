#include "servant/AppProtocol.h"
#include "gtest/gtest.h"
#include <cstring>

namespace
{
using namespace tars;
using Buffer = TC_NetWorkBuffer;
using Parse = Buffer::PACKET_TYPE (*)(Buffer&, ResponsePacket&);

template<class Packet>
std::string encodeFrame(const Packet& packet)
{
	TarsOutputStream<BufferWriter> out;
	packet.writeTo(out);
	UInt32 length = htonl(static_cast<UInt32>(out.getLength() + 4));
	std::string frame(reinterpret_cast<const char*>(&length), 4);
	frame.append(out.getBuffer(), out.getLength());
	return frame;
}

ResponsePacket response(Short version)
{
	ResponsePacket r;
	r.iVersion = version;
	r.iRequestId = 0x12345678;
	r.iMessageType = 0x23456789;
	r.iRet = 0x123456;
	r.sBuffer = {'a', 0, 'b', static_cast<char>(255)};
	r.context["key"] = "value";
	r.status["status"] = "ok";
	r.sResultDesc = "response";
	return r;
}

void appendBlock(Buffer& in, const std::string& bytes)
{
	in.addBuffer(std::make_shared<Buffer::Buffer>(bytes.data(), bytes.size()));
}

TEST(ResponseDecode, BorrowOnlyWithinOneBlock)
{
	Buffer in(nullptr);
	in.getOrCreateBuffer(1, 1);
	appendBlock(in, "ab");
	appendBlock(in, "cdef");
	EXPECT_EQ(nullptr, in.getContiguousBuffer(1, 2));
	EXPECT_EQ(nullptr, in.getContiguousBuffer(0, 0));
	EXPECT_EQ(nullptr, in.getContiguousBuffer(SIZE_MAX, 2));
	EXPECT_EQ(nullptr, in.getContiguousBuffer(2, SIZE_MAX));
	ASSERT_NE(nullptr, in.getContiguousBuffer(2, 4));
	EXPECT_EQ("cdef", std::string(in.getContiguousBuffer(2, 4), 4));
	ASSERT_TRUE(in.moveHeader(3));
	EXPECT_EQ("ef", std::string(in.getContiguousBuffer(1, 2), 2));
}

TEST(ResponseDecode, EverySplitAndCoalescedFrames)
{
	for (Short version : {Short(TARSVERSION), Short(JSONVERSION)})
	{
		const auto expected = response(version);
		const auto wire = encodeFrame(expected);
		Parse specific = version == TARSVERSION ? ProxyProtocol::tarsResponse : ProxyProtocol::jsonResponse;
		for (Parse parse : {specific, ProxyProtocol::totalResponse})
		{
			for (size_t split = 0; split < wire.size(); ++split)
			{
				SCOPED_TRACE(split);
				Buffer in(nullptr);
				ResponsePacket first, second;
				if (split) appendBlock(in, wire.substr(0, split));
				ASSERT_EQ(Buffer::PACKET_LESS, parse(in, first));
				ASSERT_EQ(split, in.getBufferLength());
				appendBlock(in, wire.substr(split) + wire);
				ASSERT_EQ(Buffer::PACKET_FULL, parse(in, first));
				ASSERT_EQ(wire.size(), in.getBufferLength());
				ASSERT_EQ(Buffer::PACKET_FULL, parse(in, second));
				EXPECT_TRUE(in.empty());
				in.addBuffer(std::string(4096, 'z'));
				EXPECT_TRUE(first == expected);
				EXPECT_TRUE(second == expected);
			}
		}
	}
}

TEST(ResponseDecode, TupRetainsLengthPrefixedWireBytes)
{
	RequestPacket req;
	req.iVersion = TUPVERSION;
	req.iRequestId = 0x12345678;
	req.iMessageType = 0x12345678;
	req.sServantName = "Test";
	req.sFuncName = "echo";
	req.context["a"] = "b";
	req.sBuffer = {'x', 0, 'y'};
	auto wire = encodeFrame(req);
	for (Parse parse : {ProxyProtocol::tupResponse, ProxyProtocol::totalResponse})
	{
		for (size_t split = 0; split < wire.size(); ++split)
		{
			Buffer in(nullptr);
			ResponsePacket rsp;
			if (split) appendBlock(in, wire.substr(0, split));
			ASSERT_EQ(Buffer::PACKET_LESS, parse(in, rsp));
			appendBlock(in, wire.substr(split));
			ASSERT_EQ(Buffer::PACKET_FULL, parse(in, rsp));
			EXPECT_EQ(req.iRequestId, rsp.iRequestId);
			EXPECT_EQ(req.context, rsp.context);
			EXPECT_EQ(wire, std::string(rsp.sBuffer.begin(), rsp.sBuffer.end()));
			EXPECT_TRUE(in.empty());
		}
	}
}

TEST(ResponseDecode, RejectInvalidLengthVersionAndPacketType)
{
	for (UInt32 length : {UInt32(0), UInt32(4), UInt32(0xffffffff)})
	{
		Buffer in(nullptr);
		ResponsePacket rsp;
		UInt32 net = htonl(length);
		in.addBuffer(reinterpret_cast<const char*>(&net), 4);
		EXPECT_THROW(ProxyProtocol::tarsResponseLen(in, rsp, 0, 1024), TarsDecodeException);
		EXPECT_EQ(4u, in.getBufferLength());
	}
	for (bool badVersion : {false, true})
	{
		auto packet = response(badVersion ? 99 : TARSVERSION);
		if (!badVersion) packet.cPacketType = 9;
		auto wire = encodeFrame(packet);
		for (Parse parse : {ProxyProtocol::tarsResponse, ProxyProtocol::totalResponse})
		{
			Buffer in(nullptr);
			ResponsePacket rsp;
			in.addBuffer(wire.data(), 20);
			EXPECT_THROW(parse(in, rsp), TarsDecodeException);
			EXPECT_EQ(20u, in.getBufferLength());
			in.addBuffer(wire.data()+20, wire.size()-20);
			EXPECT_THROW(parse(in, rsp), TarsDecodeException);
		}
	}
}

TEST(ResponseDecode, MalformedBodyCannotReadNextFrame)
{
	auto wire = encodeFrame(response(TARSVERSION));
	auto shortFrame = wire.substr(0, 12);
	UInt32 length = htonl(12);
	memcpy(&shortFrame[0], &length, 4);
	Buffer in(nullptr);
	in.addBuffer(shortFrame + wire);
	ResponsePacket rsp;
	EXPECT_THROW(ProxyProtocol::tarsResponse(in, rsp), TarsDecodeException);
#ifdef TEST_DIRECT_RESPONSE
	ASSERT_EQ(shortFrame + wire, in.getBuffersString());
	ASSERT_TRUE(in.moveHeader(shortFrame.size()));
#endif
	ASSERT_EQ(wire, in.getBuffersString());
	ResponsePacket next;
	EXPECT_EQ(Buffer::PACKET_FULL, ProxyProtocol::tarsResponse(in, next));
	EXPECT_EQ(0u, in.getBufferLength());
}

// Simulate a custom reader that hides the vector overload.
struct RawReader : BufferReader
{
	bool called = false;
	void readBuf(void* dest, size_t n)
	{
		called = true;
		BufferReader::readBuf(dest, n);
	}
};

TEST(ResponseDecode, ByteArrayCursorAndCustomReader)
{
	const char encoded[] = {13, 0, 0, 3, 'x', 0, 'y', 16, 42};
	TarsInputStream<RawReader> custom;
	custom.setBuffer(encoded, sizeof(encoded));
	std::vector<char> bytes;
	custom.read(bytes, 0);
	EXPECT_TRUE(custom.called);
	EXPECT_EQ(std::string("x\0y", 3), std::string(bytes.begin(), bytes.end()));
	TarsInputStream<MapBufferReader> mapped;
	mapped.setBuffer(encoded, sizeof(encoded));
	mapped.read(bytes, 0);
	Char next = 0;
	mapped.read(next, 1);
	EXPECT_EQ(42, next);
	EXPECT_TRUE(mapped.hasEnd());
}

TEST(ResponseDecode, EmptyTruncatedAndLegacyByteLists)
{
	TarsInputStream<BufferReader> is;
	std::vector<char> bytes(10, 'z');
	const char empty[] = {13, 0, 12};
	is.setBuffer(empty, sizeof(empty));
	is.read(bytes, 0);
	EXPECT_TRUE(bytes.empty());
	const char truncated[] = {13, 0, 0, 3, 'a'};
	is.setBuffer(truncated, sizeof(truncated));
	EXPECT_THROW(is.read(bytes, 0), TarsDecodeException);
	const char legacy[] = {9, 0, 2, 0, 'a', 0, 'b'};
	is.setBuffer(legacy, sizeof(legacy));
	is.read(bytes, 0);
	EXPECT_EQ("ab", std::string(bytes.begin(), bytes.end()));
}
TEST(ResponseDecode, ScalarWireFormatAndUnalignedRead)
{
	TarsOutputStream<BufferWriter> os;
	os.write(Short(0x1234), 0);
	os.write(Int32(0x12345678), 1);
	os.write(Int64(0x0102030405060708LL), 2);
	os.write(Float(1), 3);
	os.write(Double(1), 4);
	const unsigned char expected[] = {
		0x01,0x12,0x34, 0x12,0x12,0x34,0x56,0x78,
		0x23,1,2,3,4,5,6,7,8, 0x34,0x3f,0x80,0,0,
		0x45,0x3f,0xf0,0,0,0,0,0,0
	};
	ASSERT_EQ(sizeof(expected), os.getLength());
	EXPECT_EQ(0, memcmp(expected, os.getBuffer(), sizeof(expected)));
	for (size_t pad = 0; pad < 8; ++pad)
	{
		std::string storage(pad, 'x');
		storage.append(os.getBuffer(), os.getLength());
		TarsInputStream<BufferReader> is;
		is.setBuffer(storage.data()+pad, os.getLength());
		Short a; Int32 b; Int64 c; Float d; Double e;
		is.read(a, 0); is.read(b, 1); is.read(c, 2); is.read(d, 3); is.read(e, 4);
		EXPECT_EQ(0x1234, a);
		EXPECT_EQ(0x12345678, b);
		EXPECT_EQ(0x0102030405060708LL, c);
		EXPECT_EQ(1, d);
		EXPECT_EQ(1, e);
	}
}

TEST(ResponseDecode, LargeAndEmptyResponsesOwnPayloadAfterReuse)
{
	for (size_t size : {0u, 65536u})
	{
		auto original = response(TARSVERSION);
		original.sBuffer.assign(size, 'x');
		Buffer in(nullptr);
		const auto wire = encodeFrame(original);
		in.addBuffer(wire);
		ResponsePacket rsp;
		ASSERT_EQ(Buffer::PACKET_FULL, ProxyProtocol::tarsResponse(in, rsp));
		in.addBuffer(std::string(wire.size(), 'y'));
		EXPECT_TRUE(original == rsp);
	}
}

TEST(ResponseDecode, RejectInvalidReturnCodeOnCompleteFrame)
{
	auto packet = response(TARSVERSION);
	packet.iRet = TARSSERVERUNKNOWNERR - 1;
	Buffer in(nullptr);
	in.addBuffer(encodeFrame(packet));
	ResponsePacket rsp;
	EXPECT_THROW(ProxyProtocol::tarsResponse(in, rsp), TarsDecodeException);
}

}

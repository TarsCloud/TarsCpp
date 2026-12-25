#include "servant/AppProtocol.h"
#include "gtest/gtest.h"
#include <cstring>
#if TARGET_PLATFORM_LINUX || TARGET_PLATFORM_IOS
#include "util/tc_transceiver.h"
#include <cerrno>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace
{
using namespace tars;
using Buffer = TC_NetWorkBuffer;
using Parse = Buffer::PACKET_TYPE (*)(Buffer&, ResponsePacket&);

TEST(CompactInteger, SignExtendsWireBytes)
{
	// The wire byte is signed even when the host defaults to unsigned char.
	for (int value = -128; value <= 127; ++value)
	{
		const char byte = static_cast<char>(value);
		const char data[] = {0, byte, 0x10, byte, 0x20, byte};
		TarsInputStream<BufferReader> in;
		in.setBuffer(data, sizeof(data));
		Short s = 0;
		Int32 i = 0;
		Int64 l = 0;
		in.read(s, 0);
		in.read(i, 1);
		in.read(l, 2);
		EXPECT_EQ(value, s);
		EXPECT_EQ(value, i);
		EXPECT_EQ(value, l);
	}
}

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

template<class Packet>
void expectSegmentedEncoding(Packet packet)
{
	const auto wire = encodeFrame(packet);
	const auto* payload = packet.sBuffer.data();
	auto segments = ProxyProtocol::encodeSegments(packet);
	ASSERT_NE(nullptr, segments[1]);
	EXPECT_EQ(payload, segments[1]->buffer());
	std::string joined;
	for (const auto& segment : segments)
		if (segment)
			joined.append(segment->buffer(), segment->length());
	EXPECT_EQ(wire, joined);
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

TEST(ResponseDecode, RequestSliceSurvivesReceiveBufferCompaction)
{
	RequestPacket request;
	request.iVersion = TARSVERSION;
	request.sBuffer.assign(128, 'a');
	const auto wire = encodeFrame(request);
	Buffer in(nullptr);
	auto block = in.getOrCreateBuffer(1, wire.size() + 4);
	block->addBuffer(wire + "tail");
	in.addLength(wire.size() + 4);

	Buffer::BufferSlice slice;
	std::vector<char> copied;
	ASSERT_EQ(Buffer::PACKET_FULL, AppProtocol::parseSlice(in, slice, copied));
	ASSERT_TRUE(static_cast<bool>(slice));
	EXPECT_TRUE(copied.empty());
	auto next = in.getOrCreateBuffer(8, 16);
	ASSERT_NE(block, next);
	next->addBuffer("bbbbbbbb", 8);
	in.addLength(8);
	EXPECT_EQ(wire.substr(sizeof(UInt32)), std::string(slice.data, slice.size));
	EXPECT_EQ("tailbbbbbbbb", in.getBuffersString());

	Buffer fragmented(nullptr);
	appendBlock(fragmented, wire.substr(0, 10));
	appendBlock(fragmented, wire.substr(10));
	ASSERT_EQ(Buffer::PACKET_FULL, AppProtocol::parseSlice(fragmented, slice, copied));
	EXPECT_FALSE(static_cast<bool>(slice));
	EXPECT_EQ(wire.substr(sizeof(UInt32)), std::string(copied.begin(), copied.end()));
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

TEST(ResponseDecode, TupValidatesLegacyByteListBeforeForwarding)
{
	for (bool invalidElement : {false, true})
	{
		TarsOutputStream<BufferWriter> out;
		out.write(Short(TUPVERSION), 1);
		out.write(Char(TARSNORMAL), 2);
		out.write(Int32(0), 3);
		out.write(Int32(42), 4);
		out.write(std::string("servant"), 5);
		out.write(std::string("function"), 6);
		if (invalidElement)
			out.write(std::vector<Int32>{40000}, 7);
		else
			out.write<Char, std::allocator<Char>>(std::vector<Char>{'a', 0, 'b'}, 7);
		out.write(Int32(0), 8);
		out.write(std::map<std::string, std::string>{}, 9);
		out.write(std::map<std::string, std::string>{}, 10);
		const UInt32 length = htonl(static_cast<UInt32>(out.getLength() + sizeof(UInt32)));
		std::string wire(reinterpret_cast<const char*>(&length), sizeof(length));
		wire.append(out.getBuffer(), out.getLength());

		Buffer in(nullptr);
		appendBlock(in, wire.substr(0, 12));
		appendBlock(in, wire.substr(12));
		ResponsePacket rsp;
		if (invalidElement)
		{
			EXPECT_THROW(ProxyProtocol::totalResponse(in, rsp), TarsDecodeException);
			EXPECT_EQ(wire.size(), in.getBufferLength());
		}
		else
		{
			ASSERT_EQ(Buffer::PACKET_FULL, ProxyProtocol::totalResponse(in, rsp));
			EXPECT_EQ(42, rsp.iRequestId);
			EXPECT_EQ(wire, std::string(rsp.sBuffer.begin(), rsp.sBuffer.end()));
		}
	}
}

TEST(ResponseDecode, SegmentedResponseReadsAcrossEveryByte)
{
	auto packet = response(JSONVERSION);
	packet.sResultDesc.assign(300, 'x');
	packet.sBuffer.assign(400, 'y');
	packet.context["large"] = std::string(512, 'z');
	const auto wire = encodeFrame(packet);
	for (Parse parse : {ProxyProtocol::jsonResponse, ProxyProtocol::totalResponse})
	{
		Buffer in(nullptr);
		for (char byte : wire)
			appendBlock(in, std::string(1, byte));
		ResponsePacket rsp;
		EXPECT_EQ(Buffer::PACKET_FULL, parse(in, rsp));
		EXPECT_TRUE(packet == rsp);
		EXPECT_TRUE(in.empty());
	}
}

TEST(ResponseDecode, SegmentedEncodingRetainsWireBytesAndMovesPayload)
{
	auto rsp = response(TARSVERSION);
	rsp.sBuffer.assign(65536, 'r');
	expectSegmentedEncoding(rsp);

	RequestPacket request;
	request.iVersion = TUPVERSION;
	request.sServantName = "Service";
	request.sFuncName = "echo";
	request.context["k"] = std::string(300, 'v');
	request.sBuffer.assign(65536, 't');
	expectSegmentedEncoding(request);
}

#if TARGET_PLATFORM_LINUX || TARGET_PLATFORM_IOS
class TestTcpTransceiver : public TC_TCPTransceiver
{
public:
	TestTcpTransceiver(TC_Epoller* epoller, const TC_Endpoint& endpoint, int socket)
		: TC_TCPTransceiver(epoller, endpoint)
	{
		_fd = socket;
		_isServer = true;
		_connStatus = eConnected;
		_onRequestCallback = [](TC_Transceiver*) {};
	}

	~TestTcpTransceiver()
	{
		if (isValid())
			::close(_fd);
		_fd = -1;
	}
};

TEST(ResponseDecode, SegmentedSendResumesAcrossPartialWriteAndKeepsOrder)
{
	int descriptors[2];
	ASSERT_EQ(0, ::socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors));
	TC_Socket::setblock(descriptors[0], false);
	TC_Socket::setblock(descriptors[1], false);
	const auto closePeer = [](int* fd) { ::close(*fd); };
	std::unique_ptr<int, decltype(closePeer)> peer(&descriptors[1], closePeer);
	TC_Epoller epoller;
	TC_Endpoint endpoint;
	endpoint.parse("tcp -h 127.0.0.1 -p 12345");
	TestTcpTransceiver transceiver(&epoller, endpoint, descriptors[0]);
	int capacity = 4096;
	ASSERT_EQ(0, ::setsockopt(descriptors[0], SOL_SOCKET, SO_SNDBUF, &capacity, sizeof(capacity)));

	auto packet = response(TARSVERSION);
	packet.sBuffer.assign(1024 * 1024, 'p');
	const auto wire = encodeFrame(packet);
	auto segments = ProxyProtocol::encodeSegments(packet);
	TC_Socket::addr_type address;
	ASSERT_EQ(TC_Transceiver::eRetFull, transceiver.sendRequest(segments, address));
	EXPECT_EQ(nullptr, segments[0]);
	EXPECT_EQ(nullptr, segments[1]);
	EXPECT_EQ(nullptr, segments[2]);

	auto next = response(TARSVERSION);
	next.sBuffer.assign(65536, 'q');
	const auto nextWire = encodeFrame(next);
	auto nextSegments = ProxyProtocol::encodeSegments(next);
	EXPECT_EQ(TC_Transceiver::eRetNotSend, transceiver.sendRequest(nextSegments, address));
	ASSERT_NE(nullptr, nextSegments[0]);

	std::string received;
	bool nextAccepted = false;
	for (int attempt = 0; attempt < 2000 && received.size() < wire.size() + nextWire.size(); ++attempt)
	{
		char bytes[8192];
		ssize_t count;
		while ((count = ::recv(*peer, bytes, sizeof(bytes), 0)) > 0)
			received.append(bytes, static_cast<size_t>(count));
		ASSERT_LT(count, 0);
		ASSERT_TRUE(errno == EAGAIN || errno == EWOULDBLOCK);
		transceiver.doRequest();
		if (!nextAccepted && transceiver.getSendBuffer().empty())
		{
			const auto status = transceiver.sendRequest(nextSegments, address);
			ASSERT_TRUE(status == TC_Transceiver::eRetFull || status == TC_Transceiver::eRetOk);
			nextAccepted = true;
		}
	}
	EXPECT_TRUE(nextAccepted);
	EXPECT_EQ(wire + nextWire, received);
	EXPECT_TRUE(transceiver.getSendBuffer().empty());
}

TEST(ResponseDecode, BatchSendCoalescesAndFlushesInOrder)
{
	int descriptors[2];
	ASSERT_EQ(0, ::socketpair(AF_UNIX, SOCK_STREAM, 0, descriptors));
	TC_Socket::setblock(descriptors[0], false);
	TC_Socket::setblock(descriptors[1], false);
	const auto closePeer = [](int* fd) { ::close(*fd); };
	std::unique_ptr<int, decltype(closePeer)> peer(&descriptors[1], closePeer);
	TC_Epoller epoller;
	TC_Endpoint endpoint;
	endpoint.parse("tcp -h 127.0.0.1 -p 12345");
	TestTcpTransceiver transceiver(&epoller, endpoint, descriptors[0]);

	TC_Socket::addr_type address;
	std::string expected;
	{
		TC_Transceiver::BatchSendGuard guard(&transceiver, true);
		for (int i = 0; i < 60; ++i)
		{
			auto buff = TC_NetWorkBuffer::Buffer::makePooled();
			const std::string msg = "msg-" + std::to_string(i) + ";";
			buff->addBuffer(msg);
			expected += msg;
			const auto st = transceiver.sendRequest(buff, address);
			ASSERT_TRUE(st == TC_Transceiver::eRetOk || st == TC_Transceiver::eRetFull);
		}
	}

	std::string received;
	for (int attempt = 0; attempt < 200 && received.size() < expected.size(); ++attempt)
	{
		char bytes[4096];
		ssize_t count;
		while ((count = ::recv(*peer, bytes, sizeof(bytes), 0)) > 0)
			received.append(bytes, static_cast<size_t>(count));
		if (received.size() < expected.size())
			transceiver.doRequest();
	}
	EXPECT_EQ(expected, received);
	EXPECT_TRUE(transceiver.getSendBuffer().empty());
}
#endif

TEST(ResponseDecode, PreflightRecognizesIncompleteBuiltInFrames)
{
	const auto wire = encodeFrame(response(TARSVERSION));
	Buffer in(nullptr);
	const response_protocol builtin = ProxyProtocol::tarsResponse;
	const response_protocol custom = [](Buffer& buffer, ResponsePacket& rsp) {
		return ProxyProtocol::tarsResponse(buffer, rsp);
	};
	appendBlock(in, wire.substr(0, 20));
	EXPECT_TRUE(ProxyProtocol::isIncompleteResponse(in, builtin));
	EXPECT_FALSE(ProxyProtocol::isIncompleteResponse(in, custom));
	EXPECT_EQ(20u, in.getBufferLength());
	appendBlock(in, wire.substr(20));
	EXPECT_FALSE(ProxyProtocol::isIncompleteResponse(in, builtin));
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
	for (Parse parse : {ProxyProtocol::tarsResponse, ProxyProtocol::totalResponse})
	{
		for (size_t split : {size_t(0), size_t(8)})
		{
			Buffer in(nullptr);
			if (split) appendBlock(in, shortFrame.substr(0, split));
			appendBlock(in, shortFrame.substr(split) + wire);
			ResponsePacket rsp;
			EXPECT_THROW(parse(in, rsp), TarsDecodeException);
			ASSERT_EQ(wire, in.getBuffersString());
			ResponsePacket next;
			EXPECT_EQ(Buffer::PACKET_FULL, parse(in, next));
			EXPECT_TRUE(in.empty());
		}
	}
}

TEST(ResponseDecode, MapDecodingKeepsFirstDuplicateKey)
{
	TarsOutputStream<BufferWriter> out;
	const char head = TarsHeadeMap;
	out.writeBuf(&head, 1);
	out.write(Int32(2), 0);
	const std::string key(128, 'k');
	const std::string first(128, 'a');
	out.write(key, 0);
	out.write(first, 1);
	out.write(key, 0);
	out.write(std::string(128, 'b'), 1);
	out.write(Int32(42), 1);

	TarsInputStream<BufferReader> in;
	std::map<std::string, std::string> ordered;
	std::unordered_map<std::string, std::string> unordered;
	in.setBuffer(out.getBuffer(), out.getLength());
	in.read(ordered, 0);
	in.reset();
	in.read(unordered, 0);
	ASSERT_EQ(1u, ordered.size());
	ASSERT_EQ(1u, unordered.size());
	EXPECT_EQ(first, ordered.at(key));
	EXPECT_EQ(first, unordered.at(key));
	Int32 next = 0;
	in.read(next, 1);
	EXPECT_EQ(42, next);
}

TEST(ResponseDecode, FixedArrayRejectsOversizedListBeforeWriting)
{
	TarsOutputStream<BufferWriter> out;
	const Int32 encoded[] = {1, 2, 3, 4, 5};
	out.write(encoded, UInt32(5), uint8_t(0));
	TarsInputStream<BufferReader> in;
	in.setBuffer(out.getBuffer(), out.getLength());
	Int32 decoded[] = {-1, -1, -1, -1};
	UInt32 decodedLength = 0;
	EXPECT_THROW(in.read(decoded, 4, decodedLength, 0), TarsDecodeInvalidValue);
	EXPECT_EQ(0u, decodedLength);
	for (Int32 value : decoded)
		EXPECT_EQ(-1, value);
}

TEST(ResponseDecode, FixedArrayAcceptsCapacitySizedList)
{
	TarsOutputStream<BufferWriter> out;
	const Int32 encoded[] = {1, 2, 3, 4};
	out.write(encoded, UInt32(4), uint8_t(0));
	out.write(Int32(42), 1);
	TarsInputStream<BufferReader> in;
	in.setBuffer(out.getBuffer(), out.getLength());
	Int32 decoded[] = {0, 0, 0, 0};
	UInt32 decodedLength = 0;
	in.read(decoded, 4, decodedLength, 0);
	EXPECT_EQ(4u, decodedLength);
	for (size_t i = 0; i < 4; ++i)
		EXPECT_EQ(encoded[i], decoded[i]);
	Int32 next = 0;
	in.read(next, 1);
	EXPECT_EQ(42, next);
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

TEST(ResponseDecode, TagLookupKeepsCursorForMissingAndTruncatedFields)
{
	TarsOutputStream<BufferWriter> out;
	out.write(Int32(15), 15);
	out.write(Int32(42), 255);
	const char end = TarsHeadeStructEnd;
	out.writeBuf(&end, 1);
	TarsInputStream<BufferReader> in;
	in.setBuffer(out.getBuffer(), out.getLength());
	Int32 value = -1;
	in.read(value, 14, false);
	EXPECT_EQ(-1, value);
	EXPECT_EQ(0u, in.tellp());
	in.read(value, 15);
	EXPECT_EQ(15, value);
	EXPECT_EQ(3u, in.tellp());
	in.read(value, 255);
	EXPECT_EQ(42, value);
	in.read(value, 0, false);
	EXPECT_EQ(42, value);
	EXPECT_EQ(out.getLength() - 1, in.tellp());
	in.skipToStructEnd();
	EXPECT_TRUE(in.hasEnd());

	in.setBuffer(out.getBuffer(), 1);
	in.read(value, 15, false);
	EXPECT_EQ(42, value);
	EXPECT_EQ(0u, in.tellp());
	EXPECT_THROW(in.read(value, 15), TarsDecodeRequireNotExist);
}

TEST(ResponseDecode, Int32ListFastPathKeepsAcceptedWireEncodings)
{
	TarsOutputStream<BufferWriter> out;
	const std::vector<Int32> values{0, -100, -300, 40000, -70000};
	out.write(values, 0);
	out.write(Int32(42), 1);
	TarsInputStream<BufferReader> in;
	in.setBuffer(out.getBuffer(), out.getLength());
	std::vector<Int32> decoded;
	in.read(decoded, 0);
	EXPECT_EQ(values, decoded);
	Int32 next = 0;
	in.read(next, 1);
	EXPECT_EQ(42, next);

	const char extended[] = {9, 0, 1, static_cast<char>(0xf0), 0, 7};
	in.setBuffer(extended, sizeof(extended));
	in.read(decoded, 0);
	EXPECT_EQ(std::vector<Int32>{7}, decoded);
	const char truncated[] = {9, 0, 1, 2, 0, 1};
	in.setBuffer(truncated, sizeof(truncated));
	EXPECT_THROW(in.read(decoded, 0), TarsDecodeException);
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

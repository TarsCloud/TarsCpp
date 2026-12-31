#include "servant/WebSocketProtocol.h"
#include "gtest/gtest.h"

using namespace tars;

namespace
{

class TestWebSocketProtocol : public WebSocketProtocol
{
public:
    using WebSocketProtocol::parseBin;
    using WebSocketProtocol::parseDataHeader;
};

std::vector<char> extendedFrame(uint64_t payloadSize)
{
    std::vector<char> frame(14, 0);
    frame[0] = static_cast<char>(0x82);
    frame[1] = static_cast<char>(0xff);
    for (size_t i = 0; i < sizeof(payloadSize); ++i)
    {
        frame[9 - i] = static_cast<char>((payloadSize >> (i * 8)) & 0xff);
    }
    return frame;
}

vector<char> maskedFrame(unsigned char opcode, bool fin, const string &payload)
{
    const unsigned char mask[] = {0x12, 0x34, 0x56, 0x78};
    vector<char> frame;
    frame.push_back(static_cast<char>((fin ? 0x80 : 0x00) | opcode));
    frame.push_back(static_cast<char>(0x80 | payload.size()));
    frame.insert(frame.end(), mask, mask + sizeof(mask));
    for (size_t i = 0; i < payload.size(); ++i)
    {
        frame.push_back(payload[i] ^ mask[i % sizeof(mask)]);
    }
    return frame;
}

}

TEST(WebSocketProtocolTest, RejectsWrappedPayloadLength)
{
    const uint64_t invalidSizes[] = {0xffffffffULL, 0x100000000ULL};
    for (size_t i = 0; i < sizeof(invalidSizes) / sizeof(invalidSizes[0]); ++i)
    {
        const std::vector<char> frame = extendedFrame(invalidSizes[i]);
        TC_NetWorkBuffer in(NULL);
        in.addBuffer(frame);

        size_t expectedSize = 0;
        uint64_t payloadSize = 0;
        size_t masksOffset = 0;
        size_t startLength = 0;
        bool multiFrame = false;

        EXPECT_EQ(WebSocketProtocol::eUndefinedFailure,
                  TestWebSocketProtocol::parseDataHeader(in, expectedSize, payloadSize,
                                                         masksOffset, startLength, multiFrame));
    }
}

TEST(WebSocketProtocolTest, RejectsBinaryBeforeHandshake)
{
    const std::vector<char> frame = extendedFrame(0x100000000ULL);
    TC_NetWorkBuffer in(NULL);
    in.addBuffer(frame);
    std::vector<char> out;

    EXPECT_EQ(TC_NetWorkBuffer::PACKET_ERR, WebSocketProtocol::parse(in, out));
    EXPECT_TRUE(out.empty());
}

TEST(WebSocketProtocolTest, AcceptsOrdinaryMaskedPayload)
{
    const char frame[] = {
        static_cast<char>(0x82), static_cast<char>(0x82),
        1, 2, 3, 4,
        static_cast<char>('h' ^ 1), static_cast<char>('i' ^ 2)
    };
    TC_NetWorkBuffer in(NULL);
    in.addBuffer(frame, sizeof(frame));
    std::vector<char> out;

    ASSERT_EQ(TC_NetWorkBuffer::PACKET_FULL, TestWebSocketProtocol::parseBin(in, out));
    ASSERT_EQ(2U, out.size());
    EXPECT_EQ('h', out[0]);
    EXPECT_EQ('i', out[1]);
}

TEST(WebSocketProtocolTest, PreservesSuccessfulHandshake)
{
    TC_HttpRequest request;
    request.setHeader("Sec-WebSocket-Version", "13");
    request.setHeader("Sec-WebSocket-Key", "dGhlIHNhbXBsZSBub25jZQ==");
    std::string response;

    ASSERT_EQ(WebSocketProtocol::eSuccess, WebSocketProtocol::processHandshake(request, response));
    EXPECT_NE(std::string::npos, response.find("HTTP/1.1 101 Switching Protocols"));
    EXPECT_NE(std::string::npos, response.find("Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo="));
}

TEST(WebSocketProtocolTest, ParsesOrdinaryMaskedMessage)
{
    TC_NetWorkBuffer in(NULL);
    vector<char> out;
    vector<char> frame = maskedFrame(0x2, true, "payload");
    in.addBuffer(frame);

    EXPECT_EQ(TC_NetWorkBuffer::PACKET_FULL, TestWebSocketProtocol::parseBin(in, out));
    EXPECT_EQ(vector<char>({'p', 'a', 'y', 'l', 'o', 'a', 'd'}), out);
    EXPECT_EQ(0u, in.getBufferLength());
}

TEST(WebSocketProtocolTest, ReassemblesFragmentsOutsideWireBuffer)
{
    TC_NetWorkBuffer in(NULL);
    vector<char> out;
    vector<char> first = maskedFrame(0x1, false, "hel");
    in.addBuffer(first);

    EXPECT_EQ(TC_NetWorkBuffer::PACKET_LESS, TestWebSocketProtocol::parseBin(in, out));
    EXPECT_EQ(0u, in.getBufferLength());

    vector<char> ping = maskedFrame(0x9, true, "");
    in.addBuffer(ping);
    EXPECT_EQ(TC_NetWorkBuffer::PACKET_LESS, TestWebSocketProtocol::parseBin(in, out));
    EXPECT_EQ(0u, in.getBufferLength());

    vector<char> last = maskedFrame(0x0, true, "lo");
    in.addBuffer(last);
    EXPECT_EQ(TC_NetWorkBuffer::PACKET_FULL, TestWebSocketProtocol::parseBin(in, out));
    EXPECT_EQ(vector<char>({'h', 'e', 'l', 'l', 'o'}), out);

    // Consecutive message on the same buffer after fragment reassembly
    vector<char> next = maskedFrame(0x2, true, "ok");
    in.addBuffer(next);
    EXPECT_EQ(TC_NetWorkBuffer::PACKET_FULL, TestWebSocketProtocol::parseBin(in, out));
    EXPECT_EQ(vector<char>({'o', 'k'}), out);
}

TEST(WebSocketProtocolTest, ReassemblesCoalescedFragmentsInSingleBuffer)
{
    TC_NetWorkBuffer in(NULL);
    vector<char> out;
    in.addBuffer(maskedFrame(0x1, false, "foo"));
    in.addBuffer(maskedFrame(0x9, true, "p"));
    in.addBuffer(maskedFrame(0x0, true, "bar"));

    EXPECT_EQ(TC_NetWorkBuffer::PACKET_FULL, TestWebSocketProtocol::parseBin(in, out));
    EXPECT_EQ(vector<char>({'f', 'o', 'o', 'b', 'a', 'r'}), out);
    EXPECT_EQ(0u, in.getBufferLength());
}

TEST(WebSocketProtocolTest, RejectsOversizedDeclaredFrame)
{
    TC_NetWorkBuffer in(NULL);
    vector<char> out;
    vector<char> header(10, 0);
    header[0] = static_cast<char>(0x82);
    header[1] = static_cast<char>(0xFF);

    uint64_t payloadSize = WebSocketProtocol::iMaxFramePayloadSize + 1;
    for (size_t i = 0; i < 8; ++i)
    {
        header[9 - i] = static_cast<char>(payloadSize & 0xFF);
        payloadSize >>= 8;
    }
    in.addBuffer(header);

    EXPECT_EQ(TC_NetWorkBuffer::PACKET_ERR, TestWebSocketProtocol::parseBin(in, out));
}

TEST(WebSocketProtocolTest, RejectsExcessiveFragmentCount)
{
    TC_NetWorkBuffer in(NULL);
    vector<char> out;
    for (size_t i = 0; i < WebSocketProtocol::iMaxFragmentCount; ++i)
    {
        vector<char> frame = maskedFrame(i == 0 ? 0x2 : 0x0, false, "");
        in.addBuffer(frame);
        ASSERT_EQ(TC_NetWorkBuffer::PACKET_LESS, TestWebSocketProtocol::parseBin(in, out));
    }

    vector<char> last = maskedFrame(0x0, true, "");
    in.addBuffer(last);
    EXPECT_EQ(TC_NetWorkBuffer::PACKET_ERR, TestWebSocketProtocol::parseBin(in, out));
}

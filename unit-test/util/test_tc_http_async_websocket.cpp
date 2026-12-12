#include "gtest/gtest.h"
#include "util/tc_http_async.h"
#include "util/tc_base64.h"
#include "util/tc_sha.h"

using namespace tars;

namespace
{
struct Listener : TC_HttpAsync::WebSocketCallback
{
	int opens = 0, closes = 0;
	vector<string> errors;
	vector<pair<string, bool>> messages;

	void onOpen(uint32_t, const TC_HttpResponse &) override { ++opens; }
	void onMessage(uint32_t, const string &message, bool binary) override
	{
		messages.emplace_back(message, binary);
	}
	void onFailed(uint32_t, const string &error) override { errors.push_back(error); }
	void onClose(uint32_t) override { ++closes; }
};

class AsyncWebSocketTest : public testing::Test
{
protected:
	TC_Socket server, peer;
	TC_AutoPtr<Listener> listener = new Listener();
	TC_HttpAsync client;
	uint32_t id;
	uint16_t port;
	string response;

	void acceptClient(TC_Socket &socket)
	{
		SOCKET_LEN_TYPE len = 0;
		for (int i = 0; i < 300; ++i)
		{
			if (server.accept(socket, nullptr, len) != INVALID_SOCKET)
			{
				socket.setblock(true);
				return;
			}
			this_thread::sleep_for(chrono::milliseconds(10));
		}
		FAIL() << "Timed out waiting for local client";
	}

	void SetUp() override
	{
		server.createSocket();
		server.bind("127.0.0.1", 0);
		server.listen(1);
		server.setblock(false);
		string host;
		server.getSockName(host, port);
		client.setTimeout(500);
		client.start();
		id = client.doAsyncWebSocket("ws://127.0.0.1:" + to_string(port) + "/echo?q=1", listener);
		ASSERT_NO_FATAL_FAILURE(acceptClient(peer));
#if TARGET_PLATFORM_WINDOWS
		int timeout = 3000;
#else
		timeval timeout = {3, 0};
#endif
		peer.setSockOpt(SO_RCVTIMEO, &timeout, sizeof(timeout));
		string request;
		while (request.find("\r\n\r\n") == string::npos)
		{
			char data[1024];
			int n = peer.recv(data, sizeof(data));
			ASSERT_GT(n, 0);
			request.append(data, n);
		}
		EXPECT_EQ(0u, request.find("GET /echo?q=1 HTTP/1.1\r\n"));
		TC_HttpRequest http;
		ASSERT_TRUE(http.decode(request));
		string key = http.getHeader("Sec-WebSocket-Key");
		ASSERT_EQ(24u, key.size());
		key += "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
		auto hash = TC_SHA::sha1bin(key.data(), key.size());
		response = "HTTP/1.1 101 Switching Protocols\r\nConnection: keep-alive, Upgrade\r\n"
		           "Upgrade: websocket\r\nSec-WebSocket-Accept: " + TC_Base64::encode(hash.data(), hash.size()) + "\r\n\r\n";
	}

	void writeWire(const string &wire)
	{
		for (size_t i = 0; i < wire.size(); )
		{
			int n = peer.send(wire.data() + i, wire.size() - i);
			ASSERT_GT(n, 0);
			i += n;
		}
	}

	void expectMasked(int opcode, const string &payload)
	{
		string frame(6 + payload.size(), 0);
		for (size_t i = 0; i < frame.size(); )
		{
			int n = peer.recv(&frame[i], frame.size() - i);
			ASSERT_GT(n, 0);
			i += n;
		}
		EXPECT_EQ(128 + opcode, (unsigned char)frame[0]);
		EXPECT_EQ(128 + payload.size(), (unsigned char)frame[1]);
		for (size_t i = 0; i < payload.size(); ++i)
			EXPECT_EQ(payload[i], char(frame[6 + i] ^ frame[2 + i % 4]));
	}
};

TEST_F(AsyncWebSocketTest, UpgradeFramesAndClose)
{
	EXPECT_FALSE(client.sendWebSocket(id, "early"));
	writeWire(response.substr(0, 20));
	writeWire(response.substr(20) + string("\x01\x02hi\x89\x01!\x80\x01!\x82\x02\0x", 14));
	ASSERT_NO_FATAL_FAILURE(expectMasked(10, "!"));
	this_thread::sleep_for(chrono::milliseconds(700));
	ASSERT_TRUE(client.sendWebSocket(id, "hello"));
	ASSERT_TRUE(client.sendWebSocket(id, string("\0x", 2), true));
	ASSERT_TRUE(client.closeWebSocket(id));
	EXPECT_FALSE(client.sendWebSocket(id, "late"));
	expectMasked(1, "hello");
	expectMasked(2, string("\0x", 2));
	expectMasked(8, "\x03\xe8");
	writeWire("\x88\x02\x03\xe8");
	client.waitForAllDone(3000);
	EXPECT_EQ(1, listener->opens);
	EXPECT_EQ(1, listener->closes);
	EXPECT_TRUE(listener->errors.empty());
	ASSERT_EQ(2u, listener->messages.size());
	EXPECT_EQ(make_pair(string("hi!"), false), listener->messages[0]);
	EXPECT_EQ(make_pair(string("\0x", 2), true), listener->messages[1]);
}

TEST_F(AsyncWebSocketTest, RejectWrongAccept)
{
	response[response.size() - 6] ^= 1;
	writeWire(response);
	client.waitForAllDone(3000);
	EXPECT_EQ(0, listener->opens);
	EXPECT_EQ(1, listener->closes);
	EXPECT_EQ(1u, listener->errors.size());
}

TEST_F(AsyncWebSocketTest, RejectMaskedServerFrame)
{
	writeWire(response + "\x81\x81");
	client.waitForAllDone(3000);
	EXPECT_EQ(1, listener->opens);
	EXPECT_EQ(1, listener->closes);
	EXPECT_EQ(1u, listener->errors.size());
	EXPECT_TRUE(listener->messages.empty());
}

TEST_F(AsyncWebSocketTest, HandshakeTimeout)
{
	client.waitForAllDone(3000);
	EXPECT_EQ(0, listener->opens);
	EXPECT_EQ(1, listener->closes);
	ASSERT_EQ(1u, listener->errors.size());
	EXPECT_NE(string::npos, listener->errors.front().find("timeout"));
}

TEST_F(AsyncWebSocketTest, ExtendedLengthsAndPeerClose)
{
	string medium(126, 'a'), large(65536, 'b');
	writeWire(response + string("\x81\x7e\x00\x7e", 4) + medium +
	          string("\x82\x7f\x00\x00\x00\x00\x00\x01\x00\x00", 10) + large +
	          string("\x88\x02\x03\xe8", 4));
	expectMasked(8, "\x03\xe8");
	client.waitForAllDone(3000);
	EXPECT_EQ(1, listener->closes);
	EXPECT_TRUE(listener->errors.empty());
	ASSERT_EQ(2u, listener->messages.size());
	EXPECT_EQ(make_pair(medium, false), listener->messages[0]);
	EXPECT_EQ(make_pair(large, true), listener->messages[1]);
}

TEST_F(AsyncWebSocketTest, HttpAndWebSocketShareClient)
{
	struct HttpCallback : TC_HttpAsync::RequestCallback
	{
		string result;
		void onSucc(TC_HttpResponse &r) override { result = r.getContent(); }
		void onFailed(FAILED_CODE, const string &e) override { result = e; }
	};
	TC_AutoPtr<HttpCallback> http = new HttpCallback();
	TC_HttpAsync::RequestCallbackPtr callback = http;
	writeWire(response + "\x89\x01?");
	ASSERT_NO_FATAL_FAILURE(expectMasked(10, "?"));

	TC_HttpRequest request;
	request.setGetRequest("http://127.0.0.1:" + to_string(port) + "/");
	client.doAsyncRequest(request, callback);
	TC_Socket other;
	ASSERT_NO_FATAL_FAILURE(acceptClient(other));
	string reply = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";
	ASSERT_EQ((int)reply.size(), other.send(reply.data(), reply.size()));
	writeWire(string("\x88\x00", 2));
	expectMasked(8, "");
	client.waitForAllDone(3000);
	EXPECT_EQ("ok", http->result);
	EXPECT_TRUE(listener->errors.empty());
	EXPECT_EQ(1, listener->closes);
}
}

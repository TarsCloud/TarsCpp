#include "util/tc_http_async.h"
#include "util/tc_base64.h"
#include "util/tc_sha.h"
#include "util/tc_timeprovider.h"
#include <random>
#if TARS_SSL
#include <openssl/ssl.h>
#endif

namespace tars
{
namespace
{
const size_t maxMessage = 16 * 1024 * 1024;
enum Opcode { Continuation = 0, Text = 1, Binary = 2, Close = 8, Ping = 9, Pong = 10 };

string randomBytes(size_t size)
{
	std::random_device source;
	string bytes(size, 0);
	for (auto &c : bytes) c = static_cast<char>(source());
	return bytes;
}

bool validText(const string &s)
{
	for (size_t i = 0; i < s.size(); )
	{
		unsigned char c = s[i++];
		if (c < 128) continue;
		if (c < 0xc2 || c > 0xf4) return false;
		size_t count = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
		if (s.size() - i < count) return false;
		unsigned char next = s[i];
		if ((c == 0xe0 && next < 0xa0) || (c == 0xed && next >= 0xa0) ||
		    (c == 0xf0 && next < 0x90) || (c == 0xf4 && next >= 0x90)) return false;
		while (count--) if ((s[i++] & 0xc0) != 0x80) return false;
	}
	return true;
}

bool hasToken(const string &value, const string &token)
{
	for (const auto &part : TC_Common::sepstr<string>(value, ","))
		if (TC_Common::lower(TC_Common::trim(part)) == token) return true;
	return false;
}
}

class TC_HttpAsync::WebSocket
{
public:
	void prepareHandshake(TC_HttpRequest &request);
	bool decodeHandshake(TC_NetWorkBuffer &buff, TC_HttpResponse &response);
	static shared_ptr<TC_NetWorkBuffer::Buffer> encodeFrame(int opcode, const string &payload);
	bool decodeFrame(TC_NetWorkBuffer &buff, int &op, bool &fin, string &payload);

	WebSocketCallbackPtr callback;
	string accept;
	// Protected by TC_HttpAsync::_mutex. Only the network thread consumes frames.
	bool writable = false;
	deque<shared_ptr<TC_NetWorkBuffer::Buffer>> output;
	size_t queued = 0;

	// Network thread only.
	int64_t deadline = 0;
	bool started = false;
	bool upgraded = false;
	bool sentClose = false;
	bool peerClosed = false;
	bool done = false;
	int fragment = 0;
	string message;
};

void TC_HttpAsync::WebSocket::prepareHandshake(TC_HttpRequest &request)
{
	string key = TC_Base64::encode(randomBytes(16));
	request.setConnection("Upgrade");
	request.setHeader("Upgrade", "websocket");
	request.setHeader("Sec-WebSocket-Version", "13");
	request.setHeader("Sec-WebSocket-Key", key);
	key += "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
	auto hash = TC_SHA::sha1bin(key.data(), key.size());
	accept = TC_Base64::encode(hash.data(), hash.size());
}

bool TC_HttpAsync::WebSocket::decodeHandshake(TC_NetWorkBuffer &buff, TC_HttpResponse &response)
{
	const size_t available = buff.getBufferLength();
	string header = buff.getHeader<string>(min<size_t>(available, 16384));
	auto end = header.find("\r\n\r\n");
	if (end == string::npos && available < 16384) return false;
	if (end == string::npos || header.compare(0, 13, "HTTP/1.1 101 ") != 0)
		throw TC_HttpAsync_Exception("Expected WebSocket HTTP 101 response");
	header.resize(end + 4);
	response.decode(header);
	if (!hasToken(response.getHeader("Upgrade"), "websocket") ||
	    !hasToken(response.getHeader("Connection"), "upgrade") ||
	    response.getHeaderMulti("Sec-WebSocket-Accept").size() != 1 ||
	    response.getHeader("Sec-WebSocket-Accept") != accept ||
	    response.hasHeader("Sec-WebSocket-Extensions") ||
	    response.hasHeader("Sec-WebSocket-Protocol"))
		throw TC_HttpAsync_Exception("Invalid WebSocket upgrade headers");
	buff.moveHeader(header.size());
	return true;
}

shared_ptr<TC_NetWorkBuffer::Buffer> TC_HttpAsync::WebSocket::encodeFrame(int opcode, const string &payload)
{
	string header(1, char(0x80 | opcode));
	uint64_t length = payload.size();
	int bytes = length < 126 ? 0 : length <= 65535 ? 2 : 8;
	header += char(0x80 | (bytes == 0 ? length : bytes == 2 ? 126 : 127));
	while (bytes) header += char(length >> (8 * --bytes));
	const string mask = randomBytes(4);
	header += mask;
	auto frame = make_shared<TC_NetWorkBuffer::Buffer>();
	frame->addBuffer(header);
	frame->addBuffer(payload);
	for (size_t i = 0; i < length; ++i)
		frame->buffer()[header.size() + i] ^= mask[i % 4];
	return frame;
}

bool TC_HttpAsync::WebSocket::decodeFrame(TC_NetWorkBuffer &buff, int &op, bool &fin, string &payload)
{
	const size_t available = buff.getBufferLength();
	if (available < 2) return false;
	auto h = buff.getHeader<string>(min<size_t>(available, 10));
	op = h[0] & 15;
	fin = (h[0] & 0x80) != 0;
	const unsigned marker = (unsigned char)h[1];
	if ((h[0] & 0x70) || marker >= 128 || (op > Binary && op < Close) || op > Pong ||
	    (op >= Close && (!fin || marker > 125)) ||
	    (op < Close && ((op == Continuation) != (fragment != 0))))
		throw TC_HttpAsync_Exception("Invalid WebSocket frame");
	size_t offset = marker < 126 ? 2 : marker == 126 ? 4 : 10;
	if (available < offset) return false;
	uint64_t length = offset == 2 ? marker : 0;
	for (size_t i = 2; i < offset; ++i) length = (length << 8) | (unsigned char)h[i];
	if ((marker == 126 && length < 126) || (marker == 127 && length <= 65535) ||
	    (op < Close && length > maxMessage - message.size()))
		throw TC_HttpAsync_Exception("Invalid WebSocket frame length");
	if (available < offset + length) return false;
	buff.moveHeader(offset);
	buff.getHeader(length, payload);
	buff.moveHeader(length);
	if (op == Close)
	{
		if (length == 1) throw TC_HttpAsync_Exception("Invalid WebSocket close");
		if (length >= 2)
		{
			int code = (unsigned char)payload[0] * 256 + (unsigned char)payload[1];
			if (code < 1000 || code >= 5000 || (code >= 1015 && code < 3000) ||
			    code == 1004 || code == 1005 || code == 1006 || !validText(payload.substr(2)))
				throw TC_HttpAsync_Exception("Invalid WebSocket close code or reason");
		}
	}
	return true;
}

#if TARS_SSL
shared_ptr<TC_OpenSSL> TC_HttpAsync::AsyncRequest::webSocketSSL(const string &host)
{
	_ctx = _pHttpAsync->getCtx();
	if (!_ctx)
	{
		_ctx = TC_OpenSSL::newCtx("", "", "", false, "");
		if (!_ctx || !SSL_CTX_set_default_verify_paths(_ctx->ctx)) return nullptr;
	}
	auto ssl = TC_OpenSSL::newSSL(_ctx);
	return ssl && ssl->verifyServer(host) ? ssl : nullptr;
}
#endif

uint32_t TC_HttpAsync::doAsyncWebSocket(const string &url, WebSocketCallbackPtr callback)
{
	bool secure = url.compare(0, 6, "wss://") == 0;
	if ((!secure && url.compare(0, 5, "ws://") != 0) || !callback ||
	    url.find_first_of(" \r\n\t#") != string::npos || url.find('\0') != string::npos)
		throw TC_HttpAsync_Exception("Invalid WebSocket URL or callback");
#if !TARS_SSL
	if (secure) throw TC_HttpAsync_Exception("wss requires TARS_SSL");
#endif
	TC_HttpRequest request;
	request.setGetRequest("http" + url.substr(2));
	string host;
	uint32_t port;
	request.getHostPort(host, port);
	const auto &portText = request.getURL().getPort();
	if (host.empty() || portText.size() > 5 || portText.find_first_not_of("0123456789") != string::npos ||
	    !port || port > 65535)
		throw TC_HttpAsync_Exception("Invalid WebSocket endpoint");

	AsyncRequestPtr req = new AsyncRequest();
	req->_ws = make_shared<WebSocket>();
	req->_ws->callback = callback;
	req->_ws->prepareHandshake(request);
	req->setHttpAsync(this);
	RequestCallbackPtr unused;
	TC_Endpoint ep(host, port, _data->getTimeout(), secure ? TC_Endpoint::SSL : TC_Endpoint::TCP);
	req->initialize(&_epoller, ep, request, unused);
	if (_bindAddr.first) req->setBindAddr(_bindAddr);
	uint32_t id = _data->generateId();
	{
		lock_guard<mutex> lock(_mutex);
		if (_wsStopped) throw TC_HttpAsync_Exception("HTTP client stopped");
		while (_webSockets.count(id)) id = _data->generateId();
		req->setUniqId(id);
		_webSockets.emplace(id, req);
		_wsEvents.push_back(id);
	}
	_epoller.notify();
	return id;
}

bool TC_HttpAsync::sendWebSocket(uint32_t id, const string &message, bool binary)
{
	if (message.size() > maxMessage || (!binary && !validText(message))) return false;
	return queueWebSocket(id, binary ? Binary : Text, message);
}

bool TC_HttpAsync::closeWebSocket(uint32_t id)
{
	return queueWebSocket(id, Close, string("\x03\xe8", 2));
}

bool TC_HttpAsync::queueWebSocket(uint32_t id, int opcode, const string &payload)
{
	auto frame = WebSocket::encodeFrame(opcode, payload);
	{
		lock_guard<mutex> lock(_mutex);
		auto it = _webSockets.find(id);
		if (it == _webSockets.end()) return false;
		auto &ws = *it->second->_ws;
		if (_wsStopped) return false;
		if (!ws.writable) return opcode == Pong; // Already closing, ignore late pings.
		if (opcode == Close)
		{
			ws.writable = false;
			// Bound the entire close, including time waiting for pending writes.
			ws.deadline = TNOWMS + 5000;
		}
		else if (ws.queued + frame->length() > 2 * maxMessage || ws.output.size() >= 4096) return false;
		if (ws.output.empty()) _wsEvents.push_back(id);
		ws.queued += frame->length();
		ws.output.push_back(frame);
	}
	_epoller.notify();
	return true;
}

void TC_HttpAsync::processWebSockets()
{
	deque<uint32_t> events;
	{
		lock_guard<mutex> lock(_mutex);
		events.swap(_wsEvents);
	}
	for (auto id : events)
	{
		AsyncRequestPtr req;
		{
			lock_guard<mutex> lock(_mutex);
			auto it = _webSockets.find(id);
			if (it == _webSockets.end()) continue;
			req = it->second;
		}
		auto &ws = *req->_ws;
		if (ws.done) continue;
		try
		{
			if (!ws.started)
			{
				ws.started = true;
				ws.deadline = TNOWMS + _data->getTimeout();
				req->trans()->connect();
			}
			else req->flushWebSocket();
		}
		catch (const exception &e) { req->finishWebSocket(e.what()); }
	}
	// Defer destruction until the transceiver's event callbacks have returned.
	while (!_wsClosed.empty())
	{
		AsyncRequestPtr req;
		{
			lock_guard<mutex> lock(_mutex);
			auto id = _wsClosed.front();
			_wsClosed.pop_front();
			req = _webSockets.at(id);
			_webSockets.erase(id);
		}
		req->trans()->close();
	}
}

void TC_HttpAsync::checkWebSockets(bool shutdown)
{
	vector<AsyncRequestPtr> expired;
	const int64_t now = TNOWMS;
	{
		lock_guard<mutex> lock(_mutex);
		if (shutdown) _wsStopped = true;
		for (auto &entry : _webSockets)
		{
			auto &ws = *entry.second->_ws;
			if (shutdown || (ws.deadline && now >= ws.deadline)) expired.push_back(entry.second);
		}
	}
	for (auto &req : expired)
		req->finishWebSocket(shutdown ? "" : "WebSocket handshake or close timeout");
	if (shutdown) processWebSockets();
}

void TC_HttpAsync::AsyncRequest::finishWebSocket(const string &error)
{
	if (_ws->done) return;
	_ws->done = true;
	{
		lock_guard<mutex> lock(_pHttpAsync->_mutex);
		_ws->writable = false;
	}
	_pHttpAsync->_wsClosed.push_back(_iUniqId);
	try { if (!error.empty()) _ws->callback->onFailed(_iUniqId, error); } catch (...) {}
	try { _ws->callback->onClose(_iUniqId); } catch (...) {}
}

void TC_HttpAsync::AsyncRequest::flushWebSocket()
{
	auto &ws = *_ws;
	while (!ws.done && _trans->getSendBuffer().empty())
	{
		shared_ptr<TC_NetWorkBuffer::Buffer> frame;
		{
			lock_guard<mutex> lock(_pHttpAsync->_mutex);
			if (ws.output.empty()) break;
			frame = ws.output.front();
		}
		const size_t size = frame->length();
		const bool close = (frame->buffer()[0] & 15) == Close;
		auto status = _trans->sendRequest(frame);
		if (status == TC_Transceiver::eRetNotSend) return;
		if (status == TC_Transceiver::eRetError) return finishWebSocket("WebSocket send failed");
		{
			lock_guard<mutex> lock(_pHttpAsync->_mutex);
			ws.queued -= size;
			ws.output.pop_front();
		}
		if (close) ws.sentClose = true;
	}
	if (ws.peerClosed && ws.sentClose && _trans->getSendBuffer().empty()) finishWebSocket("");
}

TC_NetWorkBuffer::PACKET_TYPE TC_HttpAsync::AsyncRequest::parseWebSocket(TC_NetWorkBuffer &buff)
{
	using Buffer = TC_NetWorkBuffer;
	auto &ws = *_ws;
	if (ws.done || ws.peerClosed) return Buffer::PACKET_LESS;
	try
	{
		if (!ws.upgraded)
		{
			if (!ws.decodeHandshake(buff, _stHttpResp)) return Buffer::PACKET_LESS;
			ws.deadline = 0;
			ws.upgraded = true;
			{
				lock_guard<mutex> lock(_pHttpAsync->_mutex);
				ws.writable = true;
			}
			ws.callback->onOpen(_iUniqId, _stHttpResp);
			return Buffer::PACKET_FULL;
		}

		int op;
		bool fin;
		string payload;
		if (!ws.decodeFrame(buff, op, fin, payload)) return Buffer::PACKET_LESS;

		if (op == Close)
		{
			ws.peerClosed = true;
			_pHttpAsync->queueWebSocket(_iUniqId, Close, payload);
			flushWebSocket();
		}
		else if (op == Ping)
		{
			if (!ws.sentClose && !_pHttpAsync->queueWebSocket(_iUniqId, Pong, payload))
				throw TC_HttpAsync_Exception("Cannot queue WebSocket pong");
		}
		else if (op != Pong)
		{
			if (op != Continuation) ws.fragment = op;
			if (ws.message.empty()) ws.message.swap(payload);
			else ws.message += payload;
			if (fin)
			{
				bool binary = ws.fragment == Binary;
				ws.fragment = 0;
				if (!binary && !validText(ws.message)) throw TC_HttpAsync_Exception("Invalid WebSocket UTF-8");
				if (!ws.sentClose) ws.callback->onMessage(_iUniqId, ws.message, binary);
				ws.message.clear();
			}
		}
		return Buffer::PACKET_FULL;
	}
	catch (const exception &e) { finishWebSocket(e.what()); }
	catch (...) { finishWebSocket("WebSocket callback failed"); }
	return Buffer::PACKET_LESS;
}
}

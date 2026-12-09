/**
 * Tencent is pleased to support the open source community by making Tars available.
 *
 * Copyright (C) 2016THL A29 Limited, a Tencent company. All rights reserved.
 *
 * Licensed under the BSD 3-Clause License (the "License"); you may not use this file except 
 * in compliance with the License. You may obtain a copy of the License at
 *
 * https://opensource.org/licenses/BSD-3-Clause
 *
 * Unless required by applicable law or agreed to in writing, software distributed 
 * under the License is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR 
 * CONDITIONS OF ANY KIND, either express or implied. See the License for the 
 * specific language governing permissions and limitations under the License.
 */

#include "util/tc_epoll_server.h"
#include "util/tc_http.h"
#include "util/tc_grpc.h"
#include "servant/AppProtocol.h"
// #include "servant/TC_Transceiver.h"
#include "servant/AdapterProxy.h"
#include "servant/RemoteLogger.h"
#include "tup/Tars.h"
#include <iostream>

#if TARS_HTTP2
#include "util/tc_http2.h"
#endif

namespace tars
{

class TC_Transceiver;

namespace
{
shared_ptr<TC_NetWorkBuffer::Buffer> takeBuffer(BufferWriter& os)
{
	shared_ptr<TC_NetWorkBuffer::Buffer> buff = std::make_shared<TC_NetWorkBuffer::Buffer>();

	buff->replaceBuffer(os.getBuffer(), os.getLength());
	os._buf = NULL;
	os._buf_len = 0;
	os._len = 0;

	return buff;
}

class SegmentedPacketWriter : public BufferWriter
{
public:
	explicit SegmentedPacketWriter(const char* payload) : payload(payload) {}

	BufferWriter prefix;
	const char* const payload;
};

// The normal packet writer still emits the field header and byte-list length.
bool splitByteListPayload(SegmentedPacketWriter& writer, const char* data)
{
	if (data != writer.payload)
		return false;
	writer.swap(writer.prefix);
	return true;
}

template<typename Packet>
TC_NetWorkBuffer::SendSegments encodePacketSegments(Packet& packet)
{
	TarsOutputStream<SegmentedPacketWriter> out(packet.sBuffer.data());
	const UInt32 placeholder = 0;
	out.writeBuf(reinterpret_cast<const char*>(&placeholder), sizeof(placeholder));
	packet.writeTo(out);
	const auto length = out.prefix.getLength() + packet.sBuffer.size() + out.getLength();
	const UInt32 wireLength = htonl(static_cast<UInt32>(length));
	std::memcpy(out.prefix._buf, &wireLength, sizeof(wireLength));
	return {{takeBuffer(out.prefix),
	         std::make_shared<TC_NetWorkBuffer::Buffer>(std::move(packet.sBuffer)),
	         out.getLength() ? takeBuffer(out) : nullptr}};
}
}

shared_ptr<TC_NetWorkBuffer::Buffer> ProxyProtocol::toBuffer(TarsOutputStream<BufferWriter>& os)
{
	return takeBuffer(os);
}

TC_NetWorkBuffer::SendSegments ProxyProtocol::encodeSegments(ResponsePacket& packet)
{
	return encodePacketSegments(packet);
}

TC_NetWorkBuffer::SendSegments ProxyProtocol::encodeSegments(RequestPacket& packet)
{
	return encodePacketSegments(packet);
}

shared_ptr<TC_NetWorkBuffer::Buffer> ProxyProtocol::tarsRequest(RequestPacket& request, TC_Transceiver *)
{
	TarsOutputStream<BufferWriter> os;

	int iHeaderLen = 0;

//	先预留4个字节长度
	os.writeBuf((const char *)&iHeaderLen, sizeof(iHeaderLen));

	request.writeTo(os);

	assert(os.getLength() >= 4);

	iHeaderLen = htonl((int)(os.getLength()));

	memcpy((void*)os.getBuffer(), (const char *)&iHeaderLen, sizeof(iHeaderLen));

	return toBuffer(os);
}

class SegmentedBufferReader : public BufferReader
{
public:
	SegmentedBufferReader(const TC_NetWorkBuffer& in, size_t offset, size_t length)
		: _in(in), _offset(offset), _position(&in, offset)
	{
		_buf_len = length;
	}

	void peekBuf(void* buf, size_t length, size_t offset = 0)
	{
		auto* dest = static_cast<char*>(buf);
		visit(length, offset, [&](const char* source, size_t count) {
			std::memcpy(dest, source, count);
			dest += count;
		});
	}

	template<typename Container>
	void peekBuf(Container& out, size_t length)
	{
		checkRange(length, 0);
		out.clear();
		out.reserve(length);
		visit(length, 0, [&](const char* source, size_t count) {
			out.insert(out.end(), source, source + count);
		});
	}

	void readBuf(void* buf, size_t length)
	{
		peekBuf(buf, length);
		_cur += length;
	}

	template<typename Alloc>
	void readBuf(std::vector<char, Alloc>& out, size_t length)
	{
		peekBuf(out, length);
		_cur += length;
	}

private:
	void checkRange(size_t length, size_t offset) const
	{
		if (_cur > _buf_len || offset > _buf_len - _cur || length > _buf_len - _cur - offset)
			throw TarsDecodeException("buffer overflow when reading segmented frame");
	}

	template<typename Visitor>
	void visit(size_t length, size_t offset, Visitor visitor)
	{
		checkRange(length, offset);
		const size_t start = _cur + offset;
		if (start < _positionOffset)
			_position = TC_NetWorkBuffer::buffer_iterator(&_in, _offset + start);
		else
			_position += start - _positionOffset;
		_positionOffset = start;
		while (length)
		{
			const size_t count = std::min(length, _position.contiguousSize());
			visitor(_position.operator->(), count);
			_position += count;
			_positionOffset += count;
			length -= count;
		}
	}

	const TC_NetWorkBuffer& _in;
	const size_t _offset;
	TC_NetWorkBuffer::buffer_iterator _position;
	size_t _positionOffset = 0;
};

namespace
{
void checkVersion(Short version, Short expected)
{
	if (expected ? version != expected :
	    (version != TARSVERSION && version != TUPVERSION && version != JSONVERSION))
		throw TarsDecodeException("unexpected response version: " + TC_Common::tostr(version));
}

// A prefix can end inside a variable-width field. Only reject fields already
// decoded in full. The complete frame is always validated before dispatch.
void checkPrefix(const TC_NetWorkBuffer& in, Short expected)
{
	const size_t prefix = expected ? 20 : 18;
	if (in.getBufferLength() < prefix)
		return;

	const size_t bodySize = prefix - sizeof(UInt32);
	const char* body = in.getContiguousBuffer(sizeof(UInt32), bodySize);
	string bytes;
	if (!body)
	{
		in.getHeader(prefix, bytes);
		body = bytes.data() + sizeof(UInt32);
	}
	TarsInputStream<BufferReader> is;
	is.setBuffer(body, bodySize);
	Short version;
	Char packetType;
	try
	{
		is.read(version, 1, true);
	}
	catch (const TarsDecodeException&)
	{
		return;
	}
	checkVersion(version, expected);
	try
	{
		is.read(packetType, 2, true);
	}
	catch (const TarsDecodeException&)
	{
		return;
	}
	if (packetType != TARSNORMAL)
		throw TarsDecodeException("unexpected response packet type");
}

void setResponseBody(TarsInputStream<BufferReader>& is, const TC_NetWorkBuffer& in,
                     size_t frameSize, vector<char>& frame)
{
	const size_t bodySize = frameSize - sizeof(UInt32);
	const char* body = in.getContiguousBuffer(sizeof(UInt32), bodySize);
	if (!body)
	{
		in.getHeader(frameSize, frame);
		body = frame.data() + sizeof(UInt32);
	}
	is.setBuffer(body, bodySize);
}

template<typename Reader>
void decodeResponse(TarsInputStream<Reader>& is, TC_NetWorkBuffer& in,
                    size_t frameSize, ResponsePacket& rsp, Short expected)
{
	try
	{
		rsp.readFrom(is);
	}
	catch (...)
	{
		// A complete TARS or JSON frame is consumed even when decoding fails.
		in.moveHeader(frameSize);
		throw;
	}
	in.moveHeader(frameSize);

	if (expected && rsp.iVersion != expected)
	{
		const char* protocol = expected == JSONVERSION ? "json version" : "version";
		throw TarsDecodeException(string(protocol) + " not correct, version:" + TC_Common::tostr(rsp.iVersion));
	}
	if (rsp.cPacketType != TARSNORMAL)
		throw TarsDecodeException("packettype not correct, packettype:" + TC_Common::tostr((int)rsp.cPacketType));
	if (rsp.iRet < TARSSERVERUNKNOWNERR)
		throw TarsDecodeException("response value not correct, value:" + TC_Common::tostr(rsp.iRet));
}

void decodeResponse(TC_NetWorkBuffer& in, size_t frameSize, ResponsePacket& rsp, Short expected)
{
	const size_t bodySize = frameSize - sizeof(UInt32);
	if (const char* body = in.getContiguousBuffer(sizeof(UInt32), bodySize))
	{
		TarsInputStream<BufferReader> is;
		is.setBuffer(body, bodySize);
		decodeResponse(is, in, frameSize, rsp, expected);
	}
	else
	{
		TarsInputStream<SegmentedBufferReader> is(in, sizeof(UInt32), bodySize);
		decodeResponse(is, in, frameSize, rsp, expected);
	}
}

void decodeTupResponse(TarsInputStream<BufferReader>& is, TC_NetWorkBuffer& in,
                       size_t frameSize, vector<char>& frame, ResponsePacket& rsp)
{
	RequestPacket req;
	// A TUP response uses the RequestPacket schema and forwards the original frame.
	is.read(req.iVersion, 1);
	is.read(req.cPacketType, 2);
	is.read(req.iMessageType, 3);
	is.read(req.iRequestId, 4);
	is.read(req.sServantName, 5);
	is.read(req.sFuncName, 6);
	is.skipByteList(7);
	is.read(req.iTimeout, 8);
	is.read(req.context, 9);
	is.read(req.status, 10);

	if (req.iVersion != TUPVERSION)
		throw TarsDecodeException("version not correct, version:" + TC_Common::tostr(req.iVersion));
	if (req.cPacketType != TARSNORMAL)
		throw TarsDecodeException("packettype not correct, packettype:" + TC_Common::tostr((int)req.cPacketType));

	rsp.cPacketType = req.cPacketType;
	rsp.iMessageType = req.iMessageType;
	rsp.iRequestId = req.iRequestId;
	rsp.iVersion = req.iVersion;
	rsp.context = std::move(req.context);
	// TUP callers receive the entire frame, including the length prefix.
	if (frame.empty())
		in.getHeader(frameSize, rsp.sBuffer);
	else
		rsp.sBuffer.swap(frame);

	in.moveHeader(frameSize);
}
}

bool ProxyProtocol::isIncompleteResponse(const TC_NetWorkBuffer& in, const response_protocol& parse)
{
	using Parser = TC_NetWorkBuffer::PACKET_TYPE (*)(TC_NetWorkBuffer&, ResponsePacket&);
	const auto* fn = parse.target<Parser>();
	if (!fn)
		return false;

	Short expected;
	if (*fn == tarsResponse)
		expected = TARSVERSION;
	else if (*fn == jsonResponse)
		expected = JSONVERSION;
	else if (*fn == tupResponse)
		expected = TUPVERSION;
	else if (*fn == totalResponse)
		expected = 0;
	else
		return false;

	if (in.getBufferLength() < sizeof(UInt32))
		return true;
	const UInt32 length = in.getValueOf4();
	if (length < TARS_NET_MIN_PACKAGE_SIZE || length > TARS_NET_MAX_PACKAGE_SIZE ||
	    in.getBufferLength() >= length)
		return false;

	checkPrefix(in, expected);
	return true;
}

TC_NetWorkBuffer::PACKET_TYPE ProxyProtocol::tupResponseLen(TC_NetWorkBuffer &in, ResponsePacket& rsp, uint32_t iMinLength, uint32_t iMaxLength)
{
	uint32_t len = (uint32_t)in.getBufferLength();

	//收到的字节数太少, 还需要继续接收
	if(len < sizeof(uint32_t))
		return TC_NetWorkBuffer::PACKET_LESS;

	//获取包总体长度
	uint32_t iHeaderLen = in.getValueOf4();

	//做一下保护,长度大于10M
	if (iHeaderLen <= sizeof(UInt32) || iHeaderLen < iMinLength || iHeaderLen > iMaxLength)
	{
		throw TarsDecodeException("packet length too long or too short,len:" + TC_Common::tostr(iHeaderLen));
	}

	if (len < iHeaderLen)
	{
		checkPrefix(in, TUPVERSION);
		return TC_NetWorkBuffer::PACKET_LESS;
	}
	else
	{
		vector<char> frame;
		TarsInputStream<BufferReader> is;
		setResponseBody(is, in, iHeaderLen, frame);
		decodeTupResponse(is, in, iHeaderLen, frame, rsp);
	}

	return TC_NetWorkBuffer::PACKET_FULL;
}

TC_NetWorkBuffer::PACKET_TYPE ProxyProtocol::jsonResponseLen(TC_NetWorkBuffer &in, ResponsePacket& rsp, uint32_t iMinLength, uint32_t iMaxLength)
{
	uint32_t len = (uint32_t)in.getBufferLength();

	//收到的字节数太少, 还需要继续接收
	if (len < sizeof(uint32_t))
		return TC_NetWorkBuffer::PACKET_LESS;

	//获取包总体长度
	uint32_t iHeaderLen = in.getValueOf4();

	//做一下保护,长度大于10M
	if (iHeaderLen <= sizeof(UInt32) || iHeaderLen < iMinLength || iHeaderLen > iMaxLength)
	{
		throw TarsDecodeException("packet length too long or too short,len:" + TC_Common::tostr(iHeaderLen));
	}

	if (len < iHeaderLen)
	{
		checkPrefix(in, JSONVERSION);
		return TC_NetWorkBuffer::PACKET_LESS;
	}
	else
	{
		decodeResponse(in, iHeaderLen, rsp, JSONVERSION);
	}

	return TC_NetWorkBuffer::PACKET_FULL;
}

TC_NetWorkBuffer::PACKET_TYPE ProxyProtocol::tarsResponseLen(TC_NetWorkBuffer &in, ResponsePacket& rsp, uint32_t iMinLength, uint32_t iMaxLength)
{
	uint32_t len = (uint32_t)in.getBufferLength();

	//收到的字节数太少, 还需要继续接收
	if(len < sizeof(uint32_t))
		return TC_NetWorkBuffer::PACKET_LESS;

	//获取包总体长度
	uint32_t iHeaderLen = in.getValueOf4();

	//做一下保护,长度大于10M
	if (iHeaderLen <= sizeof(UInt32) || iHeaderLen < iMinLength || iHeaderLen > iMaxLength)
	{
		throw TarsDecodeException("packet length too long or too short,len:" + TC_Common::tostr(iHeaderLen));
	}

	if (len < iHeaderLen)
	{
		checkPrefix(in, TARSVERSION);
		return TC_NetWorkBuffer::PACKET_LESS;
	}
	else
	{
		decodeResponse(in, iHeaderLen, rsp, TARSVERSION);
	}

	return TC_NetWorkBuffer::PACKET_FULL;
}

TC_NetWorkBuffer::PACKET_TYPE ProxyProtocol::totalResponseLen(TC_NetWorkBuffer &in, ResponsePacket &rsp, uint32_t iMinLength, uint32_t iMaxLength)
{
	uint32_t len = (uint32_t)in.getBufferLength();

	//收到的字节数太少, 还需要继续接收
	if (len < sizeof(uint32_t))
		return TC_NetWorkBuffer::PACKET_LESS;

	//获取包总体长度
	uint32_t iHeaderLen = in.getValueOf4();

	//做一下保护,长度大于10M
	if (iHeaderLen <= sizeof(UInt32) || iHeaderLen < iMinLength || iHeaderLen > iMaxLength)
	{
		throw TarsDecodeException("packet length too long or too short,len:" + TC_Common::tostr(iHeaderLen));
	}

	if (len < iHeaderLen)
	{
		checkPrefix(in, 0);
		return TC_NetWorkBuffer::PACKET_LESS;
	}
	else
	{
		const size_t bodySize = iHeaderLen - sizeof(UInt32);
		if (const char* body = in.getContiguousBuffer(sizeof(UInt32), bodySize))
		{
			TarsInputStream<BufferReader> is;
			is.setBuffer(body, bodySize);
			is.read(rsp.iVersion, 1, false);
			is.reset();
			if (rsp.iVersion == TUPVERSION)
			{
				vector<char> frame;
				decodeTupResponse(is, in, iHeaderLen, frame, rsp);
			}
			else if (rsp.iVersion == TARSVERSION || rsp.iVersion == JSONVERSION)
				decodeResponse(is, in, iHeaderLen, rsp, 0);
			else
				throw TarsDecodeException("===>version not correct, version:" + TC_Common::tostr(rsp.iVersion));
		}
		else
		{
			TarsInputStream<SegmentedBufferReader> is(in, sizeof(UInt32), bodySize);
			is.read(rsp.iVersion, 1, false);
			if (rsp.iVersion == TUPVERSION)
			{
				vector<char> frame;
				TarsInputStream<BufferReader> tup;
				setResponseBody(tup, in, iHeaderLen, frame);
				decodeTupResponse(tup, in, iHeaderLen, frame, rsp);
			}
			else if (rsp.iVersion == TARSVERSION || rsp.iVersion == JSONVERSION)
			{
				is.reset();
				decodeResponse(is, in, iHeaderLen, rsp, 0);
			}
			else
				throw TarsDecodeException("===>version not correct, version:" + TC_Common::tostr(rsp.iVersion));
		}
	}

	return TC_NetWorkBuffer::PACKET_FULL;
}

////////////////////////////////////////////////////////////////////////////////////

shared_ptr<TC_NetWorkBuffer::Buffer> ProxyProtocol::http1Request(tars::RequestPacket& request, TC_Transceiver *trans)
{
	shared_ptr<TC_HttpRequest> &data = *(shared_ptr<TC_HttpRequest>*)request.sBuffer.data();

	shared_ptr<TC_NetWorkBuffer::Buffer> buff = std::make_shared<TC_NetWorkBuffer::Buffer>();

	if(!data->hasHeader("Host")) {
		data->setHost(trans->getEndpoint().getHost());
	}
	data->encode(buff);

	data.reset();

	return buff;
}

TC_NetWorkBuffer::PACKET_TYPE ProxyProtocol::http1Response(TC_NetWorkBuffer &in, ResponsePacket& rsp)
{
	shared_ptr<TC_HttpResponse> *context = (shared_ptr<TC_HttpResponse>*)(in.getContextData());

    if(!context)
    {
        context = new shared_ptr<TC_HttpResponse>();
        *context = std::make_shared<TC_HttpResponse>();
		in.setContextData(context, [](TC_NetWorkBuffer*nb){ shared_ptr<TC_HttpResponse> *p = (shared_ptr<TC_HttpResponse>*)(nb->getContextData()); if(p) { nb->setContextData(NULL); delete p; }});
    }

    if((*context)->incrementDecode(in))
    {
	    rsp.sBuffer.resize(sizeof(shared_ptr<TC_HttpResponse>));

	    shared_ptr<TC_HttpResponse> &data = *(shared_ptr<TC_HttpResponse>*)rsp.sBuffer.data();

	    data = *context;

		auto ret = TC_NetWorkBuffer::PACKET_FULL;
		if (data->checkHeader("Connection", "keep-alive") || (data->getVersion() == "HTTP/1.1" && !data->hasHeader("Connection")))
		{
			ret = TC_NetWorkBuffer::PACKET_FULL;
		}
		else
		{
			ret = TC_NetWorkBuffer::PACKET_FULL_CLOSE;
		}

		//收取到完整的包, 把当前包释放掉, 下次新包来会新建context
		(*context) = NULL;
		delete context;
		in.setContextData(NULL);

	    return ret;
    }

    return TC_NetWorkBuffer::PACKET_LESS;
}

/////////////////////////////////////////////////////////////////////////////////////////////////

#if TARS_HTTP2

// ENCODE function, called by network thread
shared_ptr<TC_NetWorkBuffer::Buffer> ProxyProtocol::http2Request(RequestPacket& request, TC_Transceiver *trans)
{
    TC_Http2Client* session = (TC_Http2Client*)trans->getSendBuffer().getContextData();
	if(session == NULL)
	{
		session = new TC_Http2Client();

		trans->getSendBuffer().setContextData(session, [=](TC_NetWorkBuffer*){delete session;});

		session->settings(3000);
	}

	shared_ptr<TC_HttpRequest> *data = (shared_ptr<TC_HttpRequest>*)request.sBuffer.data();

	request.iRequestId = session->submit(*(*data).get());

	//这里把智能指针释放一次
	(*data).reset();

	shared_ptr<TC_NetWorkBuffer::Buffer> buff = std::make_shared<TC_NetWorkBuffer::Buffer>();

	if (request.iRequestId < 0)
	{
		TLOGERROR("http2Request::Fatal submit error: " << session->getErrMsg() << endl);
		return buff;
	}

	vector<char> out;
	session->swap(out);

	buff->addBuffer(out);

	return buff;
}

TC_NetWorkBuffer::PACKET_TYPE ProxyProtocol::http2Response(TC_NetWorkBuffer &in, ResponsePacket& rsp)
{
	TC_Http2Client* session = (TC_Http2Client*)((TC_Transceiver*)(in.getConnection()))->getSendBuffer().getContextData();

	pair<int, shared_ptr<TC_HttpResponse>> out;
	TC_NetWorkBuffer::PACKET_TYPE flag = session->parseResponse(in, out);

	if(flag == TC_NetWorkBuffer::PACKET_FULL)
	{
		rsp.iRequestId  = out.first;

		rsp.sBuffer.resize(sizeof(shared_ptr<TC_HttpResponse>));

		//这里智能指针有一次+1, 后面要自己reset掉
		*(shared_ptr<TC_HttpResponse>*)rsp.sBuffer.data() = out.second;
	}

	return flag;
}


// ENCODE function, called by network thread
shared_ptr<TC_NetWorkBuffer::Buffer> ProxyProtocol::grpcRequest(RequestPacket& request, TC_Transceiver *trans)
{
    TC_GrpcClient* session = (TC_GrpcClient*)trans->getSendBuffer().getContextData();
	if(session == NULL)
	{
		session = new TC_GrpcClient();

		trans->getSendBuffer().setContextData(session, [=](TC_NetWorkBuffer*){ delete session; });

		session->settings(3000);
	}

    if (session->buffer().size() != 0) {
        //直接发送裸得应答数据，业务层一般不直接使用，仅仅tcp支持
		trans->getSendBuffer().addBuffer(session->buffer());

		trans->doRequest();

//		auto data = trans->getSendBuffer().getBufferPointer();
//		int iRet = trans->send(data.first, (uint32_t) data.second, 0);
//		trans->getSendBuffer().moveHeader(iRet);
        session->buffer().clear();
    }

	shared_ptr<TC_HttpRequest> *data = (shared_ptr<TC_HttpRequest>*)request.sBuffer.data();

	request.iRequestId = session->submit(*(*data).get());

	//这里把智能指针释放一次
	(*data).reset();

	shared_ptr<TC_NetWorkBuffer::Buffer> buff = std::make_shared<TC_NetWorkBuffer::Buffer>();

	if (request.iRequestId < 0)
	{
		TLOGERROR("http2Request::Fatal submit error: " << session->getErrMsg() << endl);
		return buff;
	}

//	cout << "http2Request id:" << request.iRequestId << endl;

	vector<char> out;
	session->swap(out);

	buff->addBuffer(out);

	return buff;
}

TC_NetWorkBuffer::PACKET_TYPE ProxyProtocol::grpcResponse(TC_NetWorkBuffer &in, ResponsePacket& rsp)
{
	TC_GrpcClient* session = (TC_GrpcClient*)((TC_Transceiver*)(in.getConnection()))->getSendBuffer().getContextData();

	pair<int, shared_ptr<TC_HttpResponse>> out;
	TC_NetWorkBuffer::PACKET_TYPE flag = session->parseResponse(in, out);

	if(flag == TC_NetWorkBuffer::PACKET_FULL)
	{
		rsp.iRequestId  = out.first;

		rsp.sBuffer.resize(sizeof(shared_ptr<TC_HttpResponse>));

		//这里智能指针有一次+1, 后面要自己reset掉
		*(shared_ptr<TC_HttpResponse>*)rsp.sBuffer.data() = out.second;
	}

	return flag;
}


#endif
}


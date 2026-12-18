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

#include "servant/Current.h"
#include "util/tc_thread_storage.h"
#include "servant/ServantHandle.h"
#include "servant/BaseF.h"
#include "servant/Application.h"
#include "tup/tup.h"
#include <cerrno>

namespace tars
{
namespace
{
struct CurrentPool
{
    static constexpr size_t MAX_CACHED = 64;
    std::vector<Current*> items;
    bool alive = true;

    CurrentPool()
    {
        items.reserve(32);
    }

    ~CurrentPool()
    {
        alive = false;
        for (Current* p : items)
        {
            delete p;
        }
        items.clear();
    }

    static CurrentPool& instance()
    {
        return detail::threadValue<CurrentPool>();
    }
};
} // namespace

//////////////////////////////////////////////////////////////////
Current::Current(const shared_ptr<ServantHandle> & pServantHandle)
    : _servantHandle(pServantHandle)
    , _response(true)
    , _ret(0)
//    , _reportStat(true)
    , _traceCall(false)
    , _ownerTid(detail::currentTlsPoolTid())
{
}

CurrentPtr Current::acquire(const shared_ptr<ServantHandle> &pServantHandle)
{
    auto& pool = CurrentPool::instance();
    Current* p = nullptr;
    if (pool.alive && !pool.items.empty())
    {
        p = pool.items.back();
        pool.items.pop_back();
        p->_servantHandle = pServantHandle;
        p->_response = true;
        p->_ret = 0;
        p->_isTars = false;
        p->_traceCall = false;
    }
    else
    {
        p = new Current(pServantHandle);
    }
#ifdef TARS_STD_SHARED_PTR
    return CurrentPtr(p, [](Current* c) { if (c) c->destroySelf(); });
#else
    return CurrentPtr(p);
#endif
}

void Current::destroySelf()
{
    if (_ownerTid == detail::currentTlsPoolTid())
    {
        auto& pool = CurrentPool::instance();
        if (pool.alive && pool.items.size() < CurrentPool::MAX_CACHED)
        {
            _data.reset();
            _servantHandle.reset();
            _request.resetDefautlt();
            if (_request.sBuffer.capacity() > 4096)
            {
                vector<char>().swap(_request.sBuffer);
            }
            if (!_responseContext.empty())
            {
                _responseContext.clear();
            }
            if (!_cookie.empty())
            {
                _cookie.clear();
            }
            if (!_traceKey.empty())
            {
                _traceKey.clear();
            }
            _reqTime.setDispatchTimeStamp(0);
            _reqTime.setFinishTimeStamp(0);
            _response = true;
            _ret = 0;
            _isTars = false;
            _traceCall = false;
            resetRefCount();
            pool.items.push_back(this);
            return;
        }
    }
    delete this;
}

Current::~Current()
{
//    //TUP调用或单向调用，从服务端上报调用信息
//    if(_reportStat && _servantHandle->getApplication()->getServerBaseInfo().ReportFlow && _servantHandle && _servantHandle->getApplication() && !_servantHandle->getApplication()->isTerminate() && !_servantHandle->getApplication()->getApplicationCommunicator()->isTerminating())
//    {
//        StatReport *stat = _servantHandle->getApplication()->getApplicationCommunicator()->getStatReport();
//
//        if (stat && stat->getStatPrx())
//        {
//            auto func = [&](const char *obj)
//            {
//                stat->report(obj, "", _request.sFuncName, _data->ip(), 0, (StatReport::StatResult) _ret,
//                             TNOWMS - _data->recvTimeStamp(), 0, false);
//            };
//
//            if (_request.iVersion == TUPVERSION)
//            {
//                func("tup_client");
//            } else if (_request.cPacketType == TARSONEWAY)
//            {
//                func("one_way_client");
//            } else if (_request.cPacketType == TARSNORMAL)
//            {
//                func("stat_from_server");
//            } else if (!_isTars)
//            {
//                func("not_tars_client");
//            }
//        }
//    }
}

const string &Current::getHostName() const
{
	auto it = _request.context.find("node_name");
	if(it != _request.context.end() && !(it->second.empty()) )
	{
		return it->second;
	}
	return _data->ip();

}

const string &Current::getIp() const
{
    return _data->ip();
}

int Current::getPort() const
{
    return _data->port();
}

uint32_t Current::getUId() const
{
    return _data->uid();
}

string Current::getServantName() const
{
    return _request.sServantName;
}

short Current::getRequestVersion() const
{
    return _request.iVersion;
}

map<string, string>& Current::getContext()
{
    return _request.context;
}

const map<string, string>& Current::getRequestStatus() const
{
    return _request.status;
}

string Current::getFuncName() const
{
    return _request.sFuncName;
}

uint32_t Current::getRequestId() const
{
    return _request.iRequestId;
}

char Current::getPacketType() const
{
    return _request.cPacketType;
}

int Current::getMessageType() const
{
    return _request.iMessageType;
}

struct timeval Current::getRecvTime() const
{
    timeval tm;
    tm.tv_sec  = _data->recvTimeStampUs() / 1000000;
    tm.tv_usec = _data->recvTimeStampUs() % 1000000;

    return tm;
}

int64_t Current::recvTimeStampUs() const
{
    return _data->recvTimeStampUs();
}

//void Current::setReportStat(bool bReport)
//{
//    _reportStat = bReport;
//}
//
const vector<char>& Current::getRequestBuffer() const
{
	if (_isTars)
	{
		return _request.sBuffer;
	}
	else
	{
		return _data->buffer();
	}
}

bool Current::isResponse() const
{
    return _response;
}

void Current::setCloseType(int type)
{
    _data->setCloseType(type);
}

int Current::getCloseType() const
{
    return _data->closeType();
}

void Current::initialize(const shared_ptr<TC_EpollServer::RecvContext> &data)
{
    _reqTime.setStartTimeStamp(data->recvTimeStampUs());

	_data = data;

	_isTars = _data->adapter()->isTarsProtocol();

    if (_isTars)
    {
        const auto body = _data->bufferView();
        initialize(body.first, body.second);
    }
    else
    {
        _request.sServantName = this->_servantHandle->getServant()->getName();
    }
}

void Current::initializeClose(const shared_ptr<TC_EpollServer::RecvContext> &data)
{
	_data = data;

    _request.sServantName = this->_servantHandle->getServant()->getName();
}

void Current::initialize(const char* buffer, size_t length)
{
    TarsInputStream<BufferReader> is;

    is.setBuffer(buffer, length);

    _request.readFrom(is);
}

void Current::sendResponse(const char *buff, uint32_t len)
{
	shared_ptr<TC_EpollServer::SendContext> send = _data->createSendContext();
	send->buffer()->addBuffer(buff, len);
	_servantHandle->sendResponse(send);
}

void Current::sendResponse(int iRet, const vector<char> &buff)
{
	//单向调用不需要返回
	if (_request.cPacketType == TARSONEWAY)
	{
		return;
	}

	ResponsePacket response;
	response.sBuffer = buff;
	sendResponseImpl(iRet, response, {}, "", true);
}

void Current::sendResponse(int iRet, const string &buff)
{
    //单向调用不需要返回
    if (_request.cPacketType == TARSONEWAY)
    {
        return;
    }

    ResponsePacket response;
    response.sBuffer.assign(buff.begin(), buff.end());
    sendResponseImpl(iRet, response, {}, "", true);
}

void Current::sendResponse(int iRet)
{
	ResponsePacket response;
	sendResponse(iRet, response, {}, "");
}

void Current::sendResponse(int iRet, tars::TarsOutputStream<tars::BufferWriterVector>& os)
{
	ResponsePacket response;
	os.swap(response.sBuffer);
	sendResponseImpl(iRet, response, {}, "", true);
}

void Current::sendResponse(int iRet, tup::UniAttribute<tars::BufferWriterVector, tars::BufferReader>& attr)
{
	ResponsePacket response;
	attr.encode(response.sBuffer);
	sendResponseImpl(iRet, response, {}, "", true);
}

void Current::sendResponse(int iRet, ResponsePacket &response,  const map<string, string>& status, const string & sResultDesc)
{
    sendResponseImpl(iRet, response, status, sResultDesc, false);
}

namespace
{
template<typename Packet>
void encodeResponse(TC_EpollServer::SendContext& send, Packet& packet, bool useSegments)
{
    if (useSegments)
    {
        send.setSegments(ProxyProtocol::encodeSegments(packet));
        return;
    }

    if (packet.sBuffer.size() <= 200)
    {
        auto &tl_out = detail::threadValue<TarsOutputStream<BufferWriter>, Packet>();
        tl_out.reset();
        UInt32 length = 0;
        tl_out.writeBuf(reinterpret_cast<const char*>(&length), sizeof(length));
        packet.writeTo(tl_out);
        const size_t totalLen = tl_out.getLength();
        length = htonl(static_cast<UInt32>(totalLen));
        std::memcpy(tl_out._buf, &length, sizeof(length));
        auto buff = TC_NetWorkBuffer::Buffer::makePooled();
        buff->addBuffer(tl_out.getBuffer(), totalLen);
        send.setBuffer(buff);
        return;
    }

    UInt32 length = 0;
    TarsOutputStream<BufferWriter> out;
    out.writeBuf(reinterpret_cast<const char*>(&length), sizeof(length));
    packet.writeTo(out);
    length = htonl(static_cast<UInt32>(out.getLength()));
    std::memcpy(out._buf, &length, sizeof(length));
    send.setBuffer(ProxyProtocol::toBuffer(out));
}
}

void Current::sendResponseImpl(int iRet, ResponsePacket& response, const map<string, string>& status,
                               const string& sResultDesc, bool movePayload)
{
    _ret = iRet;

    //单向调用不需要返回
    if (_request.cPacketType == TARSONEWAY)
    {
        return;
    }

	shared_ptr<TC_EpollServer::SendContext> send = _data->createSendContext();

    bool useSegments = false;
#if TARGET_PLATFORM_LINUX || TARGET_PLATFORM_IOS
    constexpr size_t minPayloadSize = 16 * 1024;
    if ((movePayload || _request.iVersion == TUPVERSION) &&
        response.sBuffer.size() >= minPayloadSize &&
        response.sBuffer.size() <= TARS_NET_MAX_PACKAGE_SIZE)
    {
        const auto adapter = _data->adapter();
        useSegments = adapter && adapter->getEndpoint().isTcp() && !adapter->getEndpoint().isSSL();
    }
#endif


    if (_request.iVersion != TUPVERSION)
    {
        response.iRequestId     = _request.iRequestId;
		response.cPacketType    = TARSNORMAL;
        response.iMessageType   = _request.iMessageType;
        response.iVersion       = _request.iVersion;
		for(const auto& e: status)
		{
			response.status.emplace(e);
		}
        if (!_responseContext.empty())
        {
            response.context = _responseContext;
        }
        if (!sResultDesc.empty())
        {
            response.sResultDesc = sResultDesc;
        }

        response.iRet           = iRet;

        TLOGTARS("Current::sendResponse :"
                   << response.iMessageType << "|"
                   << _request.sServantName << "|"
                   << _request.sFuncName << "|"
                   << response.iRequestId << endl);

        encodeResponse(*send, response, useSegments);
    }
    else
    {
        //tup回应包用请求包的结构(这里和新版本TARS是有区别的)
        RequestPacket tupResponse;

	    tupResponse.iRequestId     = _request.iRequestId;
	    tupResponse.iMessageType   = _request.iMessageType;
	    tupResponse.cPacketType    = TARSNORMAL;

	    tupResponse.iVersion       = _request.iVersion;
		for(auto e: status)
		{
			response.status.emplace(e);
		}
//	    tupResponse.status         = status;
	    tupResponse.context        = _responseContext;
	    tupResponse.sBuffer.swap(response.sBuffer);
	    tupResponse.sServantName   = _request.sServantName;
	    tupResponse.sFuncName      = _request.sFuncName;

        //异常的情况下buffer可能为空，要保证有一个空UniAttribute的编码内容
        if(tupResponse.sBuffer.size() == 0)
        {
            tup::UniAttribute<> tarsAttr;
            tarsAttr.setVersion(_request.iVersion);
            tarsAttr.encode(response.sBuffer);
        }
        //iRet为0时,不记录在status里面,节省空间
        if(iRet != 0)
        {
	        tupResponse.status[ServantProxy::STATUS_RESULT_CODE] = TC_Common::tostr(iRet);
        }
        //sResultDesc为空时,不记录在status里面,节省空间
        if(!sResultDesc.empty())
        {
	        tupResponse.status[ServantProxy::STATUS_RESULT_DESC] = sResultDesc;
        }

        TLOGTARS("Current::sendResponse :"
                   << tupResponse.iMessageType << "|"
                   << _request.sServantName << "|"
                   << _request.sFuncName << "|"
                   << tupResponse.iRequestId << endl);

	    encodeResponse(*send, tupResponse, useSegments);
    }

    {
        StatReport *stat = _servantHandle->getApplication()->getApplicationCommunicator()->getStatReport();

        if (stat && stat->getStatPrx())
        {
            stat->report("stat_from_server", "", getFuncName(), getIp(), 0, (StatReport::StatResult) _ret,
                         TNOWMS - recvTimeStampUs() / 1000, 0, false);
        }
    }

	_servantHandle->sendResponse(send);

}


void Current::sendPushResponse(int iRet, const string &funcName , vector<char> &buff )
{
    ResponsePacket response;
    buff.swap(response.sBuffer);
    
    _ret = iRet;
    
    shared_ptr<TC_EpollServer::SendContext> send = _data->createSendContext();
    
    Int32 iHeaderLen = 0;
    
    // JceOutputStream<BufferWriterVector> os;
//    JceOutputStream<BufferWriter> os;
    TarsOutputStream<BufferWriter> os;
    
    //先预留4个字节长度
    os.writeBuf((const char *)&iHeaderLen, sizeof(iHeaderLen));
    
    response.iRequestId     = 0;
    response.cPacketType    = TARSNORMAL;
    response.iMessageType   = 0;
    response.iVersion		= TARSVERSION;
    response.context        = _responseContext;
//    response.sServantName   = _request.sServantName;
//    response.sFuncName      = funcName;
    response.iRet           = iRet;
    response.sResultDesc    = "";
    
    TLOGTARS("[TAF]Current::sendPushResponse :"<< response.iMessageType << "|"<< response.iRequestId << endl);
    
    response.writeTo(os);
    
    assert(os.getLength() >= 4);
    
    iHeaderLen = htonl((int)(os.getLength()));
    
    memcpy((void*)os.getBuffer(), (const char *)&iHeaderLen, sizeof(iHeaderLen));
    
    send->setBuffer(ProxyProtocol::toBuffer(os));
    
    _servantHandle->sendResponse(send);
}


void Current::sendPushResponse(int iRet, const string &funcName, TarsOutputStream<BufferWriterVector>& oss, const map<string, string> &context)
{
	ResponsePacket response;
    oss.swap(response.sBuffer);

	response.iRet           = iRet;
	response.iRequestId     = 0;
	response.cPacketType    = TARSNORMAL;
	response.iMessageType   = 0;
	response.iVersion		= TARSVERSION;
	response.context        = context;
	response.status["TARS_FUNC"] = funcName;

    shared_ptr<TC_EpollServer::SendContext> send = _data->createSendContext();

    Int32 iHeaderLen = 0;

    TarsOutputStream<BufferWriter> os;

    //先预留4个字节长度
    os.writeBuf((const char *)&iHeaderLen, sizeof(iHeaderLen));

    response.writeTo(os);

    assert(os.getLength() >= 4);

    iHeaderLen = htonl((int)(os.getLength()));

    memcpy((void*)os.getBuffer(), (const char *)&iHeaderLen, sizeof(iHeaderLen));

    send->setBuffer(ProxyProtocol::toBuffer(os));

    _servantHandle->sendResponse(send);
}

void Current::close()
{
    if (_servantHandle && !_servantHandle->getApplication()->isTerminate())
    {
        _servantHandle->close(_data);
    }
}

ServantHandle* Current::getServantHandle()
{
    return _servantHandle.get();
}

string Current::getModuleName()
{
    return _servantHandle->getModuleName();
}

TC_EpollServer::BindAdapter* Current::getBindAdapter()
{
    return _data->adapter().get();
}
//
//void Current::reportToStat(const string& sObj)
//{
//    if(_data->adapter() )
//    {
//        StatReport *stat = comm->getStatReport();
//
//        if (stat && stat->getStatPrx())
//        {
//            stat->report(sObj, "", _request.sFuncName, _data->ip(), 0, (StatReport::StatResult) _ret, TNOWMS - _data->recvTimeStamp(), 0, false);
//        }
//    }
//}

void Current::setTrace(bool traceCall, const string& traceKey)
{
    _traceCall = traceCall;
    _traceKey = traceKey;
}

bool Current::isTraced() const
{
    return _traceCall;
}

const string &Current::getTraceKey() const
{
    return _traceKey;
}

bool Current::connectionExists() const
{
	return _data->connectionExists();
}


////////////////////////////////////////////////////////////////////////////
}

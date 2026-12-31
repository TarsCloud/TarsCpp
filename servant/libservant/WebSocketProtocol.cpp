#include "servant/WebSocketProtocol.h"
#include "servant/RemoteLogger.h"
#include "util/tc_base64.h"
#include "util/tc_sha.h"
#include <chrono>
#include <cstring>
#include <limits>
#include <stdint.h>

namespace tars
{

const int WebSocketProtocol::iValidVersion;
const uint64_t WebSocketProtocol::iMaxFramePayloadSize;
const uint64_t WebSocketProtocol::iMaxMessagePayloadSize;
const size_t WebSocketProtocol::iMaxFragmentCount;
const uint64_t WebSocketProtocol::iMaxFragmentDurationMs;
const unsigned char  WebSocketProtocol::ucPayloadFlag;
const int WebSocketProtocol::eIncompletePacket;
const int WebSocketProtocol::eUndefinedFailure;
const int WebSocketProtocol::eErrorVersion;
const int WebSocketProtocol::eSuccess;
const int WebSocketProtocol::eExceptionErr;

const string WebSocketProtocol::Sec_WebSocket_Key = "Sec-WebSocket-Key";
const string WebSocketProtocol::Sec_WebSocket_Version = "Sec-WebSocket-Version";
const string WebSocketProtocol::Server_Key_Padding = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
const string WebSocketProtocol::WS_Handshake_Header = "HTTP/1.1 101 Switching Protocols\r\n"
                                                      "Upgrade: websocket\r\n"
                                                      "Connection: Upgrade\r\n"
                                                      "Sec-WebSocket-Accept: ";


const string WebSocketProtocol::WS_Handshake_Tail = "\r\n\r\n";

WebSocketProtocol::FuncValidator WebSocketProtocol::_funcValidator = nullptr;

namespace
{

struct WebSocketConnectionState
{
    bool handshakeComplete = false;
    bool hasFragment = false;
    vector<char> payload;
    size_t fragmentCount = 0;
    chrono::steady_clock::time_point startedAt;

    void resetFragment()
    {
        hasFragment = false;
        payload.clear();
        payload.shrink_to_fit();
        fragmentCount = 0;
    }
};

WebSocketConnectionState *getConnectionState(TC_NetWorkBuffer &in)
{
    return static_cast<WebSocketConnectionState *>(in.getContextData());
}

WebSocketConnectionState *getOrCreateConnectionState(TC_NetWorkBuffer &in)
{
    WebSocketConnectionState *state = getConnectionState(in);
    if (!state)
    {
        state = new WebSocketConnectionState();
        in.setContextData(state, [](TC_NetWorkBuffer *buffer) {
            delete static_cast<WebSocketConnectionState *>(buffer->getContextData());
        });
    }
    return state;
}

bool isHandshakeComplete(TC_NetWorkBuffer &in)
{
    WebSocketConnectionState *state = getConnectionState(in);
    return state && state->handshakeComplete;
}

void markHandshakeComplete(TC_NetWorkBuffer &in)
{
    WebSocketConnectionState *state = getOrCreateConnectionState(in);
    state->handshakeComplete = true;
    state->resetFragment();
}

void clearFragmentState(TC_NetWorkBuffer &in)
{
    WebSocketConnectionState *state = getConnectionState(in);
    if (state)
    {
        state->resetFragment();
    }
}

bool fragmentDurationExceeded(const WebSocketConnectionState &state)
{
    return chrono::steady_clock::now() - state.startedAt >=
           chrono::milliseconds(WebSocketProtocol::iMaxFragmentDurationMs);
}

bool messageSizeExceeded(size_t currentSize, uint64_t additionalSize)
{
    return additionalSize > WebSocketProtocol::iMaxMessagePayloadSize ||
           currentSize > WebSocketProtocol::iMaxMessagePayloadSize - additionalSize;
}

}

void WebSocketProtocol::setValidator(FuncValidator validator)
{
    WebSocketProtocol::_funcValidator = validator;
}

static int parseFrameHeader(TC_NetWorkBuffer &in, size_t &nFrameSize, uint64_t &ullPayloadSize,
                            size_t &iMasksOffset, unsigned char &opcode, bool &fin)
{
    if (in.getBufferLength() < 2)
    {
        return WebSocketProtocol::eIncompletePacket;
    }

    vector<char> header;
    if (!in.getHeader(2, header) || header.size() != 2)
    {
        return WebSocketProtocol::eIncompletePacket;
    }

    const unsigned char firstByte = static_cast<unsigned char>(header[0]);
    const unsigned char secondByte = static_cast<unsigned char>(header[1]);
    opcode = firstByte & 0x0F;
    fin = (firstByte & 0x80) != 0;

    if ((secondByte & 0x80) == 0 ||
        (opcode > 0x2 && (opcode < 0x8 || opcode > 0xA)))
    {
        return WebSocketProtocol::eUndefinedFailure;
    }

    unsigned char ucBasicSize = secondByte & 0x7F;
    size_t headerSize = 2;
    if (ucBasicSize <= 125)
    {
        ullPayloadSize = ucBasicSize;
    }
    else if (ucBasicSize == 126)
    {
        headerSize = 4;
        if (in.getBufferLength() < headerSize)
        {
            return WebSocketProtocol::eIncompletePacket;
        }

        if (!in.getHeader(headerSize, header) || header.size() != headerSize)
        {
            return WebSocketProtocol::eIncompletePacket;
        }
        ullPayloadSize = (static_cast<uint64_t>(static_cast<unsigned char>(header[2])) << 8) |
                         static_cast<unsigned char>(header[3]);
    }
    else
    {
        headerSize = 10;
        if (in.getBufferLength() < headerSize)
        {
            return WebSocketProtocol::eIncompletePacket;
        }

        if (!in.getHeader(headerSize, header) || header.size() != headerSize)
        {
            return WebSocketProtocol::eIncompletePacket;
        }
        if ((static_cast<unsigned char>(header[2]) & 0x80) != 0)
        {
            return WebSocketProtocol::eUndefinedFailure;
        }

        ullPayloadSize = 0;
        for (size_t i = 2; i < headerSize; ++i)
        {
            ullPayloadSize = (ullPayloadSize << 8) | static_cast<unsigned char>(header[i]);
        }
    }

    const bool controlFrame = opcode >= 0x8;
    if (ullPayloadSize > WebSocketProtocol::iMaxFramePayloadSize ||
        (controlFrame && (!fin || ullPayloadSize > 125)) ||
        ullPayloadSize > std::numeric_limits<size_t>::max() - headerSize - 4)
    {
        return WebSocketProtocol::eUndefinedFailure;
    }

    iMasksOffset = headerSize;
    nFrameSize = headerSize + 4 + static_cast<size_t>(ullPayloadSize);
    if (in.getBufferLength() < nFrameSize)
    {
        return WebSocketProtocol::eIncompletePacket;
    }

    if (controlFrame)
    {
        return WebSocketProtocol::eIgnoreFrame;
    }

    return fin ? WebSocketProtocol::eSuccess : WebSocketProtocol::eCompleteFrame;
}

int WebSocketProtocol::parseDataHeader(TC_NetWorkBuffer &in, size_t &nMinExpectedSize,
                                       uint64_t &ullPayloadSize, size_t &iMasksOffset,
                                       size_t &iStartLen, bool &bMultiFrame)
{
    size_t frameSize = 0;
    size_t masksOffset = 0;
    unsigned char opcode = 0;
    bool fin = false;
    int ret = parseFrameHeader(in, frameSize, ullPayloadSize, masksOffset, opcode, fin);

    nMinExpectedSize = frameSize;
    iMasksOffset = masksOffset;
    iStartLen = 0;
    bMultiFrame = !fin;
    return ret;
}

TC_NetWorkBuffer::PACKET_TYPE WebSocketProtocol::parseBin(TC_NetWorkBuffer &in, vector<char> &out)
{
    try
    {
        while (true)
        {
            WebSocketConnectionState *state = getConnectionState(in);
            if (state && state->hasFragment && fragmentDurationExceeded(*state))
            {
                clearFragmentState(in);
                return TC_NetWorkBuffer::PACKET_ERR;
            }

            size_t nFrameSize = 0;
            uint64_t ullPayloadSize = 0;
            size_t iMasksOffset = 0;
            unsigned char opcode = 0;
            bool fin = false;

            int iRet = parseFrameHeader(in, nFrameSize, ullPayloadSize, iMasksOffset, opcode, fin);

            if (WebSocketProtocol::eIncompletePacket == iRet)
            {
                return TC_NetWorkBuffer::PACKET_LESS;
            }
            else if (WebSocketProtocol::eIgnoreFrame == iRet)
            {
                if (!in.moveHeader(nFrameSize))
                {
                    clearFragmentState(in);
                    return TC_NetWorkBuffer::PACKET_ERR;
                }
                continue;
            }
            else if (WebSocketProtocol::eSuccess != iRet && WebSocketProtocol::eCompleteFrame != iRet)
            {
                clearFragmentState(in);
                return TC_NetWorkBuffer::PACKET_ERR;
            }

            const bool hasFragment = state && state->hasFragment;
            if ((hasFragment && opcode != 0x0) || (!hasFragment && opcode == 0x0))
            {
                clearFragmentState(in);
                return TC_NetWorkBuffer::PACKET_ERR;
            }

            const size_t currentSize = hasFragment ? state->payload.size() : 0;
            const size_t currentCount = hasFragment ? state->fragmentCount : 0;
            if (messageSizeExceeded(currentSize, ullPayloadSize) ||
                currentCount >= WebSocketProtocol::iMaxFragmentCount)
            {
                clearFragmentState(in);
                return TC_NetWorkBuffer::PACKET_ERR;
            }

            if (!in.moveHeader(iMasksOffset))
            {
                clearFragmentState(in);
                return TC_NetWorkBuffer::PACKET_ERR;
            }

            vector<char> masks;
            if (!in.getHeader(4, masks) || masks.size() != 4 || !in.moveHeader(4))
            {
                clearFragmentState(in);
                return TC_NetWorkBuffer::PACKET_ERR;
            }

            vector<char> frameData;
            const size_t iPayloadSize = static_cast<size_t>(ullPayloadSize);
            if (!in.getHeader(iPayloadSize, frameData) || frameData.size() != iPayloadSize || !in.moveHeader(iPayloadSize))
            {
                clearFragmentState(in);
                return TC_NetWorkBuffer::PACKET_ERR;
            }

            for (size_t i = 0; i < frameData.size(); ++i)
            {
                frameData[i] = frameData[i] ^ masks[i % 4];
            }

            if (!fin)
            {
                if (!state)
                {
                    state = getOrCreateConnectionState(in);
                }
                if (!state->hasFragment)
                {
                    state->hasFragment = true;
                    state->payload.clear();
                    state->fragmentCount = 0;
                    state->startedAt = chrono::steady_clock::now();
                }
                state->payload.insert(state->payload.end(), frameData.begin(), frameData.end());
                ++state->fragmentCount;
                continue;
            }

            if (hasFragment)
            {
                state->payload.insert(state->payload.end(), frameData.begin(), frameData.end());
                ++state->fragmentCount;
                out.swap(state->payload);
                clearFragmentState(in);
            }
            else
            {
                out.swap(frameData);
            }

            return TC_NetWorkBuffer::PACKET_FULL;
        }
    }
    catch (exception &ex)
    {
        clearFragmentState(in);
        TLOGERROR( "[WebSocketProtocol::parseBin]" << "WebSocketProtocol parse catch exception: " << ex.what() << endl);
        return TC_NetWorkBuffer::PACKET_ERR;
    }
    
    return TC_NetWorkBuffer::PACKET_ERR;
}


bool WebSocketProtocol::isHttp(const vector<char> &requestBuf)
{
    if (requestBuf.size() < 1)
    {
        return false;
    }
    static string header = "GET /";
    size_t complen = requestBuf.size() >= header.size() ? header.size() : requestBuf.size();
    return strncmp(&requestBuf[0], header.c_str(), complen) == 0;
}

string WebSocketProtocol::buildErrResponse(int status)
{
    string errInfo, errContent;
    if (status == 403)
    {
        errInfo = "Forbidden";
        errContent = "<html>403 Forbidden</html>";
    }
    
    TC_HttpResponse response;
    response.setResponse(status, errInfo, errContent);
    response.setContentType("text/html;charset=utf-8");
    response.setConnection("close");
    return response.encode();
}

TC_NetWorkBuffer::PACKET_TYPE WebSocketProtocol::doHttpHandshake(TC_NetWorkBuffer &in, vector<char> &out)
{
    TC_HttpRequest httpRequest;
    vector<char> reqbuf = in.getBuffers();
    try
    {
        if (false == httpRequest.decode(&reqbuf[0], reqbuf.size()))
        {
            return TC_NetWorkBuffer::PACKET_ERR;
        }

        if (_funcValidator && (!_funcValidator(httpRequest)))
        {
            //不允许的数据源，回403
            TC_EpollServer::Connection *connection = (TC_EpollServer::Connection *) in.getConnection();
            if (connection)
            {
                connection->sendBufferDirect(buildErrResponse(403));
                in.clearBuffers();
            }
            return TC_NetWorkBuffer::PACKET_ERR;
        }
    }
    catch (const std::exception &e)
    {
        return TC_NetWorkBuffer::PACKET_ERR;
    }
    
    //直接对http回包进行握手
    string sResponse;
    int res = WebSocketProtocol::processHandshake(httpRequest, sResponse);
    if (res == 0)
    {
        TC_EpollServer::Connection *connection = (TC_EpollServer::Connection *) in.getConnection();
        if (connection)
        {
            connection->sendBufferDirect(sResponse);
            
            markHandshakeComplete(in);
            in.clearBuffers();
            return TC_NetWorkBuffer::PACKET_LESS;
        }
    }
    return TC_NetWorkBuffer::PACKET_ERR;
    
}


TC_NetWorkBuffer::PACKET_TYPE WebSocketProtocol::parse(TC_NetWorkBuffer &in, vector<char> &out)
{
    if (in.getBufferLength() == 0)
    {
        return TC_NetWorkBuffer::PACKET_LESS;
    }
    vector<char> tmp;
    if (!in.getHeader(in.getBufferLength() >= 5 ? 5 : 1, tmp))
    {
        return TC_NetWorkBuffer::PACKET_ERR;
    }
    
    if (isHandshakeComplete(in))
    {
        return parseBin(in, out);
    }
    else if (isHttp(tmp))
    {
        return doHttpHandshake(in, out);
    }
    else
    {
        return TC_NetWorkBuffer::PACKET_ERR;
    }
    
}


int WebSocketProtocol::decodeData(const string &sIn, string &sOut)
{
    /*
    unsigned int nMinExpectedSize = 0;
    uint64_t ullPayloadSize = 0;
    int iMasksOffset = 0;

    int iRet = parseDataHeader(sIn, nMinExpectedSize, ullPayloadSize, iMasksOffset);

    if(WebSocketProtocol::eSuccess != iRet)
    {
        LOG->error() << "[WebSocketProtocol::decodeData] error, parseDataHeader ret:" << iRet << endl;
        return iRet;
    }

    unsigned char masks[4];
    memcpy(masks, sIn.c_str() + iMasksOffset, 4);

    char* cpPayload = new char[ullPayloadSize + 1];
    memcpy(cpPayload, sIn.c_str() + iMasksOffset + 4, ullPayloadSize);
    for (uint64_t i = 0; i < ullPayloadSize; i++) 
    {
        cpPayload[i] = (cpPayload[i] ^ masks[i%4]);
    }

    sOut = string(cpPayload, ullPayloadSize);
    */
    
    sOut = sIn;
    
    return WebSocketProtocol::eSuccess;
}

void WebSocketProtocol::encodeData(const string &sIn, string &sOut)
{
    sOut.clear();
    
    uint64_t ullPayloadSize = sIn.length();
    
    char cFlag = WebSocketProtocol::ucBinPayloadFlag;
    
    sOut.append(&cFlag, 1);
    
    char cBasicSize = 0;
    if (ullPayloadSize <= 125)
    {
        cBasicSize = ullPayloadSize;
        sOut.append(&cBasicSize, 1);
    }
    else if (ullPayloadSize > 125 && ullPayloadSize <= 65535)
    {
        cBasicSize = 126;
        sOut.append(&cBasicSize, 1);
        
        char len[2];
        len[0] = (ullPayloadSize >> 8) & 255;
        len[1] = (ullPayloadSize) & 255;
        sOut.append(len, 2);
    }
    else
    {
        cBasicSize = 127;
        sOut.append(&cBasicSize, 1);
        
        char len[8];
        len[0] = (ullPayloadSize >> 56) & 255;
        len[1] = (ullPayloadSize >> 48) & 255;
        len[2] = (ullPayloadSize >> 40) & 255;
        len[3] = (ullPayloadSize >> 32) & 255;
        len[4] = (ullPayloadSize >> 24) & 255;
        len[5] = (ullPayloadSize >> 16) & 255;
        len[6] = (ullPayloadSize >> 8) & 255;
        len[7] = (ullPayloadSize) & 255;
        sOut.append(len, 8);
    }
    
    sOut.append(sIn);
}

int WebSocketProtocol::processHandshake(const TC_HttpRequest &request, string &response)
{
    try
    {
        response.clear();
        
        int iVersion = TC_Common::strto<int>(request.getHeader(Sec_WebSocket_Version));
        if (iValidVersion != iVersion)
        {
            TLOGERROR( "[WebSocketProtocol::processHandshake] error version:" << iVersion << endl);
            return WebSocketProtocol::eErrorVersion;
        }
        
        string sServerKey = request.getHeader(Sec_WebSocket_Key);
        
        sServerKey += Server_Key_Padding;
        
        char cServerKey[30] = {0};
        vector<char> shaSign = TC_SHA::sha1bin(sServerKey.c_str(),sServerKey.length());
        int iKeyLen = TC_Base64::encode( (const unsigned char *)(&shaSign[0]), shaSign.size() > 20 ? 20 :shaSign.size() , cServerKey);
        response = WS_Handshake_Header + string(cServerKey, iKeyLen) + WS_Handshake_Tail;
        
        //LOG->debug() << "[WebSocketProtocol::processHandshake]response:\r\n" << response<< endl;
        
        return WebSocketProtocol::eSuccess;
        
    }
    catch (exception &ex)
    {
        TLOGERROR( "[WebSocketProtocol::processHandshake] error:" << ex.what() << endl);
    }
    catch (...)
    {
        TLOGERROR( "[WebSocketProtocol::processHandshake] error: unknow error." << endl);
    }
    
    return WebSocketProtocol::eExceptionErr;
}

int WebSocketProtocol::encodeAndSend(const string &sData, CurrentPtr current)
{
    try
    {
        string sBuff;
        encodeData(sData, sBuff);
        
        if (sBuff.length() > 0)
        {
            current->sendResponse(sBuff.c_str(), sBuff.length());
        }
        
        return WebSocketProtocol::eSuccess;
        
    }
    catch (exception &ex)
    {
        TLOGERROR( "[WebSocketProtocol::sendData] error:" << ex.what() << endl );
    }
    catch (...)
    {
        TLOGERROR( "[WebSocketProtocol::sendData] error: unknow error." << endl);
    }
    
    return WebSocketProtocol::eExceptionErr;
}


}

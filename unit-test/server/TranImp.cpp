#include "TranImp.h"
#include "HelloServer.h"

using namespace tars;

TranImp::TranImp()
{
}

///////////////////////////////////////////////////////////////////////////////
void TranImp::initialize()
{
	Application::getCommunicator()->stringToProxy(g_TransDstServerObj, _servantPrx);
	ProxyProtocol proto;
	proto.requestFunc = ProxyProtocol::streamRequest;
	proto.responseFunc = ProxyProtocol::tupResponse;

	_servantPrx->tars_set_protocol(proto);
}

namespace {
struct ForwardCallback : ServantCallback
{
    ForwardCallback(const ServantPtr &servant, const CurrentPtr &current, int id)
        : ServantCallback("ServantCallback", servant, current), clientId(id) {}
    const int clientId;
};

// TUP uses a length-prefixed RequestPacket in both directions.
RequestPacket decodeFrame(const vector<char> &input)
{
    if (input.size() < sizeof(uint32_t))
        throw std::runtime_error("Truncated TUP frame");
    TarsInputStream<> is;
    is.setBuffer(input.data() + sizeof(uint32_t), input.size() - sizeof(uint32_t));
    RequestPacket packet;
    packet.readFrom(is);
    return packet;
}

void encodeFrame(RequestPacket &packet, int id, vector<char> &output)
{
    packet.iRequestId = id;
    TarsOutputStream<> os;
    packet.writeTo(os);
    const uint32_t length = htonl(sizeof(uint32_t) + os.getLength());
    output.resize(sizeof(length) + os.getLength());
    memcpy(output.data(), &length, sizeof(length));
    memcpy(output.data() + sizeof(length), os.getBuffer(), os.getLength());
}
}

void TranImp::async_call(tars::CurrentPtr current, vector<char> &response)
{
    // Independent clients can reuse the same ID on the shared downstream proxy.
    const int id = _servantPrx->tars_gen_requestid();
    vector<char> request;
    auto packet = decodeFrame(current->getRequestBuffer());
    ServantProxyCallbackPtr cb(new ForwardCallback(this, current, packet.iRequestId));
    encodeFrame(packet, id, request);
    current->setResponse(false);
    _servantPrx->rpc_call_async(id, packet.sFuncName, request.data(), request.size(), cb);
}

std::atomic<int> wup_trans_count(0);

int TranImp::doRequest(tars::CurrentPtr current, vector<char> &response) {

	++wup_trans_count;

    async_call(current, response);

    return 0;
}

int TranImp::doResponse(ReqMessagePtr resp) {
    ForwardCallback *cb = dynamic_cast<ForwardCallback *>(resp->callback.get());

    if (cb) {
        vector<char> &buff = resp->response->sBuffer;

        if (!buff.empty()) {
            TLOGDEBUG("end remote call, req len:" << buff.size() << endl);
            vector<char> reply;
            auto packet = decodeFrame(buff);
            encodeFrame(packet, cb->clientId, reply);
            cb->getCurrent()->sendResponse(reply.data(), reply.size());
        }
    }

    return 0;
}

void TranImp::destroy() {
}

///////////////////////////////////////////////////////////////////////////////

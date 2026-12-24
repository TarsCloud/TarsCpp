#include "servant/Message.h"
#include "servant/ServantProxy.h"
#include "servant/Communicator.h"

namespace tars
{

void ReqMessage::init(CallType eCallType, ServantProxy *prx)
{
	eStatus        = ReqMessage::REQ_REQ;
	eType          = eCallType;
	bFromRpc       = false;

	callback       = NULL;
	proxy          = prx;
	pObjectProxy   = NULL;

	request.iRequestId = 1;
	response       = std::make_shared<ResponsePacket>();
	sReqData       = std::make_shared<TC_NetWorkBuffer::Buffer>();
	pMonitor       = NULL;

	beginSteadyMs  = TC_SteadyClock::ms();
	iBeginTime     = TNOWMS;
	iEndTime       = 0;
	adapter        = NULL;
	bPush          = false;
	sched          = NULL;
	iCoroId        = 0;
}

ReqMessage::~ReqMessage()
{
	if(deconstructor)
	{
		deconstructor();
	}

	if(pMonitor != NULL)
	{
		delete pMonitor;
		pMonitor = NULL;
	}
}

/////////////////////////////////////////////////////////////////////////////
bool ReqMonitor::wait()
{
    // Even when notify() wins the race, acquire the mutex before reading
    // the response or destroying the request and its condition variable.
    std::unique_lock<std::mutex> lock(mutex);
    cond.wait(lock, [&] {
        return bMonitorFin || msg->proxy->tars_communicator()->isTerminating();
    });
    return bMonitorFin;
}

void ReqMonitor::notify()
{
	std::unique_lock<std::mutex> lock(mutex);
	bMonitorFin = true;
	cond.notify_one();
}

}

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
#pragma once

#include "util/tc_epoll_server.h"
#include "tup/RequestF.h"
#include "tup/tup.h"
#include "servant/BaseF.h"
#include "ReqTime.h"

namespace tars
{

class ServantHandle;

//////////////////////////////////////////////////////////////
/**
 * 当前请求的上下文
 */
class SVT_DLL_API Current : public TC_HandleBase
{
public:
    typedef std::map<string, string>    TARS_STATUS;

//    typedef std::vector<char>           TARS_BUFFER;

    /**
     * 构造函数
     * @param pServantHandle
     */
    Current(const shared_ptr<ServantHandle> &pServantHandle);

#ifdef TARS_STD_SHARED_PTR
    static std::shared_ptr<Current> acquire(const shared_ptr<ServantHandle> &pServantHandle);
#else
    static TC_AutoPtr<Current> acquire(const shared_ptr<ServantHandle> &pServantHandle);
#endif

    void destroySelf() override;

    /**
     * 析构
     */
    ~Current();

    /**
     * 获取IP
     * @return string
     */
    const string &getIp() const;

    /**
     * get host name
     * @return
     */
	const string &getHostName() const;

	/**
     * 获取端口
     * @return int
     */
    int getPort() const;

    /**
     * 获取uid
     * @return uint32
     */
	uint32_t getUId() const;

	/**
     * 获取fd
     * @return int
     */
	int getFd() const { return _data->fd(); }

    /**
     * 是否函数返回时发送响应包给客户端
     * @return bool
     */
    bool isResponse() const;

    /**
     * 设置连接的关闭类型，详情参看TC_EpollServer::EM_CLOSE_T
     */
    void setCloseType(int type);

    /**
     * 获取连接关闭类型，详情请参考TC_EpollServer::EM_CLOSE_T类型
     */
    int getCloseType() const;

    /**
     * 设置是否自动回响应包
     */
    void setResponse(bool value) { _response = value; }

    /**
     * 设置返回的context(仅TARS协议有效)
     */
    void setResponseContext(const map<std::string, std::string> & context){_responseContext = context;}

    /**
     * 获取返回的context(仅TARS协议有效)
     */
    const map<std::string, std::string> & getResponseContext() const {return _responseContext;}

    /**
     * 关闭当前连接
     */
    void close();

    /**
     * 获取所属的ServantHandle
     */
    ServantHandle* getServantHandle();

    /**
     * 当前此服务端的名称: app.server, 给调用链使用
     * @return
     */
    string getModuleName();

    /**
     * 获取来源的Adapter
     * @return TC_EpollServer::BindAdapter*
     */
    TC_EpollServer::BindAdapter* getBindAdapter();

    /**
     * 获取请求buffer
     * @return string
     */
    const vector<char> &getRequestBuffer() const;

    /**
     * 获取服务Servant名称
     * @return string
     */
    string getServantName() const;

    /**
     * 请求的协议的版本号(仅TARS协议有效)
     *
     * @return short
     */
    short getRequestVersion() const;

    /**
     * 扩展map(仅TARS协议有效)
     * @return map<string,string>&
     */
    map<string, string>& getContext();

    /**
     * 获取保存状态信息，比如染色等(仅TARS协议有效)
     * @return map<string,string>&
     */
    const map<string, string>& getRequestStatus() const;

    /**
     * 函数名称(仅TARS协议有效)
     * @return string
     */
    string getFuncName() const;

    /**
     * 请求ID(仅TARS协议有效)
     * @return int
     */
    uint32_t getRequestId() const;

    /**
     * 获取包类型(仅TARS协议有效)
     * @return char
     */
    char getPacketType() const;

    /**
     * 获取消息类型(仅TARS协议有效)
     * @return tars::Int32
     */
    Int32 getMessageType() const;

	/**
	 * 获取接收到请求的时间
	 */
	struct timeval getRecvTime() const;

    /**
     * 数据接收到时间(微秒)
     * @return
     */
    int64_t recvTimeStampUs() const;

//	/**
//	 * 设置是否上报状态报告
//	 */
//	void setReportStat(bool bReport);

	/**
	 * 获取RequestPacket
	 * @return
	 */
	const RequestPacket &getBasePacket() const { return _request; }

    /**
     * tars协议的发送响应数据(仅TARS协议有效)
     * @param iRet
     * @param status
     * @param buffer
     */
    void sendResponse(int iRet);

    /**
     * tars协议的发送响应数据(仅TARS协议有效), 直接swapbuffer , 这样可以不用copy 数据
     * @param iRet
     * @param status
     * @param buffer
     */
	void sendResponse(int iRet, tars::TarsOutputStream<tars::BufferWriterVector>& os);

    /**
     * tars协议的发送响应数据(仅TARS协议有效), 直接swapbuffer , 这样可以不用copy 数据
     * @param iRet
     * @param status
     * @param buffer
     */
	void sendResponse(int iRet, tup::UniAttribute<tars::BufferWriterVector, tars::BufferReader>& attr);

	/**
	 * tars协议的发送响应数据(仅TARS协议有效), 给底层包iRet和sBuffer复制, 序列化后发送, 生成的代码中调用
	 * @param iRet
	 * @param buff
	 */
	void sendResponse(int iRet, const vector<char> &buff);

    /**
     * tars协议的发送响应数据(仅TARS协议有效), 给底层包iRet和sBuffer复制, 序列化后发送, 生成的代码中调用
     * @param iRet
     * @param buff
     */
    void sendResponse(int iRet, const string &buff);
    
	/**
     * 普通协议的发送响应数据(非TARS协议有效), 直接发送buff裸数据
     * @param buff
     * @param len
     */
    void sendResponse(const char* buff, uint32_t len);

    /**
     * tars协议使用
     * @param iRet
     * @param response
     * @param status
     * @param sResultDesc
     * @param push
     */
	void sendResponse(int iRet, ResponsePacket &response, const map<string, string>& status, const string& sResultDesc);
    
    /**
     * push callback机制中, 针对Push消息的应答数据(自动生成的代码中使用, 一般业务不主动使用该函数)
     * @param buff
     * @param len
     */
    void sendPushResponse(int iRet, const string &funcName, TarsOutputStream<BufferWriterVector>& oss, const map<string, string> &context = tars::Current::TARS_STATUS());
    void sendPushResponse(int iRet, const string &funcName , vector<char> &buff );

    /**
     * 设置调用链追踪信息，服务端主动回包时用
     * @param traceCall
     * @param traceKey
     */
	void setTrace(bool traceCall, const string& traceKey);

    /**
     * 是否需要追踪调用链
     */
	bool isTraced() const;

    /**
     * 调用链追踪Key
     */
	const string &getTraceKey() const;

	/**
	 * 服务器端连接是否还存在
	 * @return
	 */
	bool connectionExists() const;
protected:

    friend class ServantHandle;
    void sendResponseImpl(int iRet, ResponsePacket& response, const map<string, string>& status,
                          const string& sResultDesc, bool movePayload);

    friend class Application;

    /**
     * 初始化
     * @param stRecvData
     */
    void initialize(const shared_ptr<TC_EpollServer::RecvContext> &data);

	/**
     * 初始化
     * @param stRecvData
     */
    void initializeClose(const shared_ptr<TC_EpollServer::RecvContext> &data);

    /**
     * 初始化
     * @param buffer
     * @param length
     */
    void initialize(const char* buffer, size_t length);

//    /**
//     * 服务端上报状态，针对单向调用及TUP调用
//     */
//    void reportToStat(const string & sObj);

    /**
     * 设置cookie
     */
    void setCookie(const map<string, string> &cookie)
    {
        _cookie = cookie;
    }

    /**
     * 获取cookie
     */
    map<string, string> & getCookie()
    {
        return _cookie;
    }

protected:
    /**
     * 相关时间戳
     */
    ReqTime _reqTime;

    /**
     * 操作类指针
     */
    shared_ptr<ServantHandle>            _servantHandle;

    /**
     * 接收到的数据
     */
	shared_ptr<TC_EpollServer::RecvContext> _data;

    /**
     * 客户端请求包
     */
    RequestPacket            _request;

    /**
     * 响应
     */
    bool                    _response;

    /**
     * 接口处理的返回值
     */
    int                     _ret;

//    /**
//     * 是否上报stat
//     */
//    bool                    _reportStat;

    /**
     * 设置额外返回的内容
     */
    map<std::string, std::string> _responseContext;

    /**
     * cookie
     */
    map<string, string>     _cookie;

    /**
     * 是否是tars协议
     */
    bool 					_isTars = false;
    
    bool                	_traceCall;
    string              	_traceKey;
    uint64_t                _ownerTid = 0;
};
//////////////////////////////////////////////////////////////
}

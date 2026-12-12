WebSocketServer 示例用于演示 `WebSocketProtocol` 的最小可运行闭环：

1. 服务进程同时暴露两个端口：
   - `18081`：返回浏览器测试页
   - `18082`：处理 WebSocket 握手与消息收发
2. 浏览器访问测试页后，可直接连接 `ws://127.0.0.1:18082/ws` 并发送文本消息。
3. 服务端会返回一段文本，包含服务端时间、客户端地址和收到的消息内容。

启动方式示例：

```bash
cd tarscpp/build
cmake --build . --target WebSocketServer
./bin/WebSocketServer --config=../examples/WebSocketServer/config.conf
```

随后在浏览器打开：

```text
http://127.0.0.1:18081/
```

## 使用 TC_HttpAsync 客户端

同一个客户端可以同时发起 HTTP 请求和多条 WebSocket 连接。每条连接都有独立的 ID。下面的示例在握手成功后发送一条文本消息，收到回复后发起关闭。

```cpp
#include "util/tc_http_async.h"
#include <iostream>

using namespace tars;

struct Echo : TC_HttpAsync::WebSocketCallback
{
    explicit Echo(TC_HttpAsync &client) : client(client) {}
    TC_HttpAsync &client;

    void onOpen(uint32_t id, const TC_HttpResponse &) override
    {
        client.sendWebSocket(id, "hello");
    }

    void onMessage(uint32_t id, const std::string &data, bool binary) override
    {
        std::cout << data << std::endl;
        client.closeWebSocket(id);
    }

    void onFailed(uint32_t id, const std::string &error) override
    {
        std::cerr << id << " " << error << std::endl;
    }
};

int main()
{
    TC_HttpAsync client;
    client.setTimeout(3000);
    client.start();
    client.doAsyncWebSocket("ws://127.0.0.1:18082/ws", new Echo(client));
    client.waitForAllDone(10000);
}
```

- 回调在网络线程运行。请在 `onOpen` 后发送，避免在回调中阻塞或调用 `waitForAllDone`。
- `sendWebSocket(id, data, true)` 发送二进制消息。默认发送 UTF-8 文本。单条消息最大为 16 MiB。返回 `true` 表示已入队，连接未就绪、正在关闭或队列已满时返回 `false`。
- `setTimeout` 对 WebSocket 只限制连接和握手。客户端自动回复 Ping。调用 `closeWebSocket` 后最多等待 5 秒完成关闭握手。此示例服务端忽略 Close 帧，可能看到关闭超时。异常时先调用 `onFailed`，再调用 `onClose`。
- `wss://` 需要开启 `TARS_SSL`，默认使用 OpenSSL 的信任路径并校验证书及主机名。使用私有 CA 时，可在启动前调用 `client.setCtx(TC_OpenSSL::newCtx("ca.pem", "", "", false, ""))`。

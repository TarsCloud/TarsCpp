#include "util/tc_docker.h"
#include "util/tc_epoll_server.h"
#include "util/tc_http.h"
#include "util/tc_json.h"
#include "gtest/gtest.h"

using namespace tars;
using namespace std;

namespace {
// Exercise the real HTTP client without pulling images or removing a developer's
// container called "test". Each test has its own Docker API endpoint and state.
class DockerApi : public TC_EpollServer::Handle
{
    bool created = false;
    bool running = false;
public:
    void initialize() override {}
    void handle(const shared_ptr<TC_EpollServer::RecvContext>& data) override
    {
        TC_HttpRequest request;
        request.decode(data->buffer().data(), data->buffer().size());
        const auto route = request.getMethod() + " " + request.getRequest();
        int status = 200;
        string body = "{}";
        if (route == "POST /v1.44/images/create?fromImage=example:latest")
            body = R"({"status":"pulled"})";
        else if (route == "POST /v1.44/containers/create?name=test")
        {
            auto obj = JsonValueObjPtr::dynamicCast(TC_Json::getValue(request.getContent()));
            if (!obj || !obj->value.count("Image") || !obj->value.count("HostConfig"))
                status = 400;
            else
            {
                created = true;
                status = 201;
                body = R"({"Id":"test"})";
            }
        }
        else if (created && route == "POST /v1.44/containers/test/start")
            running = true;
        else if (running && route == "POST /v1.44/containers/test/stop?t=10")
            running = false;
        else if (created && route == "GET /v1.44/containers/test/json")
            body = running ? R"({"Running":true})" : R"({"Running":false})";
        else if (route == "DELETE /v1.44/containers/test?force=true")
            created = running = false;
        else if (route == "GET /v1.44/images/example:latest/json")
            body = R"({"Id":"sha256:abc"})";
        else
        {
            status = 404;
            body = R"({"message":"not found"})";
        }
        TC_HttpResponse response;
        response.setConnection("close");
        response.setResponse(status, status == 404 ? "Not Found" : "OK", body);
        auto send = data->createSendContext();
        send->buffer()->setBuffer(response.encode());
        sendResponse(send);
    }
};

class TestDocker : public TC_Docker
{
public:
    void useLocalPort(uint16_t port) { _dockerUrl = "127.0.0.1:" + to_string(port); }
};

class DockerTest : public testing::Test
{
protected:
    TC_EpollServer server;
    thread worker;
    TestDocker docker;
    string path;

    void SetUp() override
    {
#if TARGET_PLATFORM_WINDOWS
        TC_Socket socket;
        socket.createSocket();
        socket.bind("127.0.0.1", 0);
        string host;
        uint16_t port;
        socket.getSockName(host, port);
        socket.close();
        docker.useLocalPort(port);
        const string endpoint = "tcp -h 127.0.0.1 -p " + to_string(port);
#else
        char dir[] = "/tmp/tars-docker-XXXXXX";
        ASSERT_NE(nullptr, mkdtemp(dir));
        path = string(dir) + "/api.sock";
        docker.setDockerUnixLocal(path);
        const string endpoint = "tcp -h " + path + " -p 0";
#endif
        docker.setRequestTimeout(3000);
        auto adapter = server.createBindAdapter<DockerApi>("Docker", endpoint, 1);
        adapter->setProtocol(TC_NetWorkBuffer::parseHttp);
        server.bind(adapter);
        worker = thread([this]{ server.waitForShutdown(); });
    }

    void TearDown() override
    {
        if (worker.joinable())
        {
            server.terminate();
            worker.join();
        }
#if !TARGET_PLATFORM_WINDOWS
        if (!path.empty())
        {
            unlink(path.c_str());
            rmdir(path.substr(0, path.rfind('/')).c_str());
        }
#endif
    }

    bool create()
    {
        return docker.create("test", "example:latest", {"sleep", "100"}, {}, {},
                             {{"/tmp", "/data"}}, {{"80/tcp", {"127.0.0.1", 8080}}},
                             "", 0, "host", "none", true, false);
    }
};

TEST_F(DockerTest, pull)
{
    ASSERT_TRUE(docker.pull("example:latest")) << docker.getErrMessage();
    EXPECT_EQ(R"({"status":"pulled"})", docker.getResponseMessage());
}

TEST_F(DockerTest, pullNotExists)
{
    EXPECT_FALSE(docker.pull("missing:latest"));
    EXPECT_EQ(R"({"message":"not found"})", docker.getErrMessage());
}

TEST_F(DockerTest, createAndStart)
{
    ASSERT_TRUE(docker.pull("example:latest"));
    ASSERT_TRUE(create()) << docker.getErrMessage();
    ASSERT_TRUE(docker.start("test"));
    ASSERT_TRUE(docker.inspectContainer("test"));
    EXPECT_EQ(R"({"Running":true})", docker.getResponseMessage());
}

TEST_F(DockerTest, stop)
{
    ASSERT_TRUE(create());
    ASSERT_TRUE(docker.start("test"));
    ASSERT_TRUE(docker.stop("test", 10));
    ASSERT_TRUE(docker.inspectContainer("test"));
    EXPECT_EQ(R"({"Running":false})", docker.getResponseMessage());
}

TEST_F(DockerTest, inspectContainer)
{
    ASSERT_TRUE(create());
    ASSERT_TRUE(docker.inspectContainer("test"));
    EXPECT_EQ(R"({"Running":false})", docker.getResponseMessage());
}

TEST_F(DockerTest, inspectContainerNotExists)
{
    ASSERT_TRUE(create());
    ASSERT_TRUE(docker.remove("test", true));
    EXPECT_FALSE(docker.inspectContainer("test"));
    EXPECT_EQ(R"({"message":"not found"})", docker.getErrMessage());
}

TEST_F(DockerTest, start)
{
    EXPECT_FALSE(docker.start("test"));
    ASSERT_TRUE(create());
    EXPECT_TRUE(docker.start("test"));
}

TEST_F(DockerTest, inspectImage)
{
    ASSERT_TRUE(docker.pull("example:latest"));
    ASSERT_TRUE(docker.inspectImage("example:latest"));
    EXPECT_EQ(R"({"Id":"sha256:abc"})", docker.getResponseMessage());
}
}

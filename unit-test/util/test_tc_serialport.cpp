#include "util/tc_serialport.h"
#include "util/tc_network_buffer.h"
#include "gtest/gtest.h"
#include <future>
#if !TARGET_PLATFORM_WINDOWS
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#endif

using namespace std;
using namespace tars;

namespace {
class UtilSerialPortTest : public testing::Test {};

vector<uint8_t> cmd_recv = { 0x02, 0x00, 0x00, 0x01, 0x00, 0x33, 0x31 };

TC_NetWorkBuffer::PACKET_TYPE onParser1(TC_NetWorkBuffer &buffer, vector<char> &out)
{
    if(buffer.empty())
    {
        return TC_NetWorkBuffer::PACKET_LESS;
    }

    out = buffer.getBuffers();
    cout << "onSerialParser:" << TC_Common::bin2str(out.data(), out.size()) << endl;
    // 如果out的前面部分和cmd_recv相等, 丢弃前面的部分
    while(out.size() >= cmd_recv.size())
    {
        if(std::equal(cmd_recv.begin(), cmd_recv.end(), out.begin()))
        {
            buffer.moveHeader(cmd_recv.size());
            out = buffer.getBuffers();
        }
        else
        {
            break;
        }
    }

    if(out.empty())
    {
        return TC_NetWorkBuffer::PACKET_LESS;
    }

    if(out[out.size() - 1] != 0x0d)
    {
        cout << "onSerialParser:" << TC_Common::bin2str(out.data(), out.size()) << ", not end with 0x0d, wait..." << endl;
        return TC_NetWorkBuffer::PACKET_LESS;
    }
	buffer.moveHeader(out.size());

	return TC_NetWorkBuffer::PACKET_FULL;
}

TEST_F(UtilSerialPortTest, list)
{
	TC_SerialPortGroup serialPortGroup;
	serialPortGroup.initialize();

	auto comPorts = serialPortGroup.getComPorts();

	cout << TC_Common::tostr(comPorts.begin(), comPorts.end(), ", ") << endl;
}

TC_NetWorkBuffer::PACKET_TYPE onParser2(TC_NetWorkBuffer &buffer, vector<char> &out)
{
	// LOG_DEBUG << "onSerialParser:" << buffer.getBufferLength() << endl;
	if(buffer.getBufferLength() < 4)
	{
		return TC_NetWorkBuffer::PACKET_LESS;
	}

	out = buffer.getBuffers();

	if(out[0] != (char)0x2f)
	{
		return TC_NetWorkBuffer::PACKET_ERR;
	}

    uint8_t len = out[1];
    if(out.size() < len)
    {
        return TC_NetWorkBuffer::PACKET_LESS;
    }

    out = vector<char>(out.begin(), out.begin() + len);

    buffer.moveHeader(out.size());
    return TC_NetWorkBuffer::PACKET_FULL;
}
		

#if !TARGET_PLATFORM_WINDOWS
// A private pseudo-terminal exercises real serial I/O without writing to a device.
class Terminal
{
public:
    int master = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
    ~Terminal() { if (master >= 0) ::close(master); }
    string openSlave()
    {
        if (master < 0 || grantpt(master) || unlockpt(master)) return {};
        const char* name = ptsname(master);
        if (!name) return {};
        return string(name);
    }
    bool respond(const string& reply)
    {
        pollfd event{master, POLLIN, 0};
        char request;
        return poll(&event, 1, 3000) == 1 && ::read(master, &request, 1) == 1 &&
               request == '?' && ::write(master, reply.data(), reply.size()) == ssize_t(reply.size());
    }
};

struct SerialCallback : TC_SerialPort::RequestCallback
{
    weak_ptr<TC_SerialPort> sync;
    promise<vector<char>> received;
    void onClose() override {}
    void onSucc(vector<char>&& data) override
    {
        if (auto port = sync.lock()) port->notify(std::move(data));
        else received.set_value(std::move(data));
    }
};

void roundTrip(TC_SerialPort::onparser_callback parser, const string& reply, bool sync)
{
    Terminal terminal;
    TC_SerialPort::Options opts;
    opts.portName = terminal.openSlave();
    ASSERT_FALSE(opts.portName.empty());
    opts.baudRate = B9600;
    TC_SerialPortGroup group;
    group.initialize();
    auto callback = make_shared<SerialCallback>();
    auto port = group.create(opts, parser, callback);
    vector<char> data;
    if (sync)
    {
        callback->sync = port;
        auto peer = async(launch::async, [&]{ return terminal.respond(reply); });
        EXPECT_EQ(cv_status::no_timeout, port->sendRequestAndResponse("?", 1, data, true, 4000));
        EXPECT_TRUE(peer.get());
    }
    else
    {
        auto result = callback->received.get_future();
        port->sendRequest("?", 1);
        EXPECT_TRUE(terminal.respond(reply));
        auto status = result.wait_for(chrono::seconds(3));
        EXPECT_EQ(future_status::ready, status);
        if (status == future_status::ready) data = result.get();
    }
    EXPECT_EQ(reply, string(data.begin(), data.end()));
    group.erase(port);
    group.terminate();
}
#endif

TEST_F(UtilSerialPortTest, test1)
{
    TC_NetWorkBuffer input(nullptr);
    vector<char> out;
    input.addBuffer("ok", 2);
    EXPECT_EQ(TC_NetWorkBuffer::PACKET_LESS, onParser1(input, out));
    input.addBuffer("\r", 1);
    ASSERT_EQ(TC_NetWorkBuffer::PACKET_FULL, onParser1(input, out));
    EXPECT_EQ("ok\r", string(out.begin(), out.end()));
    EXPECT_TRUE(input.empty());
#if !TARGET_PLATFORM_WINDOWS
    roundTrip(onParser1, "ok\r", true);
#endif
}

TEST_F(UtilSerialPortTest, test2)
{
    TC_NetWorkBuffer input(nullptr);
    vector<char> out;
    const string frame("/\x05" "abc", 5);
    input.addBuffer(frame.data(), 4);
    EXPECT_EQ(TC_NetWorkBuffer::PACKET_LESS, onParser2(input, out));
    input.addBuffer("c", 1);
    ASSERT_EQ(TC_NetWorkBuffer::PACKET_FULL, onParser2(input, out));
    EXPECT_EQ(frame, string(out.begin(), out.end()));
    EXPECT_TRUE(input.empty());
#if !TARGET_PLATFORM_WINDOWS
    roundTrip(onParser2, frame, false);
#endif
}
}

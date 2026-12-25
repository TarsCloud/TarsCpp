
#include "hello_test.h"
#include "servant/AuthLogic.h"

namespace
{

const string AUTH_OBJECT = "TestApp.HelloServer.AuthObj";
const string AUTH_ACCESS_KEY = "tars-test-user";
const string AUTH_SECRET_KEY = "123456";

BasicAuthInfo createAuthInfo(const string &object = AUTH_OBJECT)
{
	BasicAuthInfo info;
	info.sObjName = object;
	info.sAccessKey = AUTH_ACCESS_KEY;
	info.sSecretKey = AUTH_SECRET_KEY;
	return info;
}

TC_EpollServer::BindAdapterPtr createAuthAdapter(TC_EpollServer &server,
	const string &accessKey = AUTH_ACCESS_KEY)
{
	auto adapter = std::make_shared<TC_EpollServer::BindAdapter>(&server);
	adapter->setAkSkCallback(accessKey, AUTH_SECRET_KEY,
		TC_Transceiver::onserververifyauth_callback());
	return adapter;
}

BasicAuthPackage decodeAuthPackage(const vector<char> &request)
{
	TarsInputStream<BufferReader> is;
	is.setBuffer(request.data(), request.size());
	BasicAuthPackage pkg;
	pkg.readFrom(is);
	return pkg;
}

vector<char> encodeAuthPackage(BasicAuthPackage &pkg)
{
	TarsOutputStream<BufferWriterVector> os;
	pkg.writeTo(os);
	return os.getByteBuffer();
}

AUTH_STATE verifyAuthPackage(const vector<char> &request,
	TC_EpollServer::BindAdapterPtr &adapter, const string &object = AUTH_OBJECT)
{
	return defaultProcessAuthReq(request.data(), request.size(), adapter, object);
}

} // namespace

TEST_F(HelloTest, authSyncServerCommunicator)
{
	transServerCommunicator([&](Communicator *comm){
		checkSync(comm, "AuthObjAdapter");
	});
}

TEST_F(HelloTest, authASyncGlobalCommunicatorInCoroutine)
{
	transInCoroutineServerCommunicator([&](Communicator *comm){
		checkASync(comm, "AuthObjAdapter");
	});
}

TEST(AuthLogicTest, rejectsReplayedAuthenticationPackage)
{
	TC_EpollServer server;
	auto adapter = createAuthAdapter(server);
	auto captured = defaultCreateAuthReq(createAuthInfo());

	EXPECT_EQ(AUTH_SUCC, verifyAuthPackage(captured, adapter));
	EXPECT_EQ(AUTH_ERROR, verifyAuthPackage(captured, adapter));
	EXPECT_EQ(AUTH_SUCC, verifyAuthPackage(defaultCreateAuthReq(createAuthInfo()), adapter));
}

TEST(AuthLogicTest, bindsAuthenticationProofToObject)
{
	TC_EpollServer server;
	auto adapter = createAuthAdapter(server);
	auto request = defaultCreateAuthReq(createAuthInfo());
	auto pkg = decodeAuthPackage(request);
	pkg.sObjName = "TestApp.HelloServer.OtherObj";
	request = encodeAuthPackage(pkg);

	EXPECT_EQ(AUTH_ERROR, verifyAuthPackage(request, adapter, pkg.sObjName));
}

TEST(AuthLogicTest, bindsAuthenticationProofToAccessKey)
{
	TC_EpollServer server;
	const string otherAccessKey = "other-tars-test-user";
	auto adapter = createAuthAdapter(server, otherAccessKey);
	auto request = defaultCreateAuthReq(createAuthInfo());
	auto pkg = decodeAuthPackage(request);
	pkg.sAccessKey = otherAccessKey;
	request = encodeAuthPackage(pkg);

	EXPECT_EQ(AUTH_ERROR, verifyAuthPackage(request, adapter));
}

TEST(AuthLogicTest, rejectsAuthenticationWithoutNonce)
{
	TC_EpollServer server;
	auto adapter = createAuthAdapter(server);
	auto request = defaultCreateAuthReq(createAuthInfo());
	auto pkg = decodeAuthPackage(request);
	pkg.sHashMethod = "sha1";
	request = encodeAuthPackage(pkg);

	EXPECT_EQ(AUTH_NOT_SUPPORT_ENC, verifyAuthPackage(request, adapter));
}


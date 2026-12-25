//
// Created by jarod on 2020/2/20.
//

#include "util/tc_http.h"
#include "util/tc_common.h"
#include "util/tc_file.h"
#include "util/tc_http_async.h"
#include "gtest/gtest.h"

using namespace tars;

class UtilHttpTest : public testing::Test
{
public:
	//添加日志
	static void SetUpTestCase()
	{
//		cout<<"SetUpTestCase"<<endl;
	}
	static void TearDownTestCase()
	{
//		cout<<"TearDownTestCase"<<endl;
	}
	virtual void SetUp()   //TEST跑之前会执行SetUp
	{
//		cout<<"SetUp"<<endl;
	}
	virtual void TearDown() //TEST跑完之后会执行TearDown
	{
//		cout<<"TearDown"<<endl;
	}
};

TEST_F(UtilHttpTest, testCheckRequestURL)   //此时使用的是TEST_F宏
{
	string s = string("GET /a/b?name=value&ccc=ddd HTTP/1.1\r\n")
		+string("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n")
		+string("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n")
		+string("Accept-Encoding: gzip\r\n")
		+string("Accept-Language: zh-cn,zh;q=0.5\r\n")
		+string("Connection: close\r\n")
		+string("Host: www.qq.com\r\n")
		+string("Q-GUID: 08f0373a192a45778cc8567d1c641475\r\n")
		+string("Q-UA: SQB12_GA/120450&SMTT_3/020100&SYM3&201514&E71&V2\r\n")
		+string("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	TC_HttpRequest req;
	ASSERT_TRUE(req.decode(s));
	ASSERT_TRUE(req.getRequestUrl() == "/a/b");
	ASSERT_TRUE(req.getURL().getDomain() == "www.qq.com");
}

TEST_F(UtilHttpTest, testHttp)   //此时使用的是TEST_F宏
{
	TC_HttpRequest stHttpReq;
	stHttpReq.setCacheControl("no-cache");
	stHttpReq.setGetRequest("http://www.qq.com/", true);
	TC_HttpResponse stHttpRsp;
	int ret = stHttpReq.doRequest(stHttpRsp, 3000);

	ASSERT_TRUE(ret == 0);
//	cout << ret << ":" << stHttpRsp.getContent() << endl;

//	cout << "\n\n==============================\n" << stHttpRsp.getContent().size() << endl;
//	cout << stHttpRsp.genHeader() << endl;
}

TEST_F(UtilHttpTest, testEncodeString)   //此时使用的是TEST_F宏
{
	string s = string("GET /a/b?name=value&ccc=ddd HTTP/1.1\r\n")
		+string("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n")
		+string("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n")
		+string("Accept-Encoding: gzip\r\n")
		+string("Accept-Language: zh-cn,zh;q=0.5\r\n")
		+string("Connection: close\r\n")
		+string("Host: www.qq.com\r\n")
		+string("Q-GUID: 08f0373a192a45778cc8567d1c641475\r\n")
		+string("Q-UA: SQB12_GA/120450&SMTT_3/020100&SYM3&201514&E71&V2\r\n")
		+string("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

//	s += string("a", 1024);

	TC_HttpRequest req;
	req.decode(s);
	int64_t t = TC_Common::now2us();

	int count = 100000;
	int i = 0;
	while(++i<count) {
		string s;
		s = req.encode();
	}

	ASSERT_TRUE(req.decode(s));
	ASSERT_TRUE(req.getRequestUrl() == "/a/b");
	ASSERT_TRUE(req.getURL().getDomain() == "www.qq.com");

	cout << "testEncodeString::cost: " << TC_Common::now2us() - t << "us, " << 1.*(TC_Common::now2us() - t)/count << "us" << endl;
}

TEST_F(UtilHttpTest, testEncodeVector)   //此时使用的是TEST_F宏
{
	string s = string("GET /a/b?name=value&ccc=ddd HTTP/1.1\r\n")
		+string("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n")
		+string("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n")
		+string("Accept-Encoding: gzip\r\n")
		+string("Accept-Language: zh-cn,zh;q=0.5\r\n")
		+string("Connection: close\r\n")
		+string("Host: www.qq.com\r\n")
		+string("Q-GUID: 08f0373a192a45778cc8567d1c641475\r\n")
		+string("Q-UA: SQB12_GA/120450&SMTT_3/020100&SYM3&201514&E71&V2\r\n")
		+string("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	s += string("a", 1024);

	TC_HttpRequest req;
	req.decode(s);
	int64_t t = TC_Common::now2us();

	int count = 100000;
	int i = 0;

	while(++i<count) {
		vector<char> buff;

		req.encode(buff);
	}

	cout << "testEncodeVector::cost: " << TC_Common::now2us() - t << "us, " << 1.*(TC_Common::now2us() - t)/count << "us" << endl;
}

TEST_F(UtilHttpTest, testEncodeBuffString)   //此时使用的是TEST_F宏
{
	string s = string("GET /a/b?name=value&ccc=ddd HTTP/1.1\\r\n")
		+string("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n")
		+string("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n")
		+string("Accept-Encoding: gzip\r\n")
		+string("Accept-Language: zh-cn,zh;q=0.5\r\n")
		+string("Connection: close\r\n")
		+string("Host: www.qq.com\r\n")
		+string("Q-GUID: 08f0373a192a45778cc8567d1c641475\r\n")
		+string("Q-UA: SQB12_GA/120450&SMTT_3/020100&SYM3&201514&E71&V2\r\n")
		+string("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	int64_t t = TC_Common::now2us();

	TC_HttpRequest req;
	req.decode(s);

	TC_NetWorkBuffer buff(NULL);

	int count = 100000;
	int i = 0;
	while(++i<count) {
		req.encode(buff);
	}

	cout << "testEncodeBuffString::cost: " << TC_Common::now2us() - t << "us, " << 1.*(TC_Common::now2us() - t)/count << "us" << endl;
}

TEST_F(UtilHttpTest, testDecodeString)   //此时使用的是TEST_F宏
{
	string s = string("GET /a/b?name=value&ccc=ddd HTTP/1.1\r\n")
		+string("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n")
		+string("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n")
		+string("Accept-Encoding: gzip\r\n")
		+string("Accept-Language: zh-cn,zh;q=0.5\r\n")
		+string("Connection: close\r\n")
		+string("Host: www.qq.com\r\n")
		+string("Q-GUID: 08f0373a192a45778cc8567d1c641475\r\n")
		+string("Q-UA: SQB12_GA/120450&SMTT_3/020100&SYM3&201514&E71&V2\r\n")
		+string("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	int64_t t = TC_Common::now2us();

	int count = 100000;
	int i = 0;
	while(++i<count) {
		TC_HttpRequest req;
		req.decode(s);
	}

	cout << "testDecodeString::cost: " << TC_Common::now2us() - t << "us, " << 1.*(TC_Common::now2us() - t)/count << "us" << endl;
}

TEST_F(UtilHttpTest, testDecodeBuffString)   //此时使用的是TEST_F宏
{
	string s = string("HTTP/1.1 200 OK\r\n")
		+string("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n")
		+string("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n")
		+string("Accept-Encoding: gzip\r\n")
		+string("Accept-Language: zh-cn,zh;q=0.5\r\n")
		+string("Connection: close\r\n")
		+string("Host: www.qq.com\r\n")
		+string("Q-GUID: 08f0373a192a45778cc8567d1c641475\r\n")
		+string("Q-UA: SQB12_GA/120450&SMTT_3/020100&SYM3&201514&E71&V2\r\n")
		+string("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	int count = 100000;
	int i = 0;

	vector<TC_NetWorkBuffer> vbuff;
	while(i<count) {
		TC_NetWorkBuffer buff(NULL);

		buff.addBuffer(s);

		vbuff.push_back(buff);

		++i;
	}

	int64_t t = TC_Common::now2us();
	i = 0;
	while(i<count) {
		TC_HttpResponse req;

		ASSERT_FALSE(req.incrementDecode(vbuff[i]));

		++i;
	}

	cout << "testDecodeBuffString::cost: " << TC_Common::now2us() - t << "us, " << 1.*(TC_Common::now2us() - t)/count << "us" << endl;
}

TEST_F(UtilHttpTest, testCheckRequestString)   //此时使用的是TEST_F宏
{
	string s = string("GET /a/b?name=value&ccc=ddd HTTP/1.1\r\n")
		+string("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n")
		+string("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n")
		+string("Accept-Encoding: gzip\r\n")
		+string("Accept-Language: zh-cn,zh;q=0.5\r\n")
		+string("Connection: close\r\n")
		+string("Host: www.qq.com\r\n")
		+string("Q-GUID: 08f0373a192a45778cc8567d1c641475\r\n")
		+string("Q-UA: SQB12_GA/120450&SMTT_3/020100&SYM3&201514&E71&V2\r\n")
		+string("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	int64_t t = TC_Common::now2us();

	TC_HttpRequest req;
	int count = 100000;
	int i = 0;
	while(++i<count) {
		ASSERT_TRUE(req.checkRequest(s.c_str(), s.size()));
	}

	ASSERT_TRUE(req.decode(s));
	ASSERT_TRUE(req.getRequestUrl() == "/a/b");
	cout << req.getURL().getDomain() << endl;
	ASSERT_TRUE(req.getURL().getDomain() == "www.qq.com");

	cout << "testCheckRequestString::cost: " << TC_Common::now2us() - t << "us, " << 1.*(TC_Common::now2us() - t)/count << "us" << endl;
}

TEST_F(UtilHttpTest, testCheckRequestBuff)   //此时使用的是TEST_F宏
{
	string s = string("GET /a/b?name=value&ccc=ddd HTTP/1.1\r\n")
		+string("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n")
		+string("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n")
		+string("Accept-Encoding: gzip\r\n")
		+string("Accept-Language: zh-cn,zh;q=0.5\r\n")
		+string("Connection: close\r\n")
		+string("Host: www.qq.com\r\n")
		+string("Q-GUID: 08f0373a192a45778cc8567d1c641475\r\n")
		+string("Q-UA: SQB12_GA/120450&SMTT_3/020100&SYM3&201514&E71&V2\r\n")
		+string("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	int64_t t = TC_Common::now2us();

	TC_NetWorkBuffer buff(NULL);
	buff.addBuffer(s.c_str(), s.size());

	TC_HttpRequest req;
	int count = 100000;
	int i = 0;
	while(++i<count) {
		ASSERT_TRUE(req.checkRequest(buff));
	}

	cout << "testCheckRequestBuff::cost: " << TC_Common::now2us() - t << "us, " << 1.*(TC_Common::now2us() - t)/count << "us" << endl;
}

TEST_F(UtilHttpTest, testHttpFinish)   //此时使用的是TEST_F宏
{
	string body = "abdefghigk";

	vector<string> sbuff;
	sbuff.push_back("GET /a/b?name=value&ccc=ddd HTTP/1.1\r\n");
	sbuff.push_back("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n");
	sbuff.push_back("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n");
	sbuff.push_back("Accept-Encoding: gzip\r\n");
	sbuff.push_back("Content-Length: " + TC_Common::tostr(body.size()) + "\r\n");
	sbuff.push_back("Connection: close\r\n");
	sbuff.push_back("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	string header;
	for(auto s : sbuff)
	{
		header += s;
	}

	string s = header + body;

	TC_HttpRequest request;
	ASSERT_TRUE(request.checkRequest(s.c_str(), s.size()));

	TC_NetWorkBuffer buff(NULL);
	buff.addBuffer(s.c_str(), s.size());

	ASSERT_TRUE(buff.checkHttp() == TC_NetWorkBuffer::PACKET_FULL);
}

TEST_F(UtilHttpTest, testHttpFinishNoLength)   //此时使用的是TEST_F宏
{
	vector<string> sbuff;
	sbuff.push_back("GET /a/b?name=value&ccc=ddd HTTP/1.1\r\n");
	sbuff.push_back("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n");
	sbuff.push_back("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n");
	sbuff.push_back("Accept-Encoding: gzip\r\n");
	sbuff.push_back("Connection: close\r\n");
	sbuff.push_back("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	string header;
	for(auto s : sbuff)
	{
		header += s;
	}

	string s = header;

	TC_HttpRequest request;
	ASSERT_TRUE(request.checkRequest(s.c_str(), s.size()));

	TC_NetWorkBuffer buff(NULL);
	buff.addBuffer(s.c_str(), s.size());

	ASSERT_TRUE(buff.checkHttp() == TC_NetWorkBuffer::PACKET_FULL);
}

TEST_F(UtilHttpTest, testHttpNoFinish)   //此时使用的是TEST_F宏
{
	string body = "abdefghigk";

	vector<string> sbuff;
	sbuff.push_back("GET /a/b?name=value&ccc=ddd HTTP/1.1\r\n");
	sbuff.push_back("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n");
	sbuff.push_back("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n");
	sbuff.push_back("Accept-Encoding: gzip\r\n");
	sbuff.push_back("Content-Length: " + TC_Common::tostr(body.size() + 1) + "\r\n");
	sbuff.push_back("Connection: close\r\n");
	sbuff.push_back("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	string header;
	for(auto s : sbuff)
	{
		header += s;
	}

	string s = header + body;

	TC_HttpRequest request;
	ASSERT_TRUE(!request.checkRequest(s.c_str(), s.size()));

	TC_NetWorkBuffer buff(NULL);
	buff.addBuffer(s.c_str(), s.size());

	ASSERT_TRUE(buff.checkHttp() == TC_NetWorkBuffer::PACKET_LESS);
}

TEST_F(UtilHttpTest, testHttpRequestChunked)   //此时使用的是TEST_F宏
{
	vector<string> body;
	body.push_back("abasdfadefghiadfagk1");
	body.push_back("abdasdfadfaefghigk2");
	body.push_back("abdsaefghigk3");
	body.push_back("abdeasdfafasfasfasfasdfasffghigk4");

	vector<string> sbuff;
	sbuff.push_back("GET /a/b?name=value&ccc=ddd HTTP/1.1\r\n");
	sbuff.push_back("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n");
	sbuff.push_back("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n");
	sbuff.push_back("Accept-Encoding: gzip\r\n");
	sbuff.push_back("Transfer-Encoding: chunked\r\n");
	sbuff.push_back("Connection: close\r\n");
	sbuff.push_back("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	stringstream data;
	for(auto s : sbuff)
	{
		data << s;
	}

	string sbody;
	for(auto s : body)
	{
		sbody += s;
		data << hex << s.size() << "\r\n" << s << "\r\n";
	}
	data << 0 << "\r\n\r\n";

	string s = data.str();

	TC_HttpRequest request;
	ASSERT_TRUE(request.checkRequest(s.c_str(), s.size()));
	ASSERT_TRUE(request.decode(s));

	ASSERT_TRUE(request.getContent() == sbody);

	TC_NetWorkBuffer buff(NULL);
	buff.addBuffer(s.c_str(), s.size());

	request.reset();
	ASSERT_TRUE(request.checkRequest(buff));

}

TEST_F(UtilHttpTest, testHttpRequestChunkedNoFinish)   //此时使用的是TEST_F宏
{
	vector<string> body;
	body.push_back("abasdfadefghiadfagk1");
	body.push_back("abdasdfadfaefghigk2");
	body.push_back("abdsaefghigk3");
	body.push_back("abdeasdfafasfasfasfasdfasffghigk4");

	vector<string> sbuff;
	sbuff.push_back("GET /a/b?name=value&ccc=ddd HTTP/1.1\r\n");
	sbuff.push_back("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n");
	sbuff.push_back("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n");
	sbuff.push_back("Accept-Encoding: gzip\r\n");
	sbuff.push_back("Transfer-Encoding: chunked\r\n");
	sbuff.push_back("Connection: close\r\n");
	sbuff.push_back("User-Agent: E71/SymbianOS/9.1 Series60/3.0\r\n\r\n");

	stringstream data;
	for(auto s : sbuff)
	{
		data << s;
	}

	data << hex << body[0].size() << "\r\n" << body[0] << "\r\n";
	data << hex << body[1].size() << "\r\n" << body[1] << "\r\n";
	data << hex << body[2].size() ;

	string s = data.str();

	TC_HttpRequest request;
	ASSERT_TRUE(!request.checkRequest(s.c_str(), s.size()));

	TC_NetWorkBuffer buff(NULL);
	buff.addBuffer(s.c_str(), s.size());

	ASSERT_TRUE(!request.checkRequest(buff));

}

TEST_F(UtilHttpTest, testHttpResponse)   //此时使用的是TEST_F宏
{
	string body = "abcdef";

	vector<string> sbuff;
	sbuff.push_back("HTTP/1.1 200 OK\r\n");
	sbuff.push_back("Content-Length: " + TC_Common::tostr(body.size()) + "\r\n");
	sbuff.push_back("\r\n");

	string header;
	for(auto s : sbuff)
	{
		header += s;
	}

	string s = header + body;

	{
		TC_HttpResponse response;
		ASSERT_TRUE(response.decode(s));
		ASSERT_TRUE(response.getContent() == body);

	}

	{
		TC_HttpResponse response;
		TC_NetWorkBuffer buff(NULL);
		buff.addBuffer(s.c_str(), s.size());

		ASSERT_TRUE(response.incrementDecode(buff));
		ASSERT_TRUE(response.getContent() == body);

	}
}

TEST_F(UtilHttpTest, testHttpResponseNoFinish)   //此时使用的是TEST_F宏
{
	string body = "abcdef";

	vector<string> sbuff;
	sbuff.push_back("HTTP/1.1 200 OK\r\n");
	sbuff.push_back("Content-Length: " + TC_Common::tostr(body.size() + 1) + "\r\n");
	sbuff.push_back("\r\n");

	string header;
	for(auto s : sbuff)
	{
		header += s;
	}

	string s = header + body;

	{
		TC_HttpResponse response;
		ASSERT_TRUE(!response.decode(s));
	}

	{
		TC_HttpResponse response;
		TC_NetWorkBuffer buff(NULL);
		buff.addBuffer(s.c_str(), s.size());

		ASSERT_TRUE(!response.incrementDecode(buff));
	}
}

TEST_F(UtilHttpTest, testHttpResponseNoLength)   //此时使用的是TEST_F宏
{
	vector<string> sbuff;
	sbuff.push_back("HTTP/1.1 200 OK\r\n");
	sbuff.push_back("Connection: close\r\n");
	sbuff.push_back("\r\n");

	string header;
	for(auto s : sbuff)
	{
		header += s;
	}

	string s = header;

	{
		TC_HttpResponse response;
		ASSERT_TRUE(response.decode(s));
	}

	{
		TC_HttpResponse response;
		TC_NetWorkBuffer buff(NULL);
		buff.addBuffer(s.c_str(), s.size());

		ASSERT_FALSE(response.incrementDecode(buff));
	}
}

TEST_F(UtilHttpTest, testHttpResponseIncrementFinish)   //此时使用的是TEST_F宏
{
	string body = "abcdeasdfadfsff";

	vector<string> sbuff;
	sbuff.push_back("HTTP/1.1 200 OK\r\n");
	sbuff.push_back("Content-Length: " + TC_Common::tostr(body.size()) + "\r\n");
	sbuff.push_back("\r\n");

	string header;
	for(auto s : sbuff)
	{
		header += s;
	}

	string s = header;

	{
		TC_HttpResponse response;
		ASSERT_TRUE(!response.decode(s));
	}

	{
		TC_HttpResponse response;
		TC_NetWorkBuffer buff(NULL);
		buff.addBuffer(s.c_str(), s.size());

		ASSERT_TRUE(!response.incrementDecode(buff));
	}

	s = header + body;
	{
		TC_HttpResponse response;
		ASSERT_TRUE(response.decode(s));
	}

	{
		TC_HttpResponse response;
		TC_NetWorkBuffer buff(NULL);
		buff.addBuffer(s.c_str(), s.size());

		ASSERT_TRUE(response.incrementDecode(buff));
	}

}

TEST_F(UtilHttpTest, testHttpResponseChunked)   //此时使用的是TEST_F宏
{
	vector<string> body;
	body.push_back("abdefghiasdfasdfsadfsadfsagk1");
	body.push_back("abdefghasdfaaigk2");
	body.push_back("abdefghigadsfadsfk3");
	body.push_back("abdefgsfagasasdfasfdfdfsdfsfsdfdsffsdfsdfhigk4");

	vector<string> sbuff;
	sbuff.push_back("HTTP/1.1 200 OK\r\n");
	sbuff.push_back("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n");
	sbuff.push_back("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n");
	sbuff.push_back("Transfer-Encoding: chunked\r\n");
	sbuff.push_back("Connection: close\r\n\r\n");

	stringstream data;
	for(auto s : sbuff)
	{
		data << s;
	}

	string sbody;
	for(auto s : body)
	{
		sbody += s;

		data << hex << s.size() << "\r\n" << s << "\r\n";
	}
	data << 0 << "\r\n\r\n";

	string s = data.str();

	{
		TC_HttpResponse response;
		ASSERT_TRUE(response.decode(s));

		ASSERT_TRUE(response.getContent() == sbody);
	}

	{
		TC_HttpResponse response;
		TC_NetWorkBuffer buff(NULL);
		buff.addBuffer(s.c_str(), s.size());

		ASSERT_TRUE(response.incrementDecode(buff));

		ASSERT_TRUE(response.getContent() == sbody);
	}
}

TEST_F(UtilHttpTest, testHttpResponseChunkedNoFinish)   //此时使用的是TEST_F宏
{
	vector<string> body;
	body.push_back("abdefasdfasfasghigk1");
	body.push_back("asdfaabdeafghigk2");
	body.push_back("abasdfasdfasdfasdfasdfasdfasfasdefghigk3");
	body.push_back("abdefgfasdfasdfasdfasdfadfigk4");

	vector<string> sbuff;
	sbuff.push_back("HTTP/1.1 200 OK\r\n");
	sbuff.push_back("Accept: application/xml,application/xhtml+xml,text/html;q=0.9,text/plain;q=0.8,image/png,*/*;q=0.5\r\n");
	sbuff.push_back("Accept-Charset: utf-8,gb2321;q=0.7,*;q=0.7\r\n");
	sbuff.push_back("Transfer-Encoding: chunked\r\n");
	sbuff.push_back("Connection: close\r\n\r\n");

	stringstream data;
	for(auto s : sbuff)
	{
		data << s;
	}

	data << hex << body[0].size() << "\r\n" << body[0] << "\r\n";
	data << hex << body[1].size() << "\r\n" << body[1] << "\r\n";
	data << hex << body[2].size() << "\r\n" << "abc";

	string s = data.str();

	{
		TC_HttpResponse response;
		ASSERT_TRUE(!response.decode(s));

	}

	{
		TC_HttpResponse response;

		TC_NetWorkBuffer buff(NULL);
		buff.addBuffer(s.c_str(), s.size());

		ASSERT_TRUE(!response.incrementDecode(buff));
	}
}

TEST_F(UtilHttpTest, responseLengthDoesNotReserveAdvertisedBody)
{
	const string header = "HTTP/1.1 200 OK\r\nContent-Length: 1048576\r\n\r\n";
	TC_NetWorkBuffer::Buffer buffer;
	buffer.addBuffer(header);
	const size_t receivedCapacity = buffer.capacity();

	TC_HttpResponse response;
	response.setRequestType(TC_HttpRequest::REQUEST_GET);
	EXPECT_FALSE(response.incrementDecode(buffer));
	EXPECT_EQ(receivedCapacity, buffer.capacity());
	EXPECT_TRUE(response.getContent().empty());

	TC_NetWorkBuffer::Buffer ordinaryBuffer;
	ordinaryBuffer.addBuffer("HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\nabc");
	TC_HttpResponse ordinaryResponse;
	ordinaryResponse.setRequestType(TC_HttpRequest::REQUEST_GET);
	EXPECT_FALSE(ordinaryResponse.incrementDecode(ordinaryBuffer));
	ordinaryBuffer.addBuffer("def");
	EXPECT_TRUE(ordinaryResponse.incrementDecode(ordinaryBuffer));
	EXPECT_EQ("abcdef", ordinaryResponse.getContent());
}

TEST_F(UtilHttpTest, responseRejectsAmbiguousFraming)
{
	for (const string &length : {"Content-Length: 1048576\r\n", "Content-Length : 1048576\r\n"})
	{
		const string wire = "HTTP/1.1 200 OK\r\n" + length
		                  + "Transfer-Encoding: chunked\r\n\r\n0\r\n\r\n";
		TC_NetWorkBuffer::Buffer buffer;
		buffer.addBuffer(wire);
		const size_t receivedCapacity = buffer.capacity();

		TC_HttpResponse incremental;
		EXPECT_THROW(incremental.incrementDecode(buffer), TC_HttpResponse_Exception);
		EXPECT_EQ(receivedCapacity, buffer.capacity());

		TC_HttpResponse contiguous;
		EXPECT_THROW(contiguous.decode(wire), TC_HttpResponse_Exception);
	}
}

void testCookie(const string &sRspURL, const string &sReqURL, const vector<string> &vsCookie)
{
//	cout << sRspURL << "=>" << sReqURL << "-----------------------------------" << endl;

	TC_HttpCookie cookie;

	cookie.addCookie(sRspURL, vsCookie);

	// list<TC_HttpCookie::Cookie> vCookie = cookie.getAllCookie();

	// list<TC_HttpCookie::Cookie>::iterator it = vCookie.begin();

	// while(it != vCookie.end())
	// {
	// 	cout << TC_Common::tostr(it->_data.begin(), it->_data.end(), "; ") << ", " << it->_expires << ", " << it->_path << endl;

	// 	++it;
	// }

//	cout << "-----------------------------------" << endl << endl;

	string sCookie;

	cookie.getCookieForURL(sReqURL, sCookie);

//	cout << TC_Common::tostr(sCookie) << endl;

//	cout << "-----------------------------------" << endl << endl;
}

TEST_F(UtilHttpTest, testCookie)   //此时使用的是TEST_F宏
{
	ASSERT_TRUE(TC_HttpCookie::matchDomain("qq.com", "www.qq.com") == true);
	ASSERT_TRUE(TC_HttpCookie::matchDomain(".qq.com", "www.qq.com") == true);
	ASSERT_TRUE(TC_HttpCookie::matchDomain(".qq.com", "qq.com") == true);
	ASSERT_TRUE(TC_HttpCookie::matchDomain("t.qq.com", "www.qq.com") == false);
	ASSERT_TRUE(TC_HttpCookie::matchDomain(".t.qq.com", "www.qq.com") == false);
	ASSERT_TRUE(TC_HttpCookie::matchDomain(".t.qq.com", "t.qq.com") == true);
	ASSERT_TRUE(TC_HttpCookie::matchDomain(".com", "www.qq.com") == false);
	ASSERT_TRUE(TC_HttpCookie::matchDomain(".com", "qq.com") == false);
	ASSERT_TRUE(TC_HttpCookie::matchDomain(".y.qq.com", "x.y.qq.com") == true);
	ASSERT_TRUE(TC_HttpCookie::matchDomain(".x.y.qq.com", "x.y.qq.com") == true);
	ASSERT_TRUE(TC_HttpCookie::matchDomain(".qq.com", "x.y.qq.com") == true);
	ASSERT_TRUE(TC_HttpCookie::matchDomain(".qq.com", "y.qq.com") == true);
	ASSERT_TRUE(TC_HttpCookie::matchDomain("qq.com", "y.qq.com") == true);

//	cout << TC_Common::now2GMTstr() << endl;

	string gmt = TC_Common::tm2GMTstr(time(NULL) + 10);

	string s = "HTTP/1.1  200  OK\r\n";//  200  Aouut Error\r\n";
	s += "Set-Cookie: n1=1; a=1; c=d; Path=/; Domain=qq.com; Expires=" + gmt + "\r\n";
	s += "Set-Cookie: n2=2; a=0; c=d; Path=/abc/def; Domain=.qq.com; Expires=" + gmt + "\r\n";
	s += "Set-Cookie: n3=3; a=5; c=d; Path=/abc/def/aaa; Domain=.qq.com; Expires=" + gmt + "\r\n";
	s += "Set-Cookie: n4=4; a=6; c=d; Path=/abc; Domain=.qq.com; Expires=" + gmt + "\r\n";
	s += "Set-Cookie: n5=5; a=2; c=d; Path=/; Domain=.qq.com; Expires=" + gmt + "\r\n";
	s += "Set-Cookie: n6=6; c=3; Path=/; Domain=y.qq.com; Expires=" + gmt + "\r\n";
	s += "Set-Cookie: n7=7; c=3; Path=/abc; Domain=.y.qq.com; Expires=" + gmt + "\r\n";
	s += "Set-Cookie: n8=6; c=3; Path=/; Domain=x.y.qq.com; Expires=" + gmt + "\r\n";
	s += "Set-Cookie: n9=7; c=4; Path=/; Domain=.x.y.qq.com; Expires=" + gmt + "\r\n";
	s += "Set-Cookie: n10=7; c=4; Path=/; Domain=qqq.com; Expires=" + gmt + "\r\n";
	s += "Set-Cookie: n11=7; c=4; Path=/; Domain=.qqq.com; Expires=" + gmt + "\r\n";
	s += "Set-Cookie: n12=8; c=4; Expires=" + gmt + "\r\n";
	s += "Accept-Ranges: bytes\r\n\r\n";

	TC_HttpResponse rsp;
	rsp.decode(s);

//	cout << "-----------------------------------" << endl;

	vector<string> vsCookie = rsp.getSetCookie();

//	cout << TC_Common::tostr(vsCookie.begin(), vsCookie.end(), "\r\n") << endl << endl;

	testCookie("http://www.qq.com", "http://www.qq.com", vsCookie);
	testCookie("http://www.qq.com/abc/def", "http://www.qq.com", vsCookie);
	testCookie("http://www.qq.com/abc/def", "http://www.qq.com/abc", vsCookie);

//	cout << endl;
	testCookie("http://www.qq.com", "http://qq.com", vsCookie);
	testCookie("http://www.qq.com/abc/def/aaa", "http://www.qq.com/abc/def/aaa", vsCookie);
	testCookie("http://www.qq.com/abc/def/aaa", "http://www.qq.com", vsCookie);
	testCookie("http://www.qq.com", "http://www.qq.com/abc/def", vsCookie);
	testCookie("http://qq.com", "http://qq.com/abc/def", vsCookie);
	testCookie("http://qq.com", "http://t.qq.com/abc/def", vsCookie);
	testCookie("http://qq.com", "http://y.qq.com/", vsCookie);
	testCookie("http://qq.com", "http://y.qq.com/abc", vsCookie);
	testCookie("http://x.y.qq.com", "http://x.y.qq.com", vsCookie);
}

TEST_F(UtilHttpTest, testQQ)   //此时使用的是TEST_F宏
{
	string url = "www.qq.com";
	TC_HttpRequest stHttpReq;
//	stHttpReq.setCacheControl("no-cache");
//	stHttpReq.setUserAgent("Mozilla/5.0 (Macintosh; Intel Mac OS X 10_14_0) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/80.0.3987.122 Safari/537.36");
	stHttpReq.setUserAgent("E71/SymbianOS/9.1 Series60/3.0");
	stHttpReq.setHeader("Connection", "Close");
	stHttpReq.setAcceptEncoding("gzip, deflate, br");
	stHttpReq.setGetRequest(url);

	string sSendBuffer = stHttpReq.encode();

	TC_HttpResponse stHttpRsp;
	int iRet = stHttpReq.doRequest(stHttpRsp, 5000);

	ASSERT_TRUE(iRet == 0);

	ASSERT_TRUE(stHttpRsp.hasHeader("Location"));
}

TEST_F(UtilHttpTest, testBaidu)   //此时使用的是TEST_F宏
{
	string url = "www.baidu.com";
	TC_HttpRequest stHttpReq;
	stHttpReq.setUserAgent("E71/SymbianOS/9.1 Series60/3.0");
	stHttpReq.setHeader("Connection", "Close");
	stHttpReq.setAcceptEncoding("gzip, deflate, br");
	stHttpReq.setGetRequest(url);

	string sSendBuffer = stHttpReq.encode();

	TC_HttpResponse stHttpRsp;
	int iRet = stHttpReq.doRequest(stHttpRsp, 5000);

	ASSERT_TRUE(iRet == 0);
//
//	string file = stHttpReq.getURL().getDomain() + ".html";
//
//	auto headers = stHttpRsp.getHeaders();
//
//	cout << "request:" << url << endl;
//	cout << TC_Common::tostr(headers.begin(), headers.end(), "\r\n") << endl;
//	TC_File::save2file(file, stHttpRsp.getContent());

	ASSERT_TRUE(stHttpRsp.getContentLength() == stHttpRsp.getContent().length());
}

TEST_F(UtilHttpTest, testIncrementDecode1)
{
	TC_HttpResponse rsp;

	string data = "ddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd-0-139896025024448";
	string s = "HTTP/1.1 200 OK\r\n";
	s += "Content-Length : 115\r\n\r\n";
	s += data;

	TC_NetWorkBuffer::Buffer buff;
	buff.addBuffer(s);

	bool flag = rsp.incrementDecode(buff);

//	LOG_CONSOLE_DEBUG << rsp.getContent() << endl;

	ASSERT_TRUE(flag);
	ASSERT_TRUE(rsp.getContent() == data);
}

TEST_F(UtilHttpTest, testIncrementDecode2)
{
	TC_HttpResponse rsp;

	string data = "ddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd-0-139896025024448";
	string s = "HTTP/1.1 200 OK\r\n";
	s += "Content-Length : 115\r\n\r\n";
	s += data;

	TC_NetWorkBuffer buff(NULL);
	buff.addBuffer(s);

	bool flag = rsp.incrementDecode(buff);

//	LOG_CONSOLE_DEBUG << rsp.getContent() << endl;

	ASSERT_TRUE(flag);
	ASSERT_TRUE(rsp.getContent() == data);
}


TEST_F(UtilHttpTest, testIncrementDecode3)
{
	TC_HttpResponse rsp;

	string data = "400 Bad Request: malformed Host header";
	string s = "HTTP/1.1 400 Bad Request: malformed Host header\r\n";
	s += "Content-Type: text/plain; charset=utf-8\r\n";
	s += "Connection: close\r\n\r\n";
	s += data;

	TC_NetWorkBuffer buff(NULL);
	buff.addBuffer(s);

	rsp.incrementDecode(buff);

	LOG_CONSOLE_DEBUG << rsp.getContent() << endl;

//	ASSERT_TRUE(flag);
	ASSERT_TRUE(rsp.getContent() == data);
}


#if TARS_HTTPS
TEST_F(UtilHttpTest, testBaidus)   //此时使用的是TEST_F宏
{
	string url = "https://www.baidu.com";
	TC_HttpRequest stHttpReq;
	stHttpReq.setUserAgent("E71/SymbianOS/9.1 Series60/3.0");
	stHttpReq.setHeader("Connection", "Close");
	stHttpReq.setAcceptEncoding("gzip, deflate, br");
	stHttpReq.setGetRequest(url);

	string sSendBuffer = stHttpReq.encode();

	TC_HttpResponse stHttpRsp;
	int iRet = stHttpReq.doRequest(stHttpRsp, 5000);

	LOG_CONSOLE_DEBUG << TC_Common::tostr(stHttpRsp.getHeaders().begin(), stHttpRsp.getHeaders().end(), " ") << endl;
	ASSERT_TRUE(iRet == 0);
	ASSERT_TRUE(stHttpRsp.getHeaders().size() > 5);

	ASSERT_TRUE(stHttpRsp.getContentLength() == stHttpRsp.getContent().length());
}
#endif
TEST_F(UtilHttpTest, fragmentedContentLength)
{
    const string wire = "POST / HTTP/1.1\r\nHost: localhost\r\ncontent-length: 5\r\n\r\n" + string("a\0bcd", 5);
    for (size_t split = 1; split < wire.size(); ++split)
    {
        TC_NetWorkBuffer buf(nullptr);
        buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(wire.data(), split));
        ASSERT_FALSE(TC_HttpRequest::checkRequest(buf)) << split;
        buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(wire.data()+split, wire.size()-split-1));
        ASSERT_FALSE(TC_HttpRequest::checkRequest(buf)) << split;
        buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>("d", 1));
        ASSERT_TRUE(TC_HttpRequest::checkRequest(buf)) << split;
        EXPECT_EQ(split, buf.getBufferPointer().second);
        EXPECT_EQ(wire, buf.getBuffersString());
    }
}

TEST_F(UtilHttpTest, fragmentedChunked)
{
    TC_NetWorkBuffer buf(nullptr);
    buf.addBuffer("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r");
    buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>("\n3\r\nabc\r\n", 9));
    EXPECT_FALSE(TC_HttpRequest::checkRequest(buf));
    buf.addBuffer("0\r\n\r\n");
    EXPECT_TRUE(TC_HttpRequest::checkRequest(buf));
}

TEST_F(UtilHttpTest, reuseVectorWithBinaryBody)
{
    const string body("x\0y", 3);
    vector<char> out(1024, 'z');
    TC_HttpRequest req;
    req.setPostRequest("http://localhost/upload", body);
    req.encode(out);
    EXPECT_EQ(req.encode(), string(out.begin(), out.end()));
    req.setGetRequest("http://localhost/");
    req.encode(out);
    EXPECT_EQ(req.encode(), string(out.begin(), out.end()));
    TC_HttpResponse rsp;
    rsp.setResponse(200, "OK", body);
    rsp.encode(out);
    EXPECT_EQ(rsp.encode(), string(out.begin(), out.end()));
}

TEST_F(UtilHttpTest, oneByteBlocksAndRepeatedChecks)
{
    const string wire = "POST / HTTP/1.1\r\nContent-Length: 003  \r\n\r\nabc";
    TC_NetWorkBuffer buf(nullptr);
    EXPECT_FALSE(TC_HttpRequest::checkRequest(buf));
    for (size_t i = 0; i < wire.size(); ++i)
    {
        buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(&wire[i], 1));
        EXPECT_EQ(i + 1 == wire.size(), TC_HttpRequest::checkRequest(buf)) << i;
    }
    EXPECT_TRUE(TC_HttpRequest::checkRequest(buf));
    EXPECT_EQ(wire, buf.getBuffersString());
    buf.clearBuffers();
    buf.addBuffer("GET / HTTP/1.1\r\n\r\n");
    EXPECT_TRUE(TC_HttpRequest::checkRequest(buf));
}

TEST_F(UtilHttpTest, chunkedAcrossEveryBoundary)
{
    const string header = "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n";
    const string wire = header + "A;key=value\r\n" + string("ab\0cd\r\nef!", 10)
                      + "\r\n1\r\nx\r\n0\r\n\r\n";
    TC_NetWorkBuffer bytes(nullptr);
    for (size_t n = 1; n <= wire.size(); ++n)
    {
        bytes.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(&wire[n-1], 1));
        const bool complete = n >= wire.size() - 2;
        ASSERT_EQ(complete, TC_HttpRequest::checkRequest(wire.data(), n)) << n;
        ASSERT_EQ(complete, TC_HttpRequest::checkRequest(bytes)) << n;
        ASSERT_EQ(1u, bytes.getBufferPointer().second);
    }
    EXPECT_EQ(wire, bytes.getBuffersString());
    for (size_t split = 1; split < wire.size(); ++split)
    {
        TC_NetWorkBuffer buf(nullptr);
        buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(wire.data(), split));
        buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(wire.data()+split, wire.size()-split));
        ASSERT_TRUE(TC_HttpRequest::checkRequest(buf)) << split;
        ASSERT_EQ(split, buf.getBufferPointer().second);
    }
    for (const char *bad : {"ffffffffffffffffffffffff\r\n", "xyz\r\n", "80000000\r\nx"})
    {
        const string incomplete = header + bad;
        EXPECT_FALSE(TC_HttpRequest::checkRequest(incomplete.data(), incomplete.size()));
    }
}

TEST_F(UtilHttpTest, incrementalHeaderAndChunkResume)
{
    const string head = "POST / HTTP/1.1\r\nX-Test: " + string(512, 'x') +
                        "\r\nTransfer-Encoding: chunked\r\n\r\n";
    const string wire = head + "10;ext=1\r\n0123456789abcdef\r\n2\r\nxy\r\n0\r\n\r\n";
    for (size_t stride : {1u, 3u, 17u, 127u})
    {
        TC_NetWorkBuffer buf(nullptr);
        int context = 42;
        buf.setContextData(&context);
        for (size_t pos = 0; pos < wire.size();)
        {
            const size_t n = min(stride, wire.size() - pos);
            buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(wire.data()+pos, n));
            pos += n;
            const bool expected = pos >= wire.size()-2;
            ASSERT_EQ(expected, TC_HttpRequest::checkRequest(buf)) << pos;
            ASSERT_EQ(expected, TC_HttpRequest::checkRequest(buf));
            if (pos % 7 == 0) buf.mergeBuffers();
            EXPECT_EQ(&context, buf.getContextData());
        }
        EXPECT_EQ(wire, buf.getBuffersString());
    }
}

TEST_F(UtilHttpTest, incrementalResetAfterConsumeAndClear)
{
    const string first = "POST / HTTP/1.1\r\nContent-Length: 3\r\n\r\nabc";
    const string next = "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n";
    TC_NetWorkBuffer buf(nullptr);
    buf.addBuffer(first + next);
    ASSERT_TRUE(TC_HttpRequest::checkRequest(buf));
    ASSERT_TRUE(buf.moveHeader(first.size()));
    ASSERT_FALSE(TC_HttpRequest::checkRequest(buf));
    buf.addBuffer("3\r\nab");
    ASSERT_FALSE(TC_HttpRequest::checkRequest(buf));
    buf.addBuffer("c\r\n0\r\n\r\n");
    ASSERT_TRUE(TC_HttpRequest::checkRequest(buf));
    buf.clearBuffers();
    buf.addBuffer(next + "bad-size\r\n");
    EXPECT_FALSE(TC_HttpRequest::checkRequest(buf));
    buf.clearBuffers();
    buf.addBuffer(first);
    EXPECT_TRUE(TC_HttpRequest::checkRequest(buf));
}

TEST_F(UtilHttpTest, incrementalDirectWriteAndRecompute)
{
    TC_NetWorkBuffer buf(nullptr);
    buf.addBuffer("POST / HTTP/1.1\r\nContent-Length: 4\r\n\r\na");
    ASSERT_FALSE(TC_HttpRequest::checkRequest(buf));
    auto block = buf.getOrCreateBuffer(3, 32);
    memcpy(block->free(), "bcd", 3);
    block->addWriteIdx(3);
    buf.addLength(3);
    EXPECT_TRUE(TC_HttpRequest::checkRequest(buf));

    buf.getBuffer()->setBuffer("POST / HTTP/1.1\r\nContent-Length: 9\r\n\r\nx");
    buf.compute();
    EXPECT_FALSE(TC_HttpRequest::checkRequest(buf));
    buf.addBuffer("12345678");
    EXPECT_TRUE(TC_HttpRequest::checkRequest(buf));
}

TEST_F(UtilHttpTest, incrementalIndependentBuffers)
{
    TC_NetWorkBuffer a(nullptr), b(nullptr);
    const string head = "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n";
    a.addBuffer(head + "1");
    b.addBuffer(head + "1\r\na\r\n");
    EXPECT_FALSE(TC_HttpRequest::checkRequest(a));
    EXPECT_FALSE(TC_HttpRequest::checkRequest(b));
    a.addBuffer("0\r\n12345678");
    b.addBuffer("0\r\n");
    EXPECT_TRUE(TC_HttpRequest::checkRequest(b));
    EXPECT_FALSE(TC_HttpRequest::checkRequest(a));
    a.addBuffer("abcdefgh\r\n0\r\n");
    EXPECT_TRUE(TC_HttpRequest::checkRequest(a));
}

TEST_F(UtilHttpTest, incrementalResetAfterDirectConsumption)
{
    const string first = "GET / HTTP/1.1\r\n\r\n";
    TC_NetWorkBuffer buf(nullptr);
    buf.addBuffer(first + "POST / HTTP/1.1\r\nContent-Length: 2\r\n\r\nx");
    ASSERT_TRUE(TC_HttpRequest::checkRequest(buf));
    buf.getBuffer()->addReadIdx(first.size());
    buf.subLength(first.size());
    EXPECT_FALSE(TC_HttpRequest::checkRequest(buf));
    buf.addBuffer("y");
    EXPECT_TRUE(TC_HttpRequest::checkRequest(buf));
}

TEST_F(UtilHttpTest, incrementalMatchesContiguousAcrossManyChunks)
{
    string wire = "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n";
    for (int i = 0; i < 64; ++i)
        wire += "10;name=value\r\n" + string(16, static_cast<char>(i)) + "\r\n";
    wire += "0\r\n\r\n";
    TC_NetWorkBuffer buf(nullptr);
    for (size_t pos = 0; pos < wire.size();)
    {
        const size_t n = min(1 + pos % 43, wire.size()-pos);
        if (pos % 2)
            buf.addBuffer(wire.data()+pos, n);
        else
            buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(wire.data()+pos, n));
        pos += n;
        EXPECT_EQ(TC_HttpRequest::checkRequest(wire.data(), pos),
                  TC_HttpRequest::checkRequest(buf)) << pos;
    }
    EXPECT_TRUE(TC_HttpRequest::checkRequest(buf));
}

TEST_F(UtilHttpTest, decodeNetworkBufferAtEverySplit)
{
    const string body("a\0b\r\nc", 6);
    const string head = "POST /upload?q=1 HTTP/1.1\r\nHost: localhost\r\nCookie: a=1\r\nCookie: b=2\r\n";
    for (const string &wire : {
        head + "Content-Length: 6\r\n\r\n" + body,
        head + "Transfer-Encoding: Chunked\r\n\r\n2;ext=yes\r\n" + body.substr(0,2) +
            "\r\n4\r\n" + body.substr(2) + "\r\n0\r\n\r\n"})
    {
        TC_HttpRequest reference;
        ASSERT_TRUE(reference.decode(wire));
        ASSERT_EQ(body, reference.getContent());
        for (size_t split = 1; split < wire.size(); ++split)
        {
            TC_NetWorkBuffer buf(nullptr);
            TC_HttpRequest request;
            buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(wire.data(), split));
            EXPECT_FALSE(request.decode(buf)) << split;
            buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(wire.data()+split, wire.size()-split));
            ASSERT_TRUE(TC_HttpRequest::checkRequest(buf));
            ASSERT_TRUE(request.decode(buf)) << split;
            EXPECT_EQ(2u, buf.listSize());
            EXPECT_EQ(wire, buf.getBuffersString());
            EXPECT_EQ(reference.getHeaders(), request.getHeaders());
            EXPECT_EQ(reference.getHeadLength(), request.getHeadLength());
            EXPECT_EQ(reference.getRequestUrl(), request.getRequestUrl());
            EXPECT_EQ(reference.getRequestParam(), request.getRequestParam());
            EXPECT_EQ(reference.requestType(), request.requestType());
            buf.mergeBuffers();
            ASSERT_TRUE(request.decode(buf));
            buf.clearBuffers();
            EXPECT_EQ(body, request.getContent());
        }
    }
}

TEST_F(UtilHttpTest, decodeBoundedChunkIndexAndReuse)
{
    const string head = "POST / HTTP/1.1\r\nHost: localhost\r\nTransfer-Encoding: chunked\r\n\r\n";
    TC_NetWorkBuffer buf(nullptr);
    TC_HttpRequest request;
    for (size_t count : {0u, 1u, 1024u, 1025u})
    {
        buf.addBuffer(head);
        for (size_t i = 0; i < count; ++i)
        {
            buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>("1\r\nx\r\n", 6));
            ASSERT_FALSE(TC_HttpRequest::checkRequest(buf));
        }
        buf.addBuffer("0\r\n");
        ASSERT_TRUE(TC_HttpRequest::checkRequest(buf));
        EXPECT_FALSE(request.decode(buf));
        buf.addBuffer("\r\n");
        ASSERT_TRUE(request.decode(buf));
        EXPECT_EQ(string(count, 'x'), request.getContent());
        EXPECT_EQ(count, request.getContentLength());
        buf.addBuffer("GET / HTTP/1.1\r\n\r\n");
        EXPECT_FALSE(request.decode(buf));
        buf.clearBuffers();
    }
}

TEST_F(UtilHttpTest, legacyHttpPacketAndDirectDecodeReuse)
{
    TC_NetWorkBuffer buf(nullptr);
    vector<char> packet(4096, 'x');
    TC_HttpRequest request;
    for (const string wire : {"GET /first HTTP/1.1\r\nHost: localhost\r\n\r\n",
                              "POST /second HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3\r\n\r\nabc"})
    {
        buf.addBuffer(wire.substr(0, 12));
        const auto old = packet;
        EXPECT_EQ(TC_NetWorkBuffer::PACKET_LESS, TC_NetWorkBuffer::parseHttp(buf, packet));
        EXPECT_EQ(old, packet);
        buf.addBuffer(make_shared<TC_NetWorkBuffer::Buffer>(wire.data()+12, wire.size()-12));
        ASSERT_TRUE(request.decode(buf));
        EXPECT_EQ(TC_NetWorkBuffer::PACKET_FULL, TC_NetWorkBuffer::parseHttp(buf, packet));
        EXPECT_TRUE(buf.empty());
        EXPECT_EQ(wire, string(packet.begin(), packet.end()));
        TC_HttpRequest other;
        ASSERT_TRUE(other.decode(packet));
        EXPECT_EQ(other.getContent(), request.getContent());
        EXPECT_EQ(other.getHeaders(), request.getHeaders());
    }
}

TEST_F(UtilHttpTest, directDecodeAfterConsumeAndIncompleteTerminator)
{
    const string head = "POST / HTTP/1.1\r\nHost: localhost\r\nTransfer-Encoding:\tChUnKeD  \r\n\r\n";
    const string first = head + "1\r\nx\r\n0\r\n\r\n";
    const string next = "GET /next HTTP/1.1\r\nHost: localhost\r\n\r\n";
    TC_NetWorkBuffer buf(nullptr);
    TC_HttpRequest request;
    buf.addBuffer(first.substr(0, first.size()-1));
    EXPECT_FALSE(request.decode(buf));
    buf.addBuffer("\n");
    ASSERT_TRUE(request.decode(buf));
    EXPECT_EQ("x", request.getContent());
    ASSERT_TRUE(request.decode(first));
    EXPECT_EQ("x", request.getContent());
    buf.addBuffer(next);
    EXPECT_FALSE(request.decode(buf));
    ASSERT_TRUE(buf.moveHeader(first.size()));
    ASSERT_TRUE(request.decode(buf));
    EXPECT_TRUE(request.isGET());
    EXPECT_EQ("/next", request.getRequestUrl());
    EXPECT_TRUE(request.getContent().empty());
}

TEST_F(UtilHttpTest, directDecodeRejectsTruncatedAndOversizedChunks)
{
    const string head = "POST / HTTP/1.1\r\nHost: localhost\r\nTransfer-Encoding: chunked\r\n\r\n";
    TC_HttpRequest request;
    for (const string suffix : {"ffffffffffffffffffff\r\n", "80000000\r\nx", "3\r\nxy", "0\r\n"})
    {
        const string wire = head + suffix;
        TC_NetWorkBuffer buf(nullptr);
        buf.addBuffer(wire);
        EXPECT_FALSE(request.decode(buf));
        EXPECT_FALSE(request.decode(wire));
        EXPECT_EQ(wire, buf.getBuffersString());
    }
}

TEST_F(UtilHttpTest, directDecodePreservesHeadersAndOwnedBody)
{
    TC_NetWorkBuffer buf(nullptr);
    TC_HttpRequest request;
    const string head = "POST /upload?a=1 HTTP/1.1\r\nHost: example.org\r\n"
                        "Cookie: first=1\r\nCookie: second=2\r\nContent-Length: 3\r\n\r\n";
    buf.addBuffer(head);
    ASSERT_FALSE(TC_HttpRequest::checkRequest(buf));
    buf.addBuffer("abc");
    ASSERT_TRUE(request.decode(buf));
    buf.clearBuffers();
    buf.addBuffer(string(head.size()+3, 'z'));
    EXPECT_EQ("abc", request.getContent());
    EXPECT_EQ("example.org", request.getHost());
    EXPECT_EQ("/upload", request.getRequestUrl());
    EXPECT_EQ("a=1", request.getRequestParam());
    EXPECT_EQ(head.size(), request.getHeadLength());
    EXPECT_EQ(2u, request.getHeaders().count("Cookie"));
}

TEST_F(UtilHttpTest, copiedBuffersResumeIndependently)
{
    using Queue = TC_NetWorkBuffer;
    const string prefix = "POST / HTTP/1.1\r\nHost: localhost\r\nTransfer-Encoding: chunked\r\n\r\n1\r\na\r\n";
    Queue original(nullptr);
    original.addBuffer(prefix);
    ASSERT_FALSE(TC_HttpRequest::checkRequest(original));
    Queue copy(original);
    Queue assigned(nullptr);
    assigned.addBuffer("GET /old HTTP/1.1\r\n\r\n");
    ASSERT_TRUE(TC_HttpRequest::checkRequest(assigned));
    assigned = original;

    // The queues share existing blocks. Append independent blocks to each.
    auto finish = [](Queue &queue, const string &suffix, const string &expected) {
        queue.addBuffer(make_shared<Queue::Buffer>(suffix.data(), suffix.size()));
        TC_HttpRequest request;
        ASSERT_TRUE(request.decode(queue));
        EXPECT_EQ(expected, request.getContent());
    };
    finish(copy, "1\r\nb\r\n0\r\n\r\n", "ab");
    EXPECT_FALSE(TC_HttpRequest::checkRequest(original));
    finish(assigned, "2\r\ncd\r\n0\r\n\r\n", "acd");
    finish(original, "0\r\n\r\n", "a");
    copy.clearBuffers();
    assigned = assigned;
    TC_HttpRequest request;
    ASSERT_TRUE(request.decode(assigned));
    EXPECT_EQ("acd", request.getContent());
}

TEST_F(UtilHttpTest, alternateBinaryAndHttpOnReusedQueue)
{
    TC_NetWorkBuffer buf(nullptr);
    int context = 7;
    buf.setContextData(&context);
    const string wire = "POST / HTTP/1.1\r\nHost: localhost\r\nContent-Length: 3\r\n\r\nabc";
    for (int i = 0; i < 32; ++i)
    {
        vector<char> binary;
        buf.addBuffer("\x04xyz", 4);
        ASSERT_EQ(TC_NetWorkBuffer::PACKET_FULL, buf.parseBufferOf1(binary, 1, 255));
        EXPECT_EQ("xyz", string(binary.begin(), binary.end()));
        buf.addBuffer(wire.substr(0, 9));
        EXPECT_FALSE(TC_HttpRequest::checkRequest(buf));
        buf.addBuffer(wire.substr(9));
        TC_HttpRequest request;
        ASSERT_TRUE(request.decode(buf));
        EXPECT_EQ("abc", request.getContent());
        if (i % 2) { ASSERT_TRUE(buf.moveHeader(wire.size())); }
        else buf.clearBuffers();
        EXPECT_EQ(&context, buf.getContextData());
    }
}

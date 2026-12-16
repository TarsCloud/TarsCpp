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

#include "hello_test.h"
#include "servant/AdminF.h"
//#include "server/FrameworkServer.h"
//#include "server/framework/DbHandle.h"
#include "mock/TarsMockUtil.h"
#include "mock/DbHandle.h"

#define DYEFILEPATH (string("tars_dyeing") + FILE_SEP)

//被动染色测试，对接口调用进行染色。被动染色分为两步：
//1.通过管理接口设置染色字段的key值
//2.通过key值调用接口

static int getFileLine(const char *fileName)
{
    ifstream infile(fileName);
    string line;
    int n = 0;
    while (getline(infile, line))
    {
        if (!TC_Common::trim(line).empty()) ++n;
    }
    return n;
}

//未打开染色开关的场景
TEST_F(HelloTest, DyeingNo)
{

	HelloServer server;
	startServer(server, (TC_EpollServer::SERVER_OPEN_COROUTINE) 0);

	HelloPrx prx = getObj<HelloPrx>(server.getApplicationCommunicator().get(), "HelloAdapter");

//	int64_t tBegin = TC_TimeProvider::getInstance()->getNowMs();

//	HelloPrx dyeingPrx= server.getApplicationCommunicator()->stringToProxy<HelloPrx>(DYEING_SERVANT_ENDPOINT);
	string strIn="123456";
	string strOut;
	int ret=prx->testDyeing(strIn,strOut);
	EXPECT_EQ(ret,0);

//	TLOGDEBUG("no dyeing request time cost: "<< " | " << TC_TimeProvider::getInstance()->getNowMs() - tBegin << "(ms)" << endl);

	stopServer(server);
}

//打开染色开关，但未使用染色key调用的场景
TEST_F(HelloTest, DyeingNoKey)
{
    TarsMockUtil tarsMockUtil;
    tarsMockUtil.startFramework();
//	FrameworkServer fs;
//	startServer(fs, FRAMEWORK_CONFIG());

//	CDbHandle::cleanEndPoint();
//	CDbHandle::addActiveEndPoint("tars.tarsmock.LogObj", "127.0.0.1", 11005, 1);

	HelloServer server;
	startServer(server, (TC_EpollServer::SERVER_OPEN_COROUTINE) 0);

//    int64_t tBegin = TC_TimeProvider::getInstance()->getNowMs();

	AdminFPrx adminFPrx = server.getApplicationCommunicator()->stringToProxy<AdminFPrx>("AdminObj@" + getLocalEndpoint(CONFIG()).toString());

//	AdminFPrx adminFPrx = server.getApplicationCommunicator()->stringToProxy<AdminFPrx>(UNIT_TEST_ADMIN_NAME_ENDPOINT);
	string setdyeing = adminFPrx->notify("tars.setdyeing 123456 TestApp.HelloServer.HelloObj testDyeing");
	EXPECT_TRUE(setdyeing.find("DyeingKey=123456") != string::npos);

	HelloPrx prx = getObj<HelloPrx>(server.getApplicationCommunicator().get(), "HelloAdapter");

//	DyeingTestPrx dyeingPrx= server.getApplicationCommunicator()->stringToProxy<DyeingTestPrx>(DYEING_SERVANT_ENDPOINT);
    string strIn="abc";
	string strOut;
	int ret=prx->testDyeing(strIn,strOut);
	TC_Common::sleep(1);
	EXPECT_EQ(ret,0);

//	TLOGDEBUG("dyeing without key request time cost: "<< " | " << TC_TimeProvider::getInstance()->getNowMs() - tBegin << "(ms)" << endl);

	stopServer(server);
    tarsMockUtil.stopFramework();
//	stopServer(fs);

}
//打开染色开关，使用染色key调用的场景
TEST_F(HelloTest, DyeingKey)
{
    TarsMockUtil tarsMockUtil;
//	FrameworkServer fs;
//	startServer(fs, FRAMEWORK_CONFIG());

//	CDbHandle::cleanEndPoint();
//	CDbHandle::addActiveEndPoint("tars.tarsmock.LogObj", "127.0.0.1", 11005, 1);

	HelloServer server;
	startServer(server, (TC_EpollServer::SERVER_OPEN_COROUTINE) 0);

	AdminFPrx adminFPrx = server.getApplicationCommunicator()->stringToProxy<AdminFPrx>("AdminObj@" + getLocalEndpoint(CONFIG()).toString());

	string setdyeing = adminFPrx->notify("tars.setdyeing 123456 TestApp.HelloServer.HelloObj testDyeing");
	EXPECT_TRUE(setdyeing.find("DyeingKey=123456") != string::npos);

    const string day = DYEFILEPATH + "dyeing_" + TC_Common::nowdate2str() + ".log";
    const string debug = DYEFILEPATH + "dyeing.log";
    // Windows loggers can keep the files open across GoogleTest iterations.
    const int dayBefore = getFileLine(day.c_str());
    const int debugBefore = getFileLine(debug.c_str());

	HelloPrx prx = getObj<HelloPrx>(server.getApplicationCommunicator().get(), "HelloAdapter");

    string strIn="123456";
	string strOut;
	int ret=prx->testDyeing(strIn,strOut);
    EXPECT_EQ(ret, 0);

    // Both loggers flush asynchronously. Never spin on a missing file.
    for (int i = 0; i < 100; ++i)
    {
        if (getFileLine(day.c_str()) - dayBefore >= 4 && getFileLine(debug.c_str()) - debugBefore >= 4) break;
        TC_Common::msleep(50);
    }
    EXPECT_EQ(4, getFileLine(day.c_str()) - dayBefore) << day;
    EXPECT_EQ(4, getFileLine(debug.c_str()) - debugBefore) << debug;

	stopServer(server);
    tarsMockUtil.stopFramework();
//	stopServer(fs);
}




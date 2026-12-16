#include <cassert>
#include <iostream>
#include <vector>
#include "util/tc_common.h"
#include "util/tc_logger.h"
#include "gtest/gtest.h"
#if TARGET_PLATFORM_WINDOWS
#include "servant/Application.h"
#endif

using namespace std;
using namespace tars;

int main(int argc, char** argv)
{
#if TARGET_PLATFORM_LINUX || TARGET_PLATFORM_IOS
	tars::TC_Common::ignorePipe();
#endif

    testing::InitGoogleTest(&argc, argv);
    const int result = RUN_ALL_TESTS();
#if TARGET_PLATFORM_WINDOWS
    // Join the shared client's workers before Windows starts CRT/DLL teardown.
    auto& communicator = Application::getCommunicator();
    if (communicator)
        communicator->terminate();
#endif
    return result;
}
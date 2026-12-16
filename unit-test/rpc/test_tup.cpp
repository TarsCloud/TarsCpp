
#include "hello_test.h"

TEST_F(HelloTest, tupSync)
{
	forEach([&](){
		checkTup();
	});
}

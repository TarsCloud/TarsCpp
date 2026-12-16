
#include "hello_test.h"

TEST_F(HelloTest, tupTransGlobalCommunicator)
{
	shared_ptr<Communicator> c = getCommunicator();

	transGlobalCommunicator([&](Communicator *comm){
		checkTupTransSync(comm);
	}, c.get());
}

TEST_F(HelloTest, tupTransGlobalCommunicatorInCoroutine)
{
	shared_ptr<Communicator> c = getCommunicator();

	transInCoroutineGlobalCommunicator([&](Communicator *comm){
		checkTupTransSync(comm);
	}, c.get());

}

TEST_F(HelloTest, tupTransServerCommunicator)
{
	transServerCommunicator([&](Communicator *comm){
		checkTupTransSync(comm);
	});
}

TEST_F(HelloTest, rpcTupTransServerCommunicatorInCoroutine)
{
	transInCoroutineServerCommunicator([&](Communicator *comm){
		checkTupTransSync(comm);
	});
}

TEST_F(HelloTest, rpcTupTransAllocCommunicator)
{
	transAllocCommunicator([&](Communicator *comm){
		checkTupTransSync(comm);
	});
}

TEST_F(HelloTest, rpcTupTransAllocCommunicatorInCoroutine)
{
	transInCoroutineAllocCommunicator([&](Communicator *comm){
		checkTupTransSync(comm);
	});
}


TEST_F(HelloTest, rpcTupTransComplexCommunicator)
{
	shared_ptr<Communicator> c = getCommunicator();

	transComplexCommunicator([&](Communicator *comm){
		checkTupTransSync(comm);
	}, c.get());
}


TEST_F(HelloTest, rpcTupTransComplexCommunicatorInCoroutine)
{
	shared_ptr<Communicator> c = getCommunicator();

	transInCoroutineComplexCommunicator([&](Communicator *comm){
		checkTupTransSync(comm);
	}, c.get());
}


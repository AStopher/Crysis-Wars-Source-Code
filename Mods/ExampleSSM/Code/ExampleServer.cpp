#include "StdAfx.h"
#include "ServerModConfig.h"

namespace cry::server
{
	void ExampleServer::Initialize()
	{
		CryLogAlways("Server mod initialized");
	}

	void ExampleServer::OnConnect(const Client& client, bool reset)
	{
		CryLogAlways("Channel %d connected (reset %d)", client.channelId, reset);
	}

	void ExampleServer::OnJoin(const Client& client, bool reset)
	{
		CryLogAlways("Channel %d entered the game (reset %d)", client.channelId, reset);
	}

	void ExampleServer::OnDisconnect(const Client& client, bool keepClient)
	{
		CryLogAlways("Channel %d disconnected (retained %d)", client.channelId, keepClient);
	}
}

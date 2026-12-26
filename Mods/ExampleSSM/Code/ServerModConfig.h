#pragma once

#include <ServerMod.h>

namespace cry::server
{
	class ExampleServer
	{
	public:
		void Initialize();
		void OnConnect(const Client& client, bool reset);
		void OnJoin(const Client& client, bool reset);
		void OnDisconnect(const Client& client, bool keepClient);
	};

	using ActiveMod = ExampleServer;
}

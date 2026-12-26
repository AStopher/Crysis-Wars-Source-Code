#pragma once

#include <array>
#include <charconv>
#include <concepts>
#include <cstdint>
#include <limits>
#include <string_view>
#include <utility>

// Source interfaces for server code compiled into the GameDll. No engine vtables
// or transport messages are extended here.
namespace cry::server
{
	class Client
	{
	public:
		Client(int channel, int profile) : channelId(channel), profileId(profile)
		{
			// Script numbers can lose integer precision. Keep the channel's
			// exact decimal digits in this event. A missing ID stays empty.
			if (profileId > 0)
				std::to_chars(text.data(), text.data() + text.size() - 1, profileId);
		}

		const char* ProfileText() const noexcept { return text.data(); }

		const int channelId;
		const int profileId;

	private:
		std::array<char, std::numeric_limits<int>::digits10 + 2> text{};
	};

	template<class Framework>
	Client ReadClient(Framework& framework, int channelId)
	{
		if (!std::in_range<std::uint16_t>(channelId) || channelId == 0)
			return {channelId, 0};
		const auto* channel = framework.GetNetChannel(static_cast<std::uint16_t>(channelId));
		return {channelId, channel ? channel->GetProfileId() : 0};
	}

	// Look up an already connected player by a canonical decimal string. Never
	// narrow a script number, treat a display name as an ID or pick a duplicate.
	template<class ProfileAt>
	int FindProfile(std::string_view text, int count, ProfileAt profileAt)
	{
		if (text.empty() || text.front() == '0')
			return -1;
		int id = 0;
		const char* end = text.data() + text.size();
		const auto parsed = std::from_chars(text.data(), end, id);
		if (parsed.ec != std::errc{} || parsed.ptr != end || id <= 0)
			return -1;

		int match = -1;
		for (int i = 0; i < count; ++i)
		{
			if (profileAt(i) != id)
				continue;
			if (match != -1)
				return -1;
			match = i;
		}
		return match;
	}

	template<class Mod>
	concept ServerMod = std::default_initializable<Mod> && requires(Mod& mod, const Client& client, bool flag)
	{
		{ mod.Initialize() } -> std::same_as<void>;
		{ mod.OnConnect(client, flag) } -> std::same_as<void>;
		{ mod.OnJoin(client, flag) } -> std::same_as<void>;
		{ mod.OnDisconnect(client, flag) } -> std::same_as<void>;
	};

	// Adapt an older mod with Initialize() and short-lived, channel-only
	// player callbacks. No DLL is loaded and no mod owns an engine channel.
	template<class Mod, class Player = typename Mod::Player>
	class LegacyPlayerAdapter
	{
	public:
		void Initialize() { mod.Initialize(); }
		void OnConnect(const Client& client, bool) { Player{}.OnConnect(client.channelId); }
		void OnJoin(const Client& client, bool) { Player{}.OnJoin(client.channelId); }
		void OnDisconnect(const Client& client, bool) { Player{}.OnDisconnect(client.channelId); }

	private:
		Mod mod;
	};
}

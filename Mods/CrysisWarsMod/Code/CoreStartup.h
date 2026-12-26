#pragma once

#include <string_view>
#include <utility>

namespace cry::startup
{
	// The launcher can request a map during a restart. Do not interpret a second
	// console command, an absolute path or a parent directory as part of its name.
	constexpr bool IsLevelName(std::string_view name)
	{
		if (name.empty() || name.size() > 240)
			return false;
		while (true)
		{
			const auto delimiter = name.find_first_of("/\\");
			const auto part = name.substr(0, delimiter);
			if (part.empty() || part == "." || part == ".." ||
			    part.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.-") != std::string_view::npos)
				return false;
			if (delimiter == std::string_view::npos)
				return true;
			name.remove_prefix(delimiter + 1);
		}
	}

	// Both engine interfaces require Shutdown even when their Init failed.
	// The launcher keeps an IGameRef pointing to the same slot throughout.
	template<class Framework, class Game>
	class Session
	{
	public:
		Session() = default;
		Session(const Session&) = delete;
		Session& operator=(const Session&) = delete;

		template<class Params, class MakeGame>
		bool Init(Framework* framework, Params& params, MakeGame create)
		{
			if (m_framework || !framework)
				return false;
			m_framework = framework;
			if (!m_framework->Init(params))
				return false;
			m_game = create(m_framework);
			m_running = m_game && m_game->Init(m_framework)
				&& m_framework->CompleteInit() && m_game->CompleteInit();
			return m_running;
		}

		Game** Slot() { return &m_game; }

		int Update(bool focus, unsigned int flags)
		{
			return m_running ? m_game->Update(focus, flags) : 0;
		}

		void Shutdown()
		{
			m_running = false;
			if (auto* game = std::exchange(m_game, nullptr))
				game->Shutdown();
			if (auto* framework = std::exchange(m_framework, nullptr))
				framework->Shutdown();
		}

	private:
		Framework* m_framework = nullptr;
		Game* m_game = nullptr;
		bool m_running = false;
	};
}

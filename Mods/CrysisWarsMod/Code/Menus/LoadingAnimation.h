#pragma once

#include <algorithm>
#include <chrono>
#include <memory>

struct IFlashPlayer;

namespace cry::loading
{
	// The two clips in Menus_Loading_MP.gfx run at 30 fps. SetProgress seeks
	// and stops both clips. Always derive their phase from elapsed time.
	struct Frame
	{
		float delta;
		int circle;
		int dots;
	};

	class MovieClock
	{
	public:
		using Clock = std::chrono::steady_clock;

		void Reset(Clock::time_point now)
		{
			m_start = m_last = now;
		}

		Frame Sample(Clock::time_point now)
		{
			using namespace std::chrono;
			now = (std::max)(now, m_last);
			const auto elapsed = duration_cast<microseconds>(now - m_start).count();
			const auto delta = duration<float>(now - m_last).count();
			m_last = now;
			const auto phase = elapsed * 30 / 1000000;
			// Limit catch-up in the rest of the movie after a long synchronous load.
			return { (std::min)(delta, 0.1f), 1 + static_cast<int>(phase % 60),
				1 + static_cast<int>(phase % 24) };
		}

	private:
		Clock::time_point m_start{};
		Clock::time_point m_last{};
	};

	inline float Percentage(int amount, int total)
	{
		if (amount <= 0 || total <= 0)
			return 0.0f;
		return amount >= total ? 100.0f : 100.0f * static_cast<float>(amount) / static_cast<float>(total);
	}

	struct Placement
	{
		float x, y, radius;
		int width, height;
	};

	// Only a window-local visual is animated by Windows. No engine object or
	// movie is retained by the compositor.
	class ActivityRing
	{
	public:
		ActivityRing();
		~ActivityRing();
		bool Start(void* window, Placement placement, unsigned rgb);
		void Stop();

	private:
		struct Layer;
		std::unique_ptr<Layer> m_layer;
	};

	class LoadingAnimation
	{
	public:
		void Begin(int mode);
		void ViewportChanged();
		void Advance(IFlashPlayer& movie, float uiDelta);
		void Stop();

	private:
		MovieClock m_clock;
		ActivityRing m_ring;
		int m_mode = 0;
		bool m_firstFrame = false;
	};
}

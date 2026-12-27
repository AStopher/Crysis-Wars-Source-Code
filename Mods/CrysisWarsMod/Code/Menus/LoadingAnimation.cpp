#include "StdAfx.h"
#include "LoadingAnimation.h"
#include "GameCVars.h"
#include <IFlashPlayer.h>
#include <cmath>

namespace cry::loading
{
	namespace
	{
		constexpr auto circle = "_root.Root.Singleplayer.Singleplayer_M.CircleMovie.gotoAndStop";
		constexpr auto dots = "_root.Root.Singleplayer.Singleplayer_M.DotsMovie.gotoAndStop";

		bool Number(IFlashPlayer& movie, const char* path, float& value)
		{
			auto v = SFlashVarValue::CreateUndefined();
			if (!movie.GetVariable(path, &v))
				return false;
			switch (v.GetType())
			{
			case SFlashVarValue::eInt: value = static_cast<float>(v.GetInt()); break;
			case SFlashVarValue::eUInt: value = static_cast<float>(v.GetUInt()); break;
			case SFlashVarValue::eFloat: value = v.GetFloat(); break;
			case SFlashVarValue::eDouble: value = static_cast<float>(v.GetDouble()); break;
			default: return false;
			}
			return std::isfinite(value);
		}

		bool IsLoadingMovie(IFlashPlayer& movie)
		{
			float circleFrames, dotFrames;
			return movie.IsAvailable(circle) && movie.IsAvailable(dots)
				&& Number(movie, "_root.Root.Singleplayer.Singleplayer_M.CircleMovie._totalframes", circleFrames)
				&& Number(movie, "_root.Root.Singleplayer.Singleplayer_M.DotsMovie._totalframes", dotFrames)
				&& circleFrames == 60 && dotFrames == 24;
		}

		void StartRing(ActivityRing& ring, IFlashPlayer& movie)
		{
			const auto* fullscreen = gEnv->pConsole->GetCVar("r_Fullscreen");
			if (!fullscreen || fullscreen->GetIVal() || movie.GetWidth() != 1366 || movie.GetHeight() != 768)
				return;

			// The circle's local origin is the top left of its 24-unit inner disk.
			// Resolve the parent offsets and the actual viewport, including side cropping.
			constexpr const char* paths[][2] = {
				{ "_root.Root._x", "_root.Root._y" },
				{ "_root.Root.Singleplayer._x", "_root.Root.Singleplayer._y" },
				{ "_root.Root.Singleplayer.Singleplayer_M._x", "_root.Root.Singleplayer.Singleplayer_M._y" },
				{ "_root.Root.Singleplayer.Singleplayer_M.CircleMovie._x",
					"_root.Root.Singleplayer.Singleplayer_M.CircleMovie._y" }
			};
			float centerX = 12.0f, centerY = 12.0f;
			for (const auto& path : paths)
			{
				float x, y;
				if (!Number(movie, path[0], x) || !Number(movie, path[1], y))
					return;
				centerX += x;
				centerY += y;
			}
			int left, top, width, height;
			float aspect;
			movie.GetViewport(left, top, width, height, aspect);
			const float scale = height / 768.0f;
			auto* renderer = gEnv->pRenderer;
			Placement placement{ left + centerX * (width / 1366.0f), top + centerY * scale,
				13.5f * scale, renderer->GetWidth(), renderer->GetHeight() };
			ring.Start(reinterpret_cast<void*>(renderer->GetHWND()), placement, g_pGameCVars->hud_colorText);
		}
	}

	void LoadingAnimation::Begin(int mode)
	{
		Stop();
		m_mode = mode;
		m_firstFrame = true;
		m_clock.Reset(MovieClock::Clock::now());
	}

	void LoadingAnimation::ViewportChanged()
	{
		if (m_mode >= 2)
		{
			m_ring.Stop();
			m_firstFrame = true; // Recompute the overlay without restarting the clock.
		}
	}

	void LoadingAnimation::Advance(IFlashPlayer& movie, float uiDelta)
	{
		if (m_firstFrame)
		{
			m_firstFrame = false;
			if (m_mode <= 0 || !IsLoadingMovie(movie))
				m_mode = 0;
			else if (m_mode >= 2)
				StartRing(m_ring, movie);
		}
		if (!m_mode)
		{
			movie.Advance(uiDelta);
			return;
		}

		const auto frame = m_clock.Sample(MovieClock::Clock::now());
		movie.Advance(frame.delta);
		// SetProgress and the percentage bar remain entirely asset-driven.
		// Reapply both phases even if a progress callback just reset the clips.
		movie.Invoke1(circle, SFlashVarValue(frame.circle));
		movie.Invoke1(dots, SFlashVarValue(frame.dots));
	}

	void LoadingAnimation::Stop()
	{
		m_ring.Stop();
		m_mode = 0;
		m_firstFrame = false;
	}
}

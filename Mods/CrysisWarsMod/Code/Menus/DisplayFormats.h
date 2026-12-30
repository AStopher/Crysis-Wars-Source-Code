#pragma once

#include "../DesktopWindow.h"
#include <Cry_Geo.h>
#include <IRenderer.h>
#include <algorithm>
#include <vector>

namespace cry::desktop
{
	template<class Renderer>
	std::vector<DisplayMode> MenuResolutions(Renderer& renderer)
	{
		const int capacity = renderer.EnumDisplayFormats(nullptr);
		if (capacity <= 0)
			return {};

		std::vector<SDispFormat> formats(capacity);
		const int written = renderer.EnumDisplayFormats(formats.data());
		if (written < 0 || written > capacity)
			return {};
		formats.resize(written);

		// Flash selects by pixel size. Preserve the renderer's first occurrence
		// even when other sizes separate the different color formats.
		std::vector<DisplayMode> resolutions;
		for (const auto& format : formats)
		{
			const DisplayMode mode{format.m_Width, format.m_Height, false};
			if (mode.width >= 800 && mode.Valid() &&
				std::find(resolutions.begin(), resolutions.end(), mode) == resolutions.end())
				resolutions.push_back(mode);
		}
		return resolutions;
	}
}

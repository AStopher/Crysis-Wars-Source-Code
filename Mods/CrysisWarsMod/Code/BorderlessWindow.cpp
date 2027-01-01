#include "StdAfx.h"
#include "BorderlessWindow.h"

#if defined(WIN32)
#include <Cry_Geo.h>
#include <IRenderer.h>
#include <Windows.h>
#endif

namespace cry::desktop
{
	BorderlessWindow::CursorScale BorderlessWindow::Cursor(IRenderer* renderer) const
	{
#if defined(WIN32)
		if (!enabled || !fullscreen || !renderer) return {};
		RECT client{};
		const int width = renderer->GetWidth(), height = renderer->GetHeight();
		if (width <= 0 || height <= 0 || !GetClientRect(reinterpret_cast<HWND>(renderer->GetHWND()), &client) ||
			client.right <= 0 || client.bottom <= 0) return {};
		return {width, height, client.right, client.bottom};
#else
		return {}; // No desktop coordinate scaling on the dedicated server.
#endif
	}
}

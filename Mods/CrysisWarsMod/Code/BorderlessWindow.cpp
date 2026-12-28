#include "StdAfx.h"
#include "BorderlessWindow.h"

#include <Cry_Geo.h>
#include <IRenderer.h>
#include <Windows.h>

namespace cry::desktop
{
	BorderlessWindow::CursorScale BorderlessWindow::Cursor(IRenderer* renderer) const
	{
		if (!enabled || !fullscreen || !renderer) return {};
		RECT client{};
		const int width = renderer->GetWidth(), height = renderer->GetHeight();
		if (width <= 0 || height <= 0 || !GetClientRect(reinterpret_cast<HWND>(renderer->GetHWND()), &client) ||
			client.right <= 0 || client.bottom <= 0) return {};
		return {width, height, client.right, client.bottom};
	}
}

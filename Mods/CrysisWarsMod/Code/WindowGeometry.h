#pragma once

#include "DesktopWindow.h"
#include <Windows.h>

namespace cry::desktop
{
	// The retail renderer can change its backbuffer without moving the HWND.
	// Restrict all corrections to our own top-level class on the game thread.
	class WindowGeometry
	{
	public:
		WindowGeometry(HINSTANCE owner, WNDPROC procedure) : m_owner(owner), m_procedure(procedure) {}

		DisplayMode NativeMode(HWND window) const
		{
			MONITORINFOEXW info{};
			info.cbSize = sizeof(info);
			DEVMODEW mode{};
			mode.dmSize = sizeof(mode);
			if (!Owned(window) || !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info) ||
				!EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode)) return {};
			return {static_cast<int>(mode.dmPelsWidth), static_cast<int>(mode.dmPelsHeight), true};
		}

		void Remember(HWND window)
		{
			if (!Owned(window) || IsIconic(window) || IsZoomed(window)) return;
			m_frame = GetWindowLongW(window, GWL_STYLE) & frameMask;
			m_edges = GetWindowLongW(window, GWL_EXSTYLE) & edgeMask;
		}

		bool Fit(HWND window, DisplayMode mode, HMONITOR restoreMonitor = nullptr)
		{
			if (!mode.Valid() || !Owned(window) || IsIconic(window) || IsZoomed(window)) return false;
			RECT target{0, 0, mode.width, mode.height};
			MONITORINFO info{sizeof(info)};
			if (mode.fullscreen || restoreMonitor)
			{
				if ((!restoreMonitor || !GetMonitorInfoW(restoreMonitor, &info)) &&
					!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info)) return false;
				if (mode.fullscreen) target = info.rcMonitor;
			}
			bool changed = false;
			if (mode.fullscreen || restoreMonitor)
			{
				const DWORD style = GetWindowLongW(window, GWL_STYLE);
				const DWORD extra = GetWindowLongW(window, GWL_EXSTYLE);
				const DWORD frame = (style & ~frameMask) | (mode.fullscreen ? WS_POPUP : m_frame);
				const DWORD edges = (extra & ~edgeMask) | (mode.fullscreen ? 0 : m_edges);
				if (frame != style) SetWindowLongW(window, GWL_STYLE, frame);
				if (extra != edges) SetWindowLongW(window, GWL_EXSTYLE, edges);
				changed = frame != style || extra != edges;
			}

			// Measure the actual non-client margins at this window's DPI. A style
			// change may recalculate them once during SetWindowPos.
			for (int attempt = 0; attempt < 3; ++attempt)
			{
				RECT client{}, outer{};
				POINT origin{};
				if (!Owned(window) || IsIconic(window) || IsZoomed(window) ||
					!GetWindowRect(window, &outer) || !GetClientRect(window, &client) ||
					!ClientToScreen(window, &origin)) return false;
				const int dw = target.right - target.left - client.right;
				const int dh = target.bottom - target.top - client.bottom;
				const int width = outer.right - outer.left + dw;
				const int height = outer.bottom - outer.top + dh;
				int left = outer.left, top = outer.top;
				if (mode.fullscreen)
				{
					left += target.left - origin.x;
					top += target.top - origin.y;
				}
				else if (restoreMonitor)
				{
					left = info.rcWork.left + (info.rcWork.right - info.rcWork.left - width) / 2;
					top = info.rcWork.top + (info.rcWork.bottom - info.rcWork.top - height) / 2;
				}
				UINT flags = SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER;
				if (left == outer.left && top == outer.top) flags |= SWP_NOMOVE;
				if (!changed && !dw && !dh && (flags & SWP_NOMOVE)) return true;
				if (changed) flags |= SWP_FRAMECHANGED;
				if (attempt == 2 || !SetWindowPos(window, nullptr, left, top, width, height, flags)) return false;
				changed = false;
			}
			return false;
		}

	private:
		bool Owned(HWND window) const
		{
			DWORD process = 0;
			return window && m_owner && m_procedure &&
				GetWindowThreadProcessId(window, &process) == GetCurrentThreadId() &&
				process == GetCurrentProcessId() && GetAncestor(window, GA_ROOT) == window &&
				!(GetWindowLongW(window, GWL_STYLE) & WS_CHILD) &&
				GetClassLongPtrW(window, GCLP_HMODULE) == reinterpret_cast<ULONG_PTR>(m_owner) &&
				GetClassLongPtrW(window, GCLP_WNDPROC) == reinterpret_cast<ULONG_PTR>(m_procedure);
		}

		static constexpr DWORD frameMask = WS_OVERLAPPEDWINDOW | WS_POPUP;
		static constexpr DWORD edgeMask = WS_EX_CLIENTEDGE | WS_EX_WINDOWEDGE | WS_EX_STATICEDGE | WS_EX_DLGMODALFRAME;
		HINSTANCE m_owner;
		WNDPROC m_procedure;
		DWORD m_frame = WS_OVERLAPPEDWINDOW, m_edges = 0;
	};
}

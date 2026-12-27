#include "StdAfx.h"

#include "CoreStartup.h"
#include <IGameFramework.h>
#include <IGameStartup.h>
#include <IHardwareMouse.h>
#include <atomic>
#include <cwchar>
#include <cstdio>
#include <iterator>
#include <Windows.h>

extern "C" IGame* CreateGame(IGameFramework* framework);

namespace
{
	// CryRenderD3D9 and CryRenderD3D10 create a window of this class when a
	// host has not supplied one. Registration must precede framework Init.
	constexpr char WindowClass[] = "CryENGINE";
	ISystem* windowSystem = nullptr;
	std::atomic_bool windowCloseRequested{false};

	LRESULT CALLBACK GameWindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
	{
		if (message == WM_CLOSE)
		{
			// The framework can pump WM_CLOSE during Init or an update and
			// consume WM_QUIT before Run gets to the next message loop.
			windowCloseRequested = true;
			PostQuitMessage(0);
			return 0;
		}
		if (windowSystem)
		{
			const int x = static_cast<short>(LOWORD(lparam));
			const int y = static_cast<short>(HIWORD(lparam));
			auto dispatch = [](ESystemEvent event, UINT_PTR first = 0, UINT_PTR second = 0) {
				if (auto* events = windowSystem->GetISystemEventDispatcher())
					events->OnSystemEvent(event, first, second);
			};
			switch (message)
			{
			case WM_SETFOCUS:
			case WM_KILLFOCUS:
				dispatch(ESYSTEM_EVENT_CHANGE_FOCUS, message == WM_SETFOCUS);
				break;
			case WM_MOVE:
				dispatch(ESYSTEM_EVENT_MOVE, x, y);
				break;
			case WM_SIZE:
				if (wparam != SIZE_MINIMIZED)
					dispatch(ESYSTEM_EVENT_RESIZE, LOWORD(lparam), HIWORD(lparam));
				break;
			case WM_INPUTLANGCHANGE:
				dispatch(ESYSTEM_EVENT_LANGUAGE_CHANGE, wparam, lparam);
				break;
			case WM_MOUSEMOVE:
			case WM_LBUTTONDOWN:
			case WM_LBUTTONUP:
			case WM_LBUTTONDBLCLK:
				if (auto* mouse = windowSystem->GetIHardwareMouse())
				{
					const auto event = message == WM_MOUSEMOVE ? HARDWAREMOUSEEVENT_MOVE :
						message == WM_LBUTTONDOWN ? HARDWAREMOUSEEVENT_LBUTTONDOWN :
						message == WM_LBUTTONUP ? HARDWAREMOUSEEVENT_LBUTTONUP : HARDWAREMOUSEEVENT_LBUTTONDOUBLECLICK;
					mouse->Event(x, y, event);
				}
				return 0;
			}
		}
		return DefWindowProcA(window, message, wparam, lparam);
	}

	HMODULE OpenFramework()
	{
		// Use the launcher directory even if the current directory is the game root.
		wchar_t path[MAX_PATH]{};
		const DWORD size = GetModuleFileNameW(nullptr, path, MAX_PATH);
		if (!size || size >= MAX_PATH)
			return nullptr;
		wchar_t* separator = std::wcsrchr(path, L'\\');
		if (!separator || (separator - path) + std::size(L"\\CryAction.dll") > std::size(path))
			return nullptr;
		wcscpy_s(separator, std::size(path) - (separator - path), L"\\CryAction.dll");
		return LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
	}

	class CoreStartup final : public IGameStartup
	{
	public:
		IGameRef Init(SSystemInitParams& params) override
		{
			if (m_action)
				return {};
			windowCloseRequested = false;
			if (!RegisterWindow(params))
				return {};
			m_action = OpenFramework();
			if (!m_action)
				return {};
			auto create = reinterpret_cast<IGameFramework::TEntryFunction>(
				GetProcAddress(m_action, "CreateGameFramework"));
			if (!create || !m_session.Init(create(), params, CreateGame))
				return {};

			params.pSystem = gEnv->pSystem;
			if (m_windowOwner)
				windowSystem = params.pSystem;
			CryLogAlways("C++20 GameDll initialized in base game mode.");
			gEnv->pSystem->ExecuteCommandLine();
			return IGameRef(m_session.Slot());
		}

		void Shutdown() override
		{
			windowSystem = nullptr;
			m_session.Shutdown();
			if (auto owner = std::exchange(m_windowOwner, nullptr))
				UnregisterClassA(WindowClass, owner);
			if (auto module = std::exchange(m_action, nullptr))
				FreeLibrary(module);
		}

		int Update(bool focus, unsigned int flags) override
		{
			return m_session.Update(focus, flags);
		}

		bool GetRestartLevel(char** name) override
		{
			if (name)
				*name = nullptr;
			return false;
		}

		const char* GetPatch() const override { return nullptr; }

		bool GetRestartMod(char* name, int capacity) override
		{
			if (name && capacity > 0)
				name[0] = '\0';
			return false;
		}

		int Run(const char* level) override
		{
			if (!*m_session.Slot())
				return 1;
			if (level && *level && !windowCloseRequested)
			{
				if (!cry::startup::IsLevelName(level))
					return 1;
				char command[256]{};
				std::snprintf(command, sizeof(command), "map %s", level);
				gEnv->pConsole->ExecuteString(command);
			}

			const bool dedicated = gEnv->pSystem->IsDedicated();
			while (!gEnv->pSystem->IsQuitting())
			{
				MSG message;
				while (!windowCloseRequested && PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
				{
					if (message.message == WM_QUIT)
					{
						windowCloseRequested = true;
						break;
					}
					TranslateMessage(&message);
					DispatchMessageW(&message);
				}
				if (windowCloseRequested)
				{
					if (!gEnv->pSystem->IsQuitting())
						gEnv->pSystem->Quit();
					return 0;
				}
				if (!Update(dedicated || GetFocus() != nullptr, 0))
					break;
			}
			return 0;
		}

	private:
		bool RegisterWindow(const SSystemInitParams& params)
		{
			if (params.bDedicatedServer || params.hWnd)
				return true;
			auto exe = params.hInstance ? static_cast<HINSTANCE>(params.hInstance) : GetModuleHandleW(nullptr);
			WNDCLASSA wc{};
			if (GetClassInfoA(exe, WindowClass, &wc))
				return true; // A host can supply its own class. It retains ownership.
			wc.style = CS_OWNDC | CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
			wc.lpfnWndProc = GameWindowProc;
			wc.hInstance = exe;
			wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
			wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
			wc.lpszClassName = WindowClass;
			if (!RegisterClassA(&wc))
				return false;
			m_windowOwner = exe;
			return true;
		}

		HINSTANCE m_windowOwner = nullptr;
		HMODULE m_action = nullptr;
		cry::startup::Session<IGameFramework, IGame> m_session;
	};
}

extern "C" GAME_API IGameStartup* CreateGameStartup()
{
	static CoreStartup startup;
	return &startup;
}

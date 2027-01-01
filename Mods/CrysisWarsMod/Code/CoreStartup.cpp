#include "StdAfx.h"

#include "CoreStartup.h"
#include <IGameFramework.h>
#include <IGameStartup.h>
#include <cstdio>

#if defined(WIN32)
#include "DesktopWindow.h"
#include "BorderlessWindow.h"
#include "WindowGeometry.h"
#include "Game.h"
#include "Menus/FlashMenuObject.h"
#include <IHardwareMouse.h>
#include <IRenderer.h>
#include <array>
#include <atomic>
#include <cwchar>
#include <iterator>
#include <Windows.h>
#else
#include <dlfcn.h>
#include "../../../Code/CryEngine/LinuxRuntime/CryBaseDirectory.h"
#endif
#include <CryLibrary.h>

#ifdef WARS_DISTRIBUTION_BUILD
#include "WarsDistributionVersion.h"
#else
#define WARS_VERSION_LABEL "v1.6 (Unofficial)"
#endif

extern "C" IGame* CreateGame(IGameFramework* framework);

namespace
{
#if defined(WIN32)
	// CryRenderD3D9 and CryRenderD3D10 create a window of this class when a
	// host has not supplied one. Registration must precede framework Init.
	constexpr wchar_t WindowClass[] = L"CryENGINE";
	ISystem* windowSystem = nullptr;
	std::atomic_bool windowCloseRequested{false};
	bool toggleFullscreen = false;
	cry::desktop::TextInput textInput;

	void ReleaseInput(HWND window)
	{
		textInput = {};
		if (window && GetCapture() == window)
			ReleaseCapture();
		if (windowSystem)
			if (auto* input = windowSystem->GetIInput())
				input->ClearKeyState();
	}

	void PostCharacter(unsigned character)
	{
		auto* input = windowSystem->GetIInput();
		if (!character || !input) return;
		// TKeyName borrows its buffer. Keep ASCII names alive for input listeners.
		static constexpr auto names = [] {
			std::array<std::array<char, 2>, 128> result{};
			for (size_t i = 32; i < 127; ++i) result[i][0] = static_cast<char>(i);
			return result;
		}();
		SInputEvent event;
		event.deviceId = eDI_Keyboard;
		event.state = eIS_UI;
		event.keyName = names[character < 128 ? character : 0].data();
		event.timestamp = character; // MapToFlashKeyEvent reads its Unicode value here.
		event.modifiers = input->GetModifiers();
		event.value = 1.0f;
		if (windowSystem->GetIConsole()->GetStatus())
			input->PostInputEvent(event);
		else
			cry::desktop::DispatchText(*input, g_pGame ? g_pGame->GetMenu() : nullptr, event);
	}

	LRESULT CALLBACK GameWindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
	{
		if (message == WM_CLOSE)
		{
			// The framework can pump WM_CLOSE during Init or an update and
			// consume WM_QUIT before Run gets to the next message loop.
			windowCloseRequested = true;
			ReleaseInput(window);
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
			case WM_CHAR:
				if (GetFocus() == window)
					PostCharacter(textInput.Read(static_cast<unsigned>(wparam)));
				return 0;
			case WM_UNICHAR:
				if (wparam == UNICODE_NOCHAR) return TRUE;
				if (GetFocus() == window && wparam <= 0x10ffff)
					PostCharacter(textInput.Read(static_cast<unsigned>(wparam)));
				return 0;
			case WM_SYSKEYDOWN:
				if (wparam == VK_RETURN && (lparam & (1u << 29)))
				{
					if (cry::desktop::ToggleRequested(lparam))
						toggleFullscreen = !toggleFullscreen;
					return 0;
				}
				break;
			case WM_SYSCHAR:
				if (wparam == VK_RETURN) return 0;
				break;
			case WM_ACTIVATEAPP:
				if (!wparam) ReleaseInput(window);
				break;
			case WM_SETFOCUS:
			case WM_KILLFOCUS:
				if (message == WM_KILLFOCUS)
				{
					ReleaseInput(window);
					// A blocking load can pump loss and regain between game updates.
					if (g_pGame) g_pGame->NotifyAudioFocusLoss();
				}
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
		return DefWindowProcW(window, message, wparam, lparam);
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

#else
	// The native dedicated distribution keeps CryAction.so beside the game module.
	// $ORIGIN is resolved by the ELF loader, independent of the working directory.
	HMODULE OpenFramework()
	{
		auto module = dlopen("$ORIGIN/CryAction.so", RTLD_NOW | RTLD_GLOBAL);
		if (!module)
			std::fprintf(stderr, "Could not open CryAction.so: %s\n", dlerror());
		return module;
	}
	constexpr bool windowCloseRequested = false;
#endif

	class CoreStartup final : public IGameStartup
	{
	public:
		IGameRef Init(SSystemInitParams& params) override
		{
			if (m_action)
				return {};
#if defined(WIN32)
			windowCloseRequested = false;
			toggleFullscreen = false;
			textInput = {};
			m_display = {};
			m_checkWindow = false;
			cry::desktop::borderlessWindow = {};
			if (!RegisterWindow(params) || (m_windowOwner && !cry::desktop::borderlessWindow.Prepare(params.szSystemCmdLine)))
				return {};
#else
			if (!params.bDedicatedServer)
			{
				std::fputs("Linux startup requires dedicated server mode.\n", stderr);
				return {};
			}
			if (!CryLinuxEnterGameDirectory())
			{
				std::perror("Could not enter the Linux game directory");
				return {};
			}
#endif
			m_action = OpenFramework();
			if (!m_action)
				return {};
			auto create = reinterpret_cast<IGameFramework::TEntryFunction>(
				CryGetProcAddress(m_action, "CreateGameFramework"));
#if defined(WIN32)
			auto makeGame = [this](IGameFramework* framework) {
				auto* system = framework->GetISystem();
				auto* renderer = system ? system->GetIRenderer() : nullptr;
				const auto type = renderer ? renderer->GetRenderType() : eRT_Undefined;
				if (m_windowOwner && (type == eRT_DX9 || type == eRT_DX10))
				{
					auto& policy = cry::desktop::borderlessWindow;
					policy.enabled = true;
					policy.fullscreen = policy.initial.value_or(false);
					if (auto* full = system->GetIConsole()->GetCVar("r_Fullscreen"))
						if (full->GetIVal()) full->Set(0);
				}
				return CreateGame(framework);
			};
#else
			auto makeGame = CreateGame;
#endif
			if (!create || !m_session.Init(create(), params, makeGame))
				return {};

			params.pSystem = gEnv->pSystem;
#if defined(WIN32)
			if (m_windowOwner)
			{
				windowSystem = params.pSystem;
				m_geometry = {m_windowOwner, GameWindowProc};
				ApplyDisplaySettings();
			}
#endif
			CryLogAlways("Game version: %s", WARS_VERSION_LABEL);
			gEnv->pSystem->ExecuteCommandLine();
			return IGameRef(m_session.Slot());
		}

		void Shutdown() override
		{
#if defined(WIN32)
			if (windowSystem)
			{
				ReleaseInput(GameWindow());
				if (auto* input = windowSystem->GetIInput())
					input->SetExclusiveMode(eDI_Keyboard, false);
			}
			windowSystem = nullptr;
#endif
			m_session.Shutdown();
#if defined(WIN32)
			cry::desktop::borderlessWindow = {};
			if (auto owner = std::exchange(m_windowOwner, nullptr))
				UnregisterClassW(WindowClass, owner);
#endif
			if (auto module = std::exchange(m_action, nullptr))
				CryFreeLibrary(module);
		}

		int Update(bool focus, unsigned int flags) override
		{
#if defined(WIN32)
			if (focus && windowSystem)
				ApplyDisplaySettings();
#endif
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

#if defined(WIN32)
			const bool dedicated = gEnv->pSystem->IsDedicated();
#endif
			while (!gEnv->pSystem->IsQuitting())
			{
#if defined(WIN32)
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
				auto window = GameWindow();
				const bool focus = dedicated || (window ? GetFocus() == window && !IsIconic(window) : GetFocus() != nullptr);
#else
				constexpr bool focus = true; // Headless dedicated server.
#endif
				if (!Update(focus, 0))
					break;
			}
			return 0;
		}

	private:
#if defined(WIN32)
		static HWND GameWindow()
		{
			auto* renderer = windowSystem ? windowSystem->GetIRenderer() : nullptr;
			return renderer ? reinterpret_cast<HWND>(renderer->GetHWND()) : nullptr;
		}

		// Flash may set both dimensions and fullscreen in one frame. Reconfigure
		// the device once, outside the Flash callback and the window procedure.
		void ApplyDisplaySettings()
		{
			auto* console = windowSystem->GetIConsole();
			auto* renderer = windowSystem->GetIRenderer();
			if (!console || !renderer) return;
			auto* x = console->GetCVar("r_Width");
			auto* y = console->GetCVar("r_Height");
			auto* full = console->GetCVar("r_Fullscreen");
			if (!x || !y || !full) return;
			auto& policy = cry::desktop::borderlessWindow;
			const bool toggle = std::exchange(toggleFullscreen, false);
			if (policy.enabled && full->GetIVal())
			{
				policy.fullscreen = true;
				full->Set(0);
			}
			if (!policy.enabled && toggle)
				full->Set(full->GetIVal() ? 0 : 1);
			cry::desktop::DisplayMode next{x->GetIVal(), y->GetIVal(), full->GetIVal() != 0};
			if (!m_display.Valid())
			{
				m_display = {renderer->GetWidth(), renderer->GetHeight(), next.fullscreen};
				AlignWindow(nullptr);
				return;
			}
			if (policy.enabled)
			{
				const auto native = toggle && !policy.fullscreen ? m_geometry.NativeMode(GameWindow()) : cry::desktop::DisplayMode{};
				next = policy.Requested(m_display, next, toggle, native);
				if (x->GetIVal() != next.width) x->Set(next.width);
				if (y->GetIVal() != next.height) y->Set(next.height);
			}
			if (m_display == next)
			{
				// Some devices finish the style change after the first Present.
				if (m_checkWindow && !IsIconic(GameWindow()) && !IsZoomed(GameWindow()))
				{
					m_checkWindow = false;
					if (!m_geometry.Fit(GameWindow(), m_display, m_restoreMonitor))
						CryLogAlways("Could not match the game window to the requested display mode.");
				}
				return;
			}
			if (!m_display.fullscreen) m_geometry.Remember(GameWindow());
			// The renderer may move the HWND when it changes backbuffer size.
			const HMONITOR restoreMonitor = m_display.fullscreen && !next.fullscreen
				? MonitorFromWindow(GameWindow(), MONITOR_DEFAULTTONEAREST) : nullptr;
			const bool exclusive = next.fullscreen && !policy.enabled;
			const bool resize = policy.NeedsDeviceChange(m_display, next);
			if (!next.Valid() || (resize && !renderer->ChangeResolution(next.width, next.height, renderer->GetColorBpp(), 0, exclusive)))
			{
				x->Set(m_display.width);
				y->Set(m_display.height);
				if (policy.enabled) policy.fullscreen = m_display.fullscreen;
				else full->Set(m_display.fullscreen ? 1 : 0);
				CryLogAlways("Display mode rejected (%dx%d, fullscreen %d). Previous settings restored.",
					next.width, next.height, next.fullscreen);
				return;
			}
			const bool toggled = m_display.fullscreen != next.fullscreen;
			m_display = next;
			if (toggled && !policy.enabled)
				if (auto* events = windowSystem->GetISystemEventDispatcher())
					events->OnSystemEvent(ESYSTEM_EVENT_TOGGLE_FULLSCREEN, next.fullscreen, 0);
			AlignWindow(restoreMonitor);
		}

		void AlignWindow(HMONITOR restoreMonitor)
		{
			m_restoreMonitor = restoreMonitor;
			m_geometry.Fit(GameWindow(), m_display, restoreMonitor);
			m_checkWindow = true;
		}

		bool RegisterWindow(const SSystemInitParams& params)
		{
			if (params.bDedicatedServer || params.hWnd)
				return true;
			auto exe = params.hInstance ? static_cast<HINSTANCE>(params.hInstance) : GetModuleHandleW(nullptr);
			WNDCLASSW wc{};
			if (GetClassInfoW(exe, WindowClass, &wc))
				return true; // A host can supply its own class. It retains ownership.
			wc.style = CS_OWNDC | CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
			wc.lpfnWndProc = GameWindowProc;
			wc.hInstance = exe;
			wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
			wc.hIcon = LoadIconW(exe, MAKEINTRESOURCEW(101));
			if (!wc.hIcon) wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
			wc.lpszClassName = WindowClass;
			if (!RegisterClassW(&wc))
				return false;
			m_windowOwner = exe;
			return true;
		}

		HINSTANCE m_windowOwner = nullptr;
		cry::desktop::WindowGeometry m_geometry{nullptr, nullptr};
		HMONITOR m_restoreMonitor = nullptr;
		bool m_checkWindow = false;
		cry::desktop::DisplayMode m_display{};
#endif
		HMODULE m_action = nullptr;
		cry::startup::Session<IGameFramework, IGame> m_session;
	};
}

extern "C" GAME_API IGameStartup* CreateGameStartup()
{
	static CoreStartup startup;
	return &startup;
}

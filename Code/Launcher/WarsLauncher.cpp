// Windows host for the published IGameStartup interface in Crysis Wars 1.5.
#include <CryModuleDefs.h>
#define eCryModule eCryM_Game
#include <platform.h>
#include <Cry_Math.h>
#include <ISystem.h>
#include <IGameStartup.h>
#include <ILog.h>
#include <Cry_Geo.h>
#include <IRenderer.h>
#include <Windows.h>
#include <shellapi.h>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <iterator>
#include "LauncherOptions.h"

namespace
{
	using cry::launcher::Options;
	using cry::launcher::Renderer;

	static_assert(sizeof(void*) == 8);
	constexpr DWORD search = LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32;

	int Failure(const Options& options, int code, const wchar_t* action, DWORD error = 0)
	{
		wchar_t message[768]{};
		if (error)
			swprintf_s(message, L"%s\n\nWindows error %lu.", action, error);
		else
			wcscpy_s(message, action);
		OutputDebugStringW(message);
		if (!options.quiet)
			MessageBoxW(nullptr, message, L"Crysis Wars launcher", MB_OK | MB_ICONERROR);
		return code;
	}

	bool GameDirectory()
	{
		wchar_t path[MAX_PATH]{};
		const auto count = GetModuleFileNameW(nullptr, path, MAX_PATH);
		if (!count || count >= MAX_PATH)
			return false;
		auto* name = std::wcsrchr(path, L'\\');
		if (!name)
			return false;
		*name = 0;
		auto* bin = std::wcsrchr(path, L'\\');
		if (!bin || _wcsicmp(bin + 1, L"Bin64") != 0)
			return false;
		bin[1] = 0;
		if (!SetCurrentDirectoryW(path))
			return false;
		const auto game = GetFileAttributesW(L"Game");
		return game != INVALID_FILE_ATTRIBUTES && (game & FILE_ATTRIBUTE_DIRECTORY) != 0;
	}

	bool ReadOptions(Options& options, const wchar_t* command, SSystemInitParams& params)
	{
		int argc = 0;
		auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
		if (!argv)
			return false;
		for (int i = 1; i < argc; ++i)
			options.Read(argv[i]);
		LocalFree(argv);

		// The engine takes an ANSI command line. Reject truncation and lossy conversions.
		char arguments[sizeof(params.szSystemCmdLine)]{};
		wchar_t check[std::size(arguments)]{};
		const int count = WideCharToMultiByte(CP_ACP, 0, command, -1, arguments,
			static_cast<int>(std::size(arguments)), nullptr, nullptr);
		if (!count || !MultiByteToWideChar(CP_ACP, 0, arguments, count, check,
			static_cast<int>(std::size(check))) || std::wcscmp(command, check) != 0)
			return false;
		wchar_t file[MAX_PATH]{};
		const auto size = GetModuleFileNameW(nullptr, file, MAX_PATH);
		const auto* name = size && size < MAX_PATH ? std::wcsrchr(file, L'\\') : nullptr;
		return options.Build(params.szSystemCmdLine, arguments, name && _wcsicmp(name + 1, L"Crysis.exe") == 0);
	}

	int CheckClientLibraries(const Options& options)
	{
		const bool dx10 = options.renderer == Renderer::Dx10;
		const wchar_t* libraries[] = { L"xinput1_3.dll", dx10 ? L"d3dx10_34.dll" : L"d3dx9_34.dll",
			dx10 ? L"d3dcompiler_34.dll" : nullptr };
		for (const auto* library : libraries)
		{
			if (!library)
				continue;
			auto module = LoadLibraryExW(library, nullptr, search);
			if (!module)
			{
				const auto error = GetLastError();
				wchar_t reason[384]{};
				swprintf_s(reason, L"Cannot load %s. Check the x64 DirectX End-User Runtimes "
					L"(June 2010) from Microsoft. A current DirectX version alone may lack these components.", library);
				return Failure(options, 5, reason, error);
			}
			FreeLibrary(module);
		}
		return 0;
	}

	void LogCheck(ILog& log, const char* format, ...)
	{
		std::va_list args;
		va_start(args, format);
		log.LogV(ILog::eAlways, format, args);
		va_end(args);
	}

	int CheckStartup(IGameStartup& startup, ISystem& system, const Options& options)
	{
		auto* renderer = options.dedicated ? nullptr : system.GetIRenderer();
		const auto first = renderer ? renderer->GetFrameID(false) : 0;
		const auto start = GetTickCount64();
		unsigned int updates = 0;
		while (updates < 8 && !system.IsQuitting() && GetTickCount64() - start < 30000)
		{
			MSG msg;
			while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
			{
				if (msg.message == WM_QUIT)
					return 11;
				TranslateMessage(&msg);
				DispatchMessageW(&msg);
			}
			if (!startup.Update(true, 0))
				break;
			++updates;
		}
		const auto frames = renderer ? renderer->GetFrameID(false) - first : 0;
		const auto expected = options.renderer == Renderer::Dx10 ? eRT_DX10 : eRT_DX9;
		const bool ready = updates == 8 && system.IsDedicated() == options.dedicated &&
			(options.dedicated || (renderer && renderer->GetRenderType() == expected &&
				IsWindow(reinterpret_cast<HWND>(renderer->GetHWND())) && frames > 0));
		if (auto* log = system.GetILog())
			LogCheck(*log, "WarsLauncher startup check %s, %s, updates %u, rendered frames %d",
				ready ? "passed" : "failed", options.dedicated ? "dedicated" :
				(expected == eRT_DX10 ? "D3D10" : "D3D9"), updates, frames);
		return ready ? 0 : Failure(options, 11, L"The engine did not complete the requested startup check.");
	}

	int RunGame(HMODULE game, SSystemInitParams& params, const Options& options)
	{
		auto create = reinterpret_cast<IGameStartup::TEntryFunction>(GetProcAddress(game, "CreateGameStartup"));
		auto* startup = create ? create() : nullptr;
		if (!startup)
			return Failure(options, 8, L"CryGame.dll must provide CreateGameStartup. "
				L"Use the x64 base game DLL or the original game module.");

		IGame* instance = startup->Init(params);
		int result = 0;
		if (!instance || !params.pSystem)
			result = Failure(options, 9, L"Game initialisation failed. Check the game log, "
				L"the x64 engine DLLs and the data files in Game.");
		else
		{
			if (!options.dedicated)
				if (auto* renderer = params.pSystem->GetIRenderer())
					SetWindowTextA(reinterpret_cast<HWND>(renderer->GetHWND()),
						"Crysis Wars v1.6 (Unofficial) | Built " __DATE__ " " __TIME__);
			result = options.check ? CheckStartup(*startup, *params.pSystem, options) : startup->Run(nullptr);
			// The retail Run can return on WM_QUIT while the engine is still active.
			// Follow the normal menu quit path before releasing the framework.
			if (!params.pSystem->IsQuitting())
				params.pSystem->Quit();
		}
		startup->Shutdown();
		return result;
	}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int)
{
	Options options;
	SSystemInitParams params{};
	if (!ReadOptions(options, command, params))
		return Failure(options, 2, L"Invalid or too long a command line. Select either -dx9 or -dx10.");
	if (!GameDirectory() || !SetDefaultDllDirectories(search))
		return Failure(options, 3, L"Place WarsLauncher.exe in the game's Bin64 folder, next to CryGame.dll.");

	// This engine stores some pool addresses in 32-bit fields. Never change Windows policy.
	PROCESS_MITIGATION_ASLR_POLICY layout{};
	if (GetProcessMitigationPolicy(GetCurrentProcess(), ProcessASLRPolicy, &layout, sizeof(layout)) &&
		layout.EnableHighEntropy)
		return Failure(options, 4, L"High-entropy address allocation is active for this process. "
			L"This version of CrySystem cannot use that layout. Use the compact x64 launcher build.");

	if (!options.dedicated)
	{
		if (const int status = CheckClientLibraries(options))
			return status;
	}
	auto system = LoadLibraryExW(L"CrySystem.dll", nullptr, search);
	if (!system)
		return Failure(options, 6, L"CrySystem.dll failed to initialise. Check the original x64 engine "
			L"and the Visual C++ 2005 SP1 x64 runtime.", GetLastError());

	auto game = LoadLibraryExW(L"CryGame.dll", nullptr, search);
	if (!game)
	{
		const auto error = GetLastError();
		FreeLibrary(system);
		return Failure(options, 7, L"Cannot load CryGame.dll. Check that the DLL and its "
			L"Visual C++ runtime are both x64.", error);
	}

	params.hInstance = instance;
	params.bDedicatedServer = options.dedicated;
	params.szLogFileName = options.dedicated ? "Server.log" : "Game.log";
	const int status = RunGame(game, params, options);
	FreeLibrary(game);
	FreeLibrary(system);
	return status;
}

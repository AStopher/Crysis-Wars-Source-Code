# SDK migration and verification

## What changed

The native solution retains the original project GUIDs, source groups and the 199 original GameDll translation units. Additional sources handle multiplayer map setup, HTTPS transfers and archive validation. Server mod bindings and custom sources compile only when selected. It uses the Windows SDK resource headers and the cursor and icon in the mod directory. Source files that the SDK includes directly from other files stay outside the compile list. The core build settings live in [CrysisWarsSDK.props](../Code/CryEngine/CrysisWarsSDK.props).

The project uses conforming C++20, MSVC's C++ version macro, the original Windows-1252 source encoding and the DLL runtime. Profile retains the engine memory manager and Debug uses the debug runtime. The separate test executable uses the CRT to exercise the headers without a game installation.

* The SDK hash map uses `std::unordered_map` with the existing hash and equality rules. Case-insensitive lookups still compare string contents.
* Indexed events preserve the pointer-sized `GameplayEvent::extra` field. Use `EntityIdExtra` and `GetExtraEntityId` only for events that carry an entity ID.
* The aligned array allocator preserves the existing prefix and 16-byte element alignment on x64. Copying during reallocation respects the smaller block. Sized and unsized deletes return memory to the same module.
* A one-byte `SwapEndian` needs no type metadata. This removes the [original Debug link failure](https://stackoverflow.com/questions/24580523/) without changing the multi-byte path.
* Owners use `std::unique_ptr` and the grab handler processes every item in order. If a mod implements `ILoadGame::GetSection`, update that override and move the section owner when transferring it.

The node allocator uses typed pointer updates for list heads, free blocks and the current chunk. A Windows `long` cannot store an x64 address. The regression tests cover different upper halves with identical low bits and a real pool refill, return and reuse. A source fix in the SDK cannot change the compiled allocator in retail engine libraries. See [Windows 11 startup](WindowsLauncher.md).

## Porting and release checks

1. Start from a clean source checkout. Keep a copy of the working mod, its scripts and configuration. Build x64 with the matching Visual Studio tools.
2. Run the SDK checks described in the [README](../README.md). Check that `CreateGame` and `CryModuleGetMemoryInfo` are exported for the correct host. A complete legacy GameDll owns the game instance. Do not load it beside a second GameDll.
3. Rebuild local code that uses changed C++ types. A matching export table and pointer size cannot prove compatibility across compiler generations. In particular, check STL containers, memory ownership, serialization and any custom interfaces crossing a DLL boundary. Avoid transferring ownership of a CRT allocation between modules.
4. Test a Profile build in an isolated game installation. Start the dedicated server, load a map, connect a compatible client, change maps, disconnect, reconnect and shut down. Inspect logs, script callbacks and scores. Check saves and reloads where the mod uses them.
5. Keep the known working binary and scripts together for rollback. Stop the process before replacing files.

## Further refactoring

### Checking the Linux x64 platform headers

From the SDK root on x86-64 Linux, compile the header test with a C++20 compiler and a GNU/Linux C++ standard library. It checks the widths and layouts used by the public SDK, including `DWORD`, pointer-sized aliases, `FILETIME` and `LARGE_INTEGER`. Run it with both allocator configurations.

```sh
clang++ -std=c++20 -DLINUX -DLINUX64 -idirafter Code/CryEngine/CryCommon -fsyntax-only Tests/LinuxPlatformHeaders.cpp
clang++ -std=c++20 -DLINUX -DLINUX64 -DNOT_USE_CRY_MEMORY_MANAGER -idirafter Code/CryEngine/CryCommon -fsyntax-only Tests/LinuxPlatformHeaders.cpp
```

The Linux game module uses the base-game source list, position-independent x86-64 code, glibc and a C++20 compiler with `#embed` support (tested with Clang 19). The compiler embeds `Server/LevelSetup.lua` directly into the module. Install the target libcurl development package for HTTPS maps and link against libcurl. The dedicated startup path loads `CryAction.so` from the game module's directory and looks up `CreateGameFramework`.

The Windows launcher and game DLL continue to use their Visual Studio projects. A playable native Linux x64 dedicated server also needs a Linux launcher, a linked game module and matching x86-64 engine libraries.

### Linux x64 runtime and strict game link

The March 31, 2009 Linux dedicated-server package (1.1.1.6729) supplies the seven C allocator symbols from `Bin32/CrySystem.so`. Its `LinuxLauncher` executable exports the writable `fopenwrapper_basedir` pointer and `fopenwrapper_basedir_maxsize`. The original game module imports these symbols through the process-wide ELF namespace. The reference archive is `crysiswars-linux-server-03312009.tar.bz2`, SHA-256 `4533dd8ff9f194a817e054726fd76318b959669d5b727cfa30f49c0287799f52`.

For x64, build `libCryLinuxRuntime.so` once. Link every rebuilt consumer that uses these interfaces against that same library. Keep the provider beside `CryGame.so` and use a single provider for the lifetime of the engine. The x64 allocator stores the requested size in a 16-byte aligned allocation header and reports the payload plus header to the SDK counters. The i386 implementation used a four-byte prefix and pooled small allocations. The x64 implementation uses glibc for backing storage. The direct CRT allocator stays separate and its size query returns zero, as it did in the Linux release.

The runtime captures the absolute working directory on load. A final `Bin32` or `Bin64` path component, compared without case, selects its parent. Dedicated startup enters that directory before initializing the framework. The writable base storage has `PATH_MAX` capacity on Linux x64.

On a Linux x86-64 build host with MSBuild and a Linux C++ compiler, the following command builds the runtime and strictly links existing position-independent game objects. Supply an absolute response-file path containing the 207 base-game object paths and use the C++ standard library those objects were compiled against. For the Clang/libc++ configuration, install the target libc++ and libcurl development packages. Omit the `LinkGame` target to build only the runtime.

```sh
dotnet msbuild Code/CryEngine/LinuxRuntime/LinuxRuntime.proj -t:LinkGame -p:GameObjectsFile=/absolute/path/game-objects.rsp -p:GameLinkFlags=-stdlib=libc++
```

The sibling lookup is embedded in `CryGame.so` as an ELF `$ORIGIN` run path. These two libraries cover the game-module link. Starting a match also requires a native x64 launcher and compatible x64 engine components, including the framework's `CreateGameFramework` implementation.

To run the ABI checks on Linux, use the linked libraries from the same build. From the repository root in Bash:

```bash
out="$(realpath BinTemp/Linux64/Profile)"
flags=(-std=c++20 -DLINUX -DLINUX64 -DNOT_USE_CRY_MEMORY_MANAGER -idirafter Code/CryEngine/CryCommon)
clang++ "${flags[@]}" -fPIC -shared Tests/LinuxRuntime/AllocatorPeer.cpp -L"$out" -lCryLinuxRuntime -Wl,-z,defs,-rpath,'$ORIGIN' -o "$out/libAllocatorPeer.so"
clang++ "${flags[@]}" Tests/LinuxRuntime/AllocatorTests.cpp -L"$out" -lAllocatorPeer -lCryLinuxRuntime -Wl,-rpath,'$ORIGIN' -pthread -o "$out/allocator-tests"
"$out/allocator-tests"
LD_LIBRARY_PATH="$out" python3 Tests/LinuxRuntime/BaseDirectoryTests.py
```

### Multiplayer profiling

The tactical map now reuses its icon buffer. In an isolated Mesa listen game with 16 visible icons, the old buffer grew on all 854 measured updates and the new one grew on none of 851 updates after warm-up. Ordered icon identities were unchanged. Compare a fixed camera and matching polygon counts before drawing conclusions about whole-frame performance. Use a separate run for the engine profiler, whose nested timings overlap.

For renderer profiling, the retail D3D9 device is available through `IRenderer::EF_Query(EFQ_D3DDevice)`. Timestamp, frequency and disjoint queries worked on the tested Windows 11 system. The existing game device did not expose `IDirect3DDevice9On12`. The SDK provides no verified hook for choosing the underlying device when the retail renderer creates it.

### Release builds

Build release binaries from a clean checkout or run the Visual Studio **Rebuild** target for each module configuration. After an MSVC C1902 symbol-manager failure in the local build, dependency records for 164 translation units omitted their headers while their old object files remained on disk. A later incremental build linked a caller that still allocated the previous, smaller `CHUDRadar`. Rebuild the affected configuration after fixing that compiler error. Keep a snapshot of the last tested release outside the build directories.

### Next code reviews

* Add reproducible host tests for startup, save sections, map changes and shutdown before changing the engine-facing interfaces.
* Move more internal owners to RAII in small subsystems. Keep borrowed engine objects and reference-counted engine handles distinct. Check shutdown order in the game after each conversion.
* Add bounds and lifetime tests for script arguments, console variables and UI buffers. Keep network field widths and serialization order stable.
* Port one server extension at a time and record which callbacks and script bindings it needs. Maintain separate tests for source compatibility, loader entry points and full runtime behaviour.

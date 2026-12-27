# Map loading animation

The rebuilt client keeps the loading percentage tied to the level loader. The circle and dots indicate activity. They can keep moving while the percentage stays the same. No changes to a game package or individual map are required.

## Client options

Set `cl_loadingAnimation` before the next map starts. The default is **2**.

| Value | Behavior |
| --- | --- |
| 2 | Use elapsed time for the stock movie clips. Add a rotating highlight over the circle on compatible windowed clients. |
| 1 | Use elapsed time for the movie clips alone. |
| 0 | Let the original Flash progress handler position the clips. |

Use `WarsLauncher.exe -dx9 -windowed +r_Fullscreen 0` or select Direct3D 10 with `-dx10`. These settings apply to the rebuilt game module, including a mod loaded by the original game DLL. The launcher by itself cannot change the original loading code. A dedicated server has no animated screen.

## What caused the pause

The stock multiplayer movie in version 1.1.1.6729 is `Libs/UI/Menus_Loading_MP.gfx`. Its progress handler moves both child clips to specific frames and stops them. Repeating a percentage can leave the same frame on screen even after another render. The normal UI frame delta can also remain stale during synchronous loading. Finally, long asset-loading calls can block the entire thread that updates the menu.

The SDK checks that both expected timelines exist. It seeks the 60-frame circle and 24-frame dots at 30 frames per second using a monotonic clock. Frame selection depends on elapsed time, so a burst of progress callbacks cannot speed it up. The SDK limits the delta passed to the rest of the movie after a long pause. It handles a missing game type or zero asset count and bounds the percentage to the range 0 to 100.

In a window, the optional [DirectComposition animation](https://learn.microsoft.com/en-us/windows/win32/directcomp/animation) adds one small rotating highlight to the existing circle. Windows runs that animation independently between game draws. The SDK positions it using the movie hierarchy, viewport and client area. It binds only to the [game window](https://learn.microsoft.com/en-us/windows/win32/api/dcomp/nf-dcomp-idcompositiondevice-createtargetforhwnd), without opening an overlay window or moving game and Flash calls to a worker thread. Completing, aborting or leaving a load removes the visual. A resolution change recalculates its placement.

Exclusive fullscreen clients and clients without a compatible composition device use the timed Flash path. A custom movie without the expected clips keeps its existing animation. Flash alone can draw only when the engine yields. The additional highlight does not speed up asset reads, imply a successful connection or advance the percentage. Avoid inferring gameplay performance from an unfocused client.

## Reproduce the checks

1. Run the [SDK tests](../README.md). They include bursts of duplicate samples, two independent loop lengths, long gaps, progress limits and starting a new level.
2. Use a [separate offline copy](InstalledGame.md) with the rebuilt x64 client. Keep the game window in the same focus state for comparisons. Load a local Power Struggle level in modes 0, 1 and 2. Repeat in Direct3D 9 and 10, at 4:3 and 16:9.
3. Inspect the lower left of the loading panel. Check that the moving highlight follows the circle while the bar can stand still. Test cancellation, a failed level, returning to the menu and a second map. Check that no visual remains after loading. Compare the result with the timed-only fallback.

On Windows 11, instrumented local Power Struggle runs observed all sampled timed circle and dot frames matching the clock. The client submitted the extra highlight at the expected positions for 800 by 600 and 1280 by 720. An isolated component test confirmed compositor updates during a deliberate pause. Final desktop pixel capture was unavailable in the restricted environment. Visual checks on other graphics configurations are still useful.

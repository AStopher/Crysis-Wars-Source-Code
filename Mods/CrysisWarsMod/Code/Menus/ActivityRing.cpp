// This translation unit does not include the engine PCH. Only the client
// loading screen needs a compositor, and it may be unavailable.
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <d3d11.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdint>
#include <new>
#include <vector>
#include "LoadingAnimation.h"

namespace cry::loading
{
	using Microsoft::WRL::ComPtr;

	namespace
	{
		struct Library
		{
			explicit Library(const wchar_t* name)
				: handle(LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {}
			~Library() { if (handle) FreeLibrary(handle); }
			Library(const Library&) = delete;
			Library& operator=(const Library&) = delete;
			HMODULE handle;
		};

		// One small premultiplied BGRA texture. Windows rotates the highlight
		// over the stock circle even while the game is blocked on asset I/O.
		std::vector<std::uint32_t> MakeArc(int size, float radius, unsigned rgb)
		{
			std::vector<std::uint32_t> pixels(size * size);
			const float halfWidth = (std::max)(0.85f, radius / 10.0f);
			for (int y = 0; y < size; ++y)
			{
				for (int x = 0; x < size; ++x)
				{
					const float dx = x + 0.5f - size * 0.5f;
					const float dy = y + 0.5f - size * 0.5f;
					const float distance = std::abs(std::sqrt(dx * dx + dy * dy) - radius);
					const float edge = std::clamp(halfWidth + 0.5f - distance, 0.0f, 1.0f);
					if (edge == 0.0f || dy > 0.0f)
						continue;
					const float fade = std::clamp(1.0f + std::atan2(dy, dx) / 2.5f, 0.0f, 1.0f);
					const auto alpha = static_cast<unsigned>(255.0f * edge * fade);
					auto channel = [alpha, rgb](int shift) {
						return ((((rgb >> shift) & 255u) * alpha + 127u) / 255u) << shift;
					};
					pixels[y * size + x] = (alpha << 24) | channel(16) | channel(8) | channel(0);
				}
			}
			return pixels;
		}

		bool Upload(IDCompositionSurface& surface, ID3D11DeviceContext& context, int size,
			const std::vector<std::uint32_t>& pixels)
		{
			POINT offset{};
			ComPtr<IDXGISurface> bitmap;
			if (FAILED(surface.BeginDraw(nullptr, IID_PPV_ARGS(&bitmap), &offset)))
				return false;
			ComPtr<ID3D11Texture2D> texture;
			const bool valid = SUCCEEDED(bitmap.As(&texture)) && offset.x >= 0 && offset.y >= 0;
			if (valid)
			{
				const auto x = static_cast<UINT>(offset.x), y = static_cast<UINT>(offset.y);
				const D3D11_BOX rect{x, y, 0, x + size, y + size, 1};
				context.UpdateSubresource(texture.Get(), 0, &rect, pixels.data(), size * 4, 0);
				context.Flush();
			}
			texture.Reset();
			bitmap.Reset();
			return SUCCEEDED(surface.EndDraw()) && valid;
		}
	}

	struct ActivityRing::Layer
	{
		Library graphics{L"d3d11.dll"};
		Library composition{L"dcomp.dll"};
		ComPtr<IDCompositionDevice> device;
		ComPtr<IDCompositionTarget> target;

		bool Attach(HWND window, float x, float y, float radius, unsigned rgb)
		{
			if (!graphics.handle || !composition.handle)
				return false;
			const auto createGraphics = reinterpret_cast<decltype(&D3D11CreateDevice)>(
				GetProcAddress(graphics.handle, "D3D11CreateDevice"));
			const auto createComposition = reinterpret_cast<decltype(&DCompositionCreateDevice)>(
				GetProcAddress(composition.handle, "DCompositionCreateDevice"));
			if (!createGraphics || !createComposition)
				return false;

			ComPtr<ID3D11Device> gpu;
			ComPtr<ID3D11DeviceContext> context;
			ComPtr<IDXGIDevice> dxgi;
			if (FAILED(createGraphics(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
					nullptr, 0, D3D11_SDK_VERSION, &gpu, nullptr, &context))
				|| FAILED(gpu.As(&dxgi))
				|| FAILED(createComposition(dxgi.Get(), IID_PPV_ARGS(&device)))
				|| FAILED(device->CreateTargetForHwnd(window, FALSE, &target)))
				return false;

			const int half = static_cast<int>(std::ceil(radius * 1.2f)) + 2;
			const int size = 2 * half;
			ComPtr<IDCompositionSurface> surface;
			ComPtr<IDCompositionVisual> visual;
			ComPtr<IDCompositionRotateTransform> rotation;
			ComPtr<IDCompositionAnimation> angle;
			// One rotation per two seconds, matching the 60-frame, 30 fps movie.
			return SUCCEEDED(device->CreateSurface(size, size, DXGI_FORMAT_B8G8R8A8_UNORM,
					DXGI_ALPHA_MODE_PREMULTIPLIED, &surface))
				&& Upload(*surface.Get(), *context.Get(), size, MakeArc(size, radius, rgb))
				&& SUCCEEDED(device->CreateVisual(&visual))
				&& SUCCEEDED(device->CreateRotateTransform(&rotation))
				&& SUCCEEDED(device->CreateAnimation(&angle))
				&& SUCCEEDED(angle->AddCubic(0.0, 0.0f, 180.0f, 0.0f, 0.0f))
				&& SUCCEEDED(angle->AddRepeat(2.0, 2.0))
				&& SUCCEEDED(rotation->SetCenterX(static_cast<float>(half)))
				&& SUCCEEDED(rotation->SetCenterY(static_cast<float>(half)))
				&& SUCCEEDED(rotation->SetAngle(angle.Get()))
				&& SUCCEEDED(visual->SetContent(surface.Get()))
				&& SUCCEEDED(visual->SetTransform(rotation.Get()))
				&& SUCCEEDED(visual->SetOffsetX(x - half))
				&& SUCCEEDED(visual->SetOffsetY(y - half))
				&& SUCCEEDED(target->SetRoot(visual.Get()))
				&& SUCCEEDED(device->Commit());
		}

		~Layer()
		{
			if (target)
			{
				target->SetRoot(nullptr);
				device->Commit();
			}
		}
	};

	ActivityRing::ActivityRing() = default;
	ActivityRing::~ActivityRing() = default;

	bool ActivityRing::Start(void* window, Placement placement, unsigned rgb)
	{
		Stop();
		const auto hwnd = static_cast<HWND>(window);
		RECT client{};
		if (!hwnd || placement.width <= 0 || placement.height <= 0 || !GetClientRect(hwnd, &client)
			|| client.right <= 0 || client.bottom <= 0)
			return false;
		const float sx = static_cast<float>(client.right) / placement.width;
		const float sy = static_cast<float>(client.bottom) / placement.height;
		const float x = placement.x * sx, y = placement.y * sy, radius = placement.radius * sy;
		if (!(radius >= 4 && radius <= 128 && x >= radius && y >= radius
			&& x <= client.right - radius && y <= client.bottom - radius))
			return false;
		try
		{
			auto next = std::make_unique<Layer>();
			if (!next->Attach(hwnd, x, y, radius, rgb))
				return false;
			m_layer = std::move(next);
			return true;
		}
		catch (const std::bad_alloc&)
		{
			// Keep loading with the existing movie when address space is tight.
			return false;
		}
	}

	void ActivityRing::Stop()
	{
		m_layer.reset();
	}
}
#else
#include "LoadingAnimation.h"

namespace cry::loading
{
	// The Flash movie supplies its own animation when DirectComposition is unavailable.
	struct ActivityRing::Layer {};
	ActivityRing::ActivityRing() = default;
	ActivityRing::~ActivityRing() = default;
	bool ActivityRing::Start(void*, Placement, unsigned) { return false; }
	void ActivityRing::Stop() {}
}
#endif

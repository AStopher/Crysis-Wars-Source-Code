#pragma once

#include <charconv>
#include <chrono>
#include <cstdint>
#include <string_view>

namespace cry::desktop
{
    struct DisplayMode
    {
        int width, height;
        bool fullscreen;
        bool operator==(const DisplayMode&) const = default;
        constexpr bool Valid() const { return width > 0 && height > 0 && width <= 16384 && height <= 16384; }
    };

    inline bool ParseSize(std::string_view text, int& width, int& height)
    {
        const auto end = text.data() + text.size();
        DisplayMode value{};
        const auto w = std::from_chars(text.data(), end, value.width);
        if (w.ec != std::errc{} || w.ptr == end || (*w.ptr != 'x' && *w.ptr != 'X')) return false;
        const auto h = std::from_chars(w.ptr + 1, end, value.height);
        if (h.ec != std::errc{} || h.ptr != end || !value.Valid()) return false;
        width = value.width;
        height = value.height;
        return true;
    }

    // One transition per physical Alt+Enter, even if Windows repeats the key.
    constexpr bool ToggleRequested(std::uintptr_t flags)
    {
        return (flags & (3u << 29)) == (1u << 29);
    }

    // TranslateMessage delivers UTF-16 units. Editing keys already come through
    // CryInput, so forwarding control characters here would delete/submit twice.
    struct TextInput
    {
        unsigned high = 0;
        constexpr unsigned Read(unsigned unit)
        {
            const unsigned first = high;
            high = 0;
            if (unit >= 0xd800 && unit <= 0xdbff)
            {
                high = unit;
                return 0;
            }
            if (unit >= 0xdc00 && unit <= 0xdfff)
                return first ? 0x10000 + ((first - 0xd800) << 10) + unit - 0xdc00 : 0;
            if (unit < 32 || (unit >= 127 && unit <= 159) || unit > 0x10ffff) return 0;
            return unit;
        }
    };

    // WM_CHAR represents text, not a physical key. Send it to exactly one UI
    // owner without relying on an engine accepting eKI_Unknown in its key queue.
    template<class Input, class Menu, class Event>
    void DispatchText(Input& input, Menu* menu, const Event& event)
    {
        if (auto* listener = input.GetExclusiveListener())
            listener->OnInputEventUI(event);
        else if (menu && menu->IsActive())
            menu->OnInputEventUI(event);
        else
            input.PostInputEvent(event);
    }

    // Menu animation uses presentation time. A suspended engine can report
    // many inflated UI deltas after a single focus loss.
    class MenuClock
    {
    public:
        using Clock = std::chrono::steady_clock;
        void Focus(bool active)
        {
            if (m_active != active) m_started = false;
            m_active = active;
        }

        float Sample(Clock::time_point now)
        {
            const auto seconds = std::chrono::duration<float>(now - m_last).count();
            m_last = now;
            const bool advance = m_started && m_active;
            m_started = m_active;
            if (!advance || seconds <= 0.0f || seconds > 0.25f) return 0.0f;
            return seconds < 0.05f ? seconds : 0.05f;
        }
    private:
        Clock::time_point m_last{};
        bool m_active = true, m_started = false;
    };
}

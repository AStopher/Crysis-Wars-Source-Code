#pragma once

#include <cstddef>
#include <string_view>

namespace fairplay::limits
{
// These are decoded fields in SDK messages. CryNetwork owns the transport
// and sees the raw packet before any game-side serializer runs.
constexpr std::size_t MaxPayload = 65535;
constexpr std::size_t MaxChat = 256;
constexpr std::size_t MaxNameRequest = 64;
constexpr std::size_t MaxTextField = 2048;
constexpr unsigned MaxTextParams = 4;

constexpr bool Fits(std::size_t used, std::size_t bytes)
{
    return used <= MaxPayload && bytes <= MaxPayload - used;
}

constexpr bool Plain(std::string_view text, std::size_t limit)
{
    if (text.empty() || text.size() > limit || !Fits(0, text.size())) return false;
    for (unsigned char c : text)
        if (c < 32 || c == 127) return false;
    return true;
}

constexpr bool ValidTextCount(unsigned count) { return count <= MaxTextParams; }
constexpr bool ValidRadio(int index, int count) { return index >= 0 && index < count; }
}

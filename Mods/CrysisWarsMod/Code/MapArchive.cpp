#include "HttpsMap.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <set>
#include <vector>

namespace cry::downloads
{
    namespace
    {
        using Offset = std::uint64_t;

        std::uint16_t U16(const char* p)
        {
            return static_cast<unsigned char>(p[0]) | (static_cast<unsigned char>(p[1]) << 8);
        }

        std::uint32_t U32(const char* p)
        {
            return U16(p) | (static_cast<std::uint32_t>(U16(p + 2)) << 16);
        }

        bool ReadAt(std::istream& source, Offset pos, char* target, size_t bytes)
        {
            source.seekg(static_cast<std::streamoff>(pos));
            return !!source.read(target, static_cast<std::streamsize>(bytes));
        }

        std::string Normalize(std::string_view path)
        {
            std::string result(path);
            for (auto& c : result)
            {
                if (c == '\\') c = '/';
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            }
            return result;
        }

        bool SafeComponent(std::string_view part)
        {
            if (part.empty() || part.ends_with('.') || part.ends_with(' ') ||
                part.find_first_of(":<>\"|?*") != std::string_view::npos)
                return false;
            for (unsigned char c : part)
                if (c < 32 || c > 126) return false;

            auto stem = part.substr(0, part.find('.'));
            while (stem.ends_with(' ')) stem.remove_suffix(1);
            if (stem == "aux" || stem == "nul" || stem == "con" || stem == "prn" ||
                stem == "conin$" || stem == "conout$")
                return false;
            return !(stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) &&
                     stem[3] >= '0' && stem[3] <= '9');
        }

        // ExtractPack preserves paths relative to the ZIP directory. Permit one
        // multiplayer level and its parent directories, never arbitrary destinations.
        bool CheckName(std::string_view name, const std::string& expected,
                       std::string& root, bool& levelPak)
        {
            const bool directory = name.ends_with('/');
            if (directory) name.remove_suffix(1);
            std::vector<std::string_view> parts;
            for (;;)
            {
                const auto slash = name.find('/');
                const auto part = name.substr(0, slash);
                if (!SafeComponent(part)) return false;
                parts.push_back(part);
                if (slash == std::string_view::npos) break;
                name.remove_prefix(slash + 1);
            }
            if (parts[0] != "multiplayer") return false;
            if (parts.size() == 1) return directory;
            if (parts[1] != "ia" && parts[1] != "tia" && parts[1] != "ps") return false;
            if (parts.size() == 2) return directory;

            const auto key = "multiplayer/" + std::string(parts[1]) + "/" + std::string(parts[2]);
            if ((!root.empty() && key != root) ||
                (expected != key && expected != parts[2])) return false;
            root = key;
            if (parts.size() == 3) return directory;
            if (!directory && parts.size() == 4 && parts.back() == "level.pak") levelPak = true;
            if (!directory)
            {
                for (const char* suffix : {".exe", ".dll", ".bat", ".cmd", ".com", ".lnk", ".ps1", ".vbs",
                                          ".js", ".scr", ".msi", ".reg", ".url", ".hta", ".sys"})
                    if (parts.back().ends_with(suffix)) return false;
            }
            return true;
        }

        bool CheckExtras(std::istream& input, Offset start, unsigned bytes)
        {
            std::array<char, 4> header{};
            while (bytes)
            {
                if (bytes < 4 || !ReadAt(input, start, header.data(), header.size())) return false;
                const auto id = U16(header.data());
                const unsigned length = 4u + U16(header.data() + 2);
                // Reject ZIP64 and alternate Unicode paths. Extraction must use
                // the same unambiguous name that was checked here.
                if (id == 1 || id == 0x7075 || length > bytes) return false;
                start += length;
                bytes -= length;
            }
            return true;
        }
    }

    bool ValidReconnect(std::string_view host, std::string_view port) noexcept
    {
        if (host.empty() || host.size() > 253 || port.empty() || port.size() > 5) return false;
        for (const char c : host)
        {
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                  (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '_'))
                return false;
        }
        unsigned value = 0;
        const auto end = port.data() + port.size();
        const auto parsed = std::from_chars(port.data(), end, value);
        return parsed.ec == std::errc{} && parsed.ptr == end && value > 0 && value <= 65535;
    }

    bool CheckArchive(std::istream& input, std::string_view expectedLevel)
    {
        auto expected = Normalize(expectedLevel);
        if (expected.starts_with("game/levels/")) expected.erase(0, 12);
        else if (expected.starts_with("levels/")) expected.erase(0, 7);
        if (expected.ends_with('/')) expected.pop_back();
        if (expected.empty()) return false;

        input.seekg(0, std::ios::end);
        const auto end = static_cast<std::streamoff>(input.tellg());
        if (end < 22 || static_cast<Offset>(end) > MaxArchiveBytes) return false;
        // ZIP end record and its optional comment.
        std::string tail(static_cast<size_t>(std::min<std::streamoff>(end, 65535 + 22)), 0);
        const auto start = static_cast<Offset>(end) - tail.size();
        if (!ReadAt(input, start, tail.data(), tail.size())) return false;
        const auto pos = tail.rfind("PK\x05\x06");
        if (pos == std::string::npos || pos + 22 > tail.size()) return false;
        const auto* eof = tail.data() + pos;
        const unsigned count = U16(eof + 10);
        const Offset directory = U32(eof + 16);
        const Offset finish = start + pos;
        if (U32(eof + 4) != 0 || U16(eof + 8) != count || !count || count > 30000 ||
            directory + U32(eof + 12) != finish || pos + 22 + U16(eof + 20) != tail.size())
            return false;

        std::string root;
        std::set<std::string> names;
        bool levelPak = false;
        Offset expanded = 0, cursor = directory;
        std::vector<std::pair<Offset, Offset>> ranges;
        for (unsigned i = 0; i < count; ++i)
        {
            std::array<char, 46> central{};
            auto* c = central.data();
            if (cursor + central.size() > finish || !ReadAt(input, cursor, c, central.size()) ||
                U32(c) != 0x02014b50) return false;
            const unsigned flags = U16(c + 8), method = U16(c + 10);
            const unsigned length = U16(c + 28), extra = U16(c + 30);
            const Offset local = U32(c + 42);
            const Offset compressed = U32(c + 20), size = U32(c + 24);
            const auto attributes = U32(c + 38);
            const auto type = (attributes >> 16) & 0170000;
            cursor += central.size();
            if (!length || length > 255 || cursor + length + extra + U16(c + 32) > finish ||
                (flags & ~0x080eu) || (method != 0 && method != 8) || U16(c + 34) ||
                (method == 0 && compressed != size) || (attributes & 0x400) ||
                (type != 0 && type != 0100000 && type != 0040000) ||
                (expanded += size) > 2 * MaxArchiveBytes)
                return false;
            std::string raw(length, 0);
            if (!ReadAt(input, cursor, raw.data(), length) ||
                !CheckExtras(input, cursor + length, extra)) return false;
            cursor += length + extra + U16(c + 32);
            auto name = Normalize(raw);
            if (!CheckName(name, expected, root, levelPak)) return false;
            if (name.ends_with('/'))
            {
                if (size != 0) return false;
                name.pop_back();
            }
            else if (name.ends_with("/level.pak") && !size) return false;
            if (!names.insert(name).second) return false;

            std::array<char, 30> localHeader{};
            const auto* h = localHeader.data();
            if (local + localHeader.size() > directory ||
                !ReadAt(input, local, localHeader.data(), localHeader.size()) ||
                U32(h) != 0x04034b50 || U16(h + 6) != flags || U16(h + 8) != method ||
                U16(h + 26) != length) return false;
            if (!(flags & 8) && (U32(h + 14) != U32(c + 16) || U32(h + 18) != compressed ||
                                 U32(h + 22) != size)) return false;
            const Offset localName = local + localHeader.size();
            const Offset dataEnd = localName + length + U16(h + 28) + compressed;
            std::string localRaw(length, 0);
            if (dataEnd > directory || !ReadAt(input, localName, localRaw.data(), length) ||
                raw != localRaw || !CheckExtras(input, localName + length, U16(h + 28))) return false;
            ranges.emplace_back(local, dataEnd);
        }
        std::sort(ranges.begin(), ranges.end());
        Offset previous = 0;
        for (const auto& [begin, stop] : ranges)
        {
            if (begin < previous) return false;
            previous = stop;
        }
        return levelPak && cursor == finish && ranges.front().first == 0;
    }
}

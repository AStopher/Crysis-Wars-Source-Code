#include "../Mods/CrysisWarsMod/Code/HttpsMap.h"
#include "../Mods/CrysisWarsMod/Code/MapPack.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace
{
    using namespace cry::downloads;

    void Check(bool ok, int line)
    {
        if (!ok)
        {
            std::fprintf(stderr, "Map download check failed at line %d\n", line);
            throw std::runtime_error("Map download check failed");
        }
    }
#define REQUIRE(test) Check(!!(test), __LINE__)

    // One stored file. Only the ZIP directory and local header are inspected here.
    std::string Example(const std::string& name)
    {
        std::string bytes;
        auto word = [&](unsigned value)
        {
            bytes += static_cast<char>(value);
            bytes += static_cast<char>(value >> 8);
        };
        auto number = [&](unsigned value) { word(value); word(value >> 16); };
        auto common = [&]
        {
            word(20); word(0); word(0); number(0);
            number(0x8cdc1683); number(1); number(1);
            word(static_cast<unsigned>(name.size())); word(0);
        };
        number(0x04034b50); common(); bytes += name; bytes += 'x';
        const auto central = static_cast<unsigned>(bytes.size());
        number(0x02014b50); word(20); common();
        word(0); word(0); word(0); number(0); number(0); bytes += name;
        const auto length = static_cast<unsigned>(bytes.size()) - central;
        number(0x06054b50); number(0); word(1); word(1); number(length); number(central); word(0);
        return bytes;
    }

    bool Inspect(const std::string& data, std::string_view map = "multiplayer/ps/island")
    {
        std::istringstream stream(data);
        return CheckArchive(stream, map);
    }

    void CheckMapPack()
    {
        struct Pak
        {
            enum { FLAGS_PATH_REAL = 1 << 16, g_nMaxPath = 2048 };
            std::string archive = "C:/fixture/Levels/map-1-1.zip", calls;
            bool opened = true, closed = true, throws = false;
            int result = 1;
            bool OpenPack(const char* binding, const char* name, unsigned flags)
            {
                REQUIRE(archive == name && binding == archive + '/' && flags == FLAGS_PATH_REAL);
                calls += 'O';
                return opened;
            }
            int ExtractPack(const char* name)
            {
                REQUIRE(archive == name);
                calls += 'E';
                if (throws) throw std::runtime_error("fixture");
                return result;
            }
            bool ClosePack(const char* name, unsigned flags)
            {
                REQUIRE(archive == name && flags == FLAGS_PATH_REAL);
                calls += 'C';
                return closed;
            }
        } pak;
        auto run = [&] { pak.calls.clear(); return ExtractHttpsMap(pak, pak.archive.c_str()); };
        REQUIRE(run() == 1 && pak.calls == "OEC");
        pak.result = ENOSPC;
        REQUIRE(run() == ENOSPC && pak.calls == "OEC");
        pak.throws = true;
        REQUIRE(run() == 0 && pak.calls == "OEC");
        pak.throws = false;
        pak.result = 1;
        pak.closed = false;
        REQUIRE(run() == 0 && pak.calls == "OEC");
        pak.opened = false;
        REQUIRE(run() == 0 && pak.calls == "O");
        pak.archive.assign(Pak::g_nMaxPath, 'a');
        REQUIRE(run() == 0 && pak.calls.empty());
        REQUIRE(ExtractHttpsMap(pak, nullptr) == 0 && pak.calls.empty());
    }

    Result Await(HttpsMap& download)
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::minutes(5);
        while (download.Status() == Result::running)
        {
            REQUIRE(std::chrono::steady_clock::now() < end);
            REQUIRE(download.Progress() >= 0.0f && download.Progress() <= 1.0f);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return download.Status();
    }

    void CheckHandoff()
    {
        MapDownloadTarget target{"https://example.test/island.zip", "multiplayer/ps/island",
                                 "127.0.0.1", "64087", 0x123456789abcdef0ULL};
        REQUIRE(target.Matches(target.url, target.level, target.host, target.port, target.checksum));
        REQUIRE(!target.Matches(target.url, target.level, target.host, target.port, target.checksum + 1));
        REQUIRE(!target.Matches(target.url, target.level, target.host, "64088", target.checksum));
        REQUIRE(!target.Matches(target.url, target.level, "localhost", target.port, target.checksum));
        REQUIRE(!target.Matches(target.url, "another", target.host, target.port, target.checksum));
        REQUIRE(!target.Matches("https://example.test/other.zip", target.level, target.host, target.port, target.checksum));

        struct Level { std::uint64_t contents; };
        struct Catalogue
        {
            Level* installed;
            std::string name;
            bool current = true, replaceDuringRescan = false, replaceDuringLookup = false, replaceDuringChecksum = false;
            unsigned scans = 0, lookups = 0, calculations = 0;
            void Rescan(int) { ++scans; if (replaceDuringRescan) current = false; }
            Level* GetLevelInfo(const char* key)
            {
                ++lookups;
                if (replaceDuringLookup) current = false;
                return name == key ? installed : nullptr;
            }
            std::uint64_t CalcLevelChecksum(const char* key)
            {
                ++calculations;
                REQUIRE(installed && name == key);
                if (replaceDuringChecksum) current = false;
                return installed->contents;
            }
        };
        Level level{target.checksum};
        Catalogue levels{&level, target.level};
        const auto current = [&] { return levels.current; };
        const auto check = [&] { return VerifyInstalledMap(&levels, target, current); };
        REQUIRE(VerifyInstalledMap(static_cast<Catalogue*>(nullptr), target, current) == MapInstallStatus::unavailable);
        REQUIRE(check() == MapInstallStatus::ready);
        REQUIRE(levels.scans == 1 && levels.lookups == 1 && levels.calculations == 1);
        level.contents = 0;
        REQUIRE(check() == MapInstallStatus::unavailable);
        level.contents = target.checksum + 1;
        REQUIRE(check() == MapInstallStatus::unavailable);
        const auto calculations = levels.calculations;
        target.checksum = 0;
        REQUIRE(check() == MapInstallStatus::ready);
        target.checksum = level.contents;
        levels.installed = nullptr;
        REQUIRE(check() == MapInstallStatus::unavailable);
        REQUIRE(levels.calculations == calculations);
        levels.installed = &level;
        levels.replaceDuringRescan = true;
        const auto scans = levels.scans, lookups = levels.lookups;
        REQUIRE(check() == MapInstallStatus::superseded);
        REQUIRE(check() == MapInstallStatus::superseded);
        REQUIRE(levels.scans == scans + 1 && levels.lookups == lookups);
        levels.current = true;
        levels.replaceDuringRescan = false;
        levels.replaceDuringLookup = true;
        REQUIRE(check() == MapInstallStatus::superseded);
        REQUIRE(levels.calculations == calculations);
        levels.current = true;
        levels.replaceDuringLookup = false;
        levels.replaceDuringChecksum = true;
        REQUIRE(check() == MapInstallStatus::superseded);
        REQUIRE(levels.calculations == calculations + 1);
    }

    void CheckOffline()
    {
        REQUIRE(Protocol("Https://example.org/test.zip") == Scheme::https);
        REQUIRE(Protocol("HTTP://example.org/map.zip") == Scheme::http);
        REQUIRE(Protocol("ftp://example.org/map.zip") == Scheme::invalid);
        REQUIRE(DisplayOrigin("https://example.org:444/a%20map.zip?x=1") == "https://example.org:444");
        for (auto bad : {"file://local/test", "https:///missing", "https://u:p@example.org/map.zip",
                         "https://example.org/a\nb", "https://example.org/a#b", "https://example.org\\map.zip"})
            REQUIRE(DisplayOrigin(bad).empty());
        REQUIRE(ValidReconnect("server.example.org", "64087"));
        REQUIRE(ValidReconnect("192.0.2.1", "65535"));
        REQUIRE(!ValidReconnect("server\nother", "64087"));
        REQUIRE(!ValidReconnect("server", "80 extra"));
        REQUIRE(!ValidReconnect("server", "0"));
        REQUIRE(!ValidReconnect("server", "65536"));

        const auto sample = Example("Multiplayer/PS/Island/level.pak");
        REQUIRE(Inspect(sample));
        REQUIRE(Inspect(sample, "island"));
        REQUIRE(Inspect(Example("multiplayer/tia/island/level.pak"), "multiplayer/tia/island"));
        REQUIRE(Inspect(sample, "Game\\Levels\\multiplayer\\ps\\ISLAND"));
        REQUIRE(!Inspect(sample, "multiplayer/ia/island"));
        REQUIRE(!Inspect(sample, "another"));
        REQUIRE(!Inspect(sample.substr(0, sample.size() - 1)));
        REQUIRE(!Inspect("<html>Not a map</html>"));
        for (auto bad : {"multiplayer/ps/island/../../level.pak", "/multiplayer/ps/island/level.pak",
                         "multiplayer/ps/island/other.xml", "multiplayer/ps/island:stream/level.pak",
                         "multiplayer/ps/con/level.pak", "multiplayer/ps/island./level.pak"})
            REQUIRE(!Inspect(Example(bad)));
        auto modified = sample;
        modified[30] = 'x'; // local and central filenames disagree
        REQUIRE(!Inspect(modified));
        modified = sample;
        modified[6] = 1; // encryption is unsupported
        REQUIRE(!Inspect(modified));

        HttpsMap rejected("http://example.invalid/file", ".", "island");
        REQUIRE(Await(rejected) == Result::invalidUrl && !rejected.Path());
        HttpsMap cancelled("invalid", ".", "island");
        cancelled.Cancel();
        const auto stopped = Await(cancelled);
        REQUIRE(stopped == Result::cancelled || stopped == Result::invalidUrl);
        REQUIRE(!cancelled.Path());
    }

    void CompareFiles(const char* downloaded, const char* expected)
    {
        std::ifstream a(downloaded, std::ios::binary), b(expected, std::ios::binary);
        REQUIRE(a && b);
        std::array<char, 32768> x, y;
        do
        {
            a.read(x.data(), x.size());
            b.read(y.data(), y.size());
            REQUIRE(a.gcount() == b.gcount());
            REQUIRE(std::equal(x.data(), x.data() + a.gcount(), y.data()));
        }
        while (a && b);
        REQUIRE(a.eof() && b.eof());
    }
}

void TestMapDownloads(int argc, char** argv)
{
    CheckMapPack();
    CheckOffline();
    CheckHandoff();
    if (argc == 1) return;
    if (argc == 3 && std::string_view(argv[1]) == "--reject-certificate")
    {
        REQUIRE(ValidReconnect("127.0.0.1", argv[2]));
        const auto url = std::string("https://127.0.0.1:") + argv[2] + "/island.zip";
        HttpsMap job(url, std::filesystem::temp_directory_path().string(), "island");
        const auto result = Await(job);
        if (result != Result::encryption)
            std::fprintf(stderr, "Expected TLS failure, received status %d\n", static_cast<int>(result));
        REQUIRE(result == Result::encryption && !job.Path());
        return;
    }
    REQUIRE(argc == 4);
    const std::string_view mode = argv[1];
    if (mode == "--cancel-pending")
    {
        REQUIRE(ValidReconnect("127.0.0.1", argv[2]));
        const std::filesystem::path folder(argv[3]);
        HttpsMap job(std::string("https://127.0.0.1:") + argv[2] + "/island.zip",
                     folder.string(), "island", 0, 3);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        while (!std::filesystem::exists(folder / "connected"))
        {
            REQUIRE(std::chrono::steady_clock::now() < deadline && job.Status() == Result::running);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        job.Cancel();
        job.Cancel();
        HttpsMap replacement("invalid", folder.string(), "other");
        REQUIRE(Await(replacement) == Result::invalidUrl);
        REQUIRE(std::ofstream(folder / "cancelled").put('1').good());
        REQUIRE(Await(job) == Result::cancelled);
        REQUIRE(!job.Path() && !replacement.Path());
        return;
    }
    REQUIRE(mode == "--archive" || mode == "--https-map");
    std::ifstream file(argv[2], std::ios::binary);
    REQUIRE(file && CheckArchive(file, argv[3]));
    if (mode == "--archive") return;

    // The optional smoke test makes one GET. No extraction or engine startup.
    char* raw = nullptr;
    size_t size = 0;
    REQUIRE(_dupenv_s(&raw, &size, "CRYSIS_TEST_MAP_URL") == 0 && raw);
    const std::string url(raw);
    std::free(raw);
    const auto folder = std::filesystem::temp_directory_path().string();
    std::string path;
    {
        HttpsMap job(url, folder, argv[3]);
        const auto result = Await(job);
        if (result != Result::complete)
            std::fprintf(stderr, "HTTPS transfer status %d\n", static_cast<int>(result));
        REQUIRE(result == Result::complete && job.Progress() == 1.0f && job.Path());
        path = job.Path();
        CompareFiles(path.c_str(), argv[2]);
    }
    REQUIRE(!std::filesystem::exists(path));
    std::puts("HTTPS download matched the reference archive. Temporary file removed.");
}

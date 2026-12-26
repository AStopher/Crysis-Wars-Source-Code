#include "../Mods/CrysisWarsMod/Code/HttpsMap.h"

#include <algorithm>
#include <array>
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
    CheckOffline();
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

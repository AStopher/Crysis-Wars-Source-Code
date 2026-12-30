#pragma once

#include <atomic>
#include <cstdint>
#include <istream>
#include <string>
#include <string_view>
#include <thread>

namespace cry::downloads
{
    constexpr std::uint64_t MaxArchiveBytes = 1024ull * 1024 * 1024;

    enum class Scheme { invalid, http, https };
    enum class Result
    {
        running, complete, cancelled, invalidUrl, lookup, connection, encryption,
        response, rejected, unauthorized, forbidden, missing, server, write, diskFull,
        incomplete, tooLarge, invalidArchive, memory
    };

    Scheme Protocol(std::string_view url) noexcept;
    std::string DisplayOrigin(std::string_view url);
    bool CheckArchive(std::istream& input, std::string_view expectedLevel);
    bool ValidReconnect(std::string_view host, std::string_view port) noexcept;

    // Consent belongs to one advertised map revision on one server.
    struct MapDownloadTarget
    {
        std::string url, level, host, port;
        std::uint64_t checksum{};

        bool Matches(std::string_view currentUrl, std::string_view currentLevel,
                     std::string_view currentHost, std::string_view currentPort,
                     std::uint64_t currentChecksum) const noexcept
        {
            return url == currentUrl && level == currentLevel && host == currentHost &&
                   port == currentPort && checksum == currentChecksum;
        }
    };

    enum class MapInstallStatus { ready, superseded, unavailable };

    // A rescan may dispatch engine callbacks that replace or abandon the offer.
    // The caller owns target until both the rescan and checksum lookup return.
    template<class Levels, class CurrentRequest>
    MapInstallStatus VerifyInstalledMap(Levels* levels, const MapDownloadTarget& target,
                                       CurrentRequest current)
    {
        if (!current()) return MapInstallStatus::superseded;
        if (!levels) return MapInstallStatus::unavailable;
        levels->Rescan(0);
        if (!current()) return MapInstallStatus::superseded;
        const bool installed = levels->GetLevelInfo(target.level.c_str()) != nullptr;
        if (!current()) return MapInstallStatus::superseded;
        if (!installed) return MapInstallStatus::unavailable;
        if (!target.checksum) return MapInstallStatus::ready;
        // A retail rescan leaves the level-info checksum cache empty.
        const auto checksum = levels->CalcLevelChecksum(target.level.c_str());
        if (!current()) return MapInstallStatus::superseded;
        return checksum == target.checksum ? MapInstallStatus::ready : MapInstallStatus::unavailable;
    }

    // The worker owns the file until completion. No game or script calls are made
    // off the main thread. The file remains available during the listener callback.
    class HttpsMap final
    {
    public:
        HttpsMap(std::string url, std::string folder, std::string level,
                 int expectedSize = 0, int attempts = 1);
        ~HttpsMap();
        HttpsMap(const HttpsMap&) = delete;
        HttpsMap& operator=(const HttpsMap&) = delete;

        void Cancel() noexcept;
        Result Status() const noexcept { return result.load(); }
        float Progress() const noexcept { return progress.load(); }
        const char* Path() const noexcept { return Status() == Result::complete ? path.c_str() : nullptr; }

    private:
        Result Fetch(std::stop_token stop, const std::string& url, const std::string& folder,
                     const std::string& level, int expectedSize);
        void Discard() noexcept;

        std::atomic<Result> result{Result::running};
        std::atomic<float> progress{0.0f};
        std::string path;
        std::jthread worker;
    };
}

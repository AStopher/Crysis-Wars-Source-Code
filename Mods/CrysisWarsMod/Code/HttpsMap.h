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

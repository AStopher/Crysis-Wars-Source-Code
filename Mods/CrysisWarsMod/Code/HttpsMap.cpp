#include "HttpsMap.h"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <winhttp.h>
#else
#include <curl/curl.h>
#include <cerrno>
#include <fcntl.h>
#include <cstdlib>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <memory>
#include <utility>

namespace cry::downloads
{
    namespace
    {
        bool StartsWith(std::string_view url, std::string_view prefix) noexcept
        {
            if (url.size() < prefix.size()) return false;
            for (size_t i = 0; i < prefix.size(); ++i)
            {
                char ch = url[i];
                if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
                if (ch != prefix[i]) return false;
            }
            return true;
        }

        bool ValidUrlText(std::string_view url) noexcept
        {
            if (url.empty() || url.size() > 8192 || url.find_first_of("\\#<>\"") != url.npos)
                return false;
            for (unsigned char ch : url)
                if (ch < 33 || ch > 126) return false; // Use percent-encoded UTF-8.
            return true;
        }

#ifdef _WIN32
        using Http = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
        using File = std::unique_ptr<void, decltype(&CloseHandle)>;

        struct ParsedUrl
        {
            std::wstring host, resource;
            INTERNET_PORT port{};
        };

        bool Parse(std::string_view url, ParsedUrl& parsed)
        {
            if (!ValidUrlText(url)) return false;
            std::wstring wide(url.begin(), url.end());
            URL_COMPONENTS parts{};
            parts.dwStructSize = sizeof(parts);
            parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
            if (!WinHttpCrackUrl(wide.c_str(), static_cast<DWORD>(wide.size()), ICU_REJECT_USERPWD, &parts) ||
                !parts.dwHostNameLength || !parts.nPort || !parts.dwUrlPathLength ||
                parts.lpszUrlPath[0] != L'/' ||
                (parts.nScheme != INTERNET_SCHEME_HTTPS && parts.nScheme != INTERNET_SCHEME_HTTP))
                return false;
            parsed.host.assign(parts.lpszHostName, parts.dwHostNameLength);
            parsed.port = parts.nPort;
            parsed.resource.assign(parts.lpszUrlPath, parts.dwUrlPathLength);
            if (parts.dwExtraInfoLength)
                parsed.resource.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
            return true;
        }

        Result NetworkError()
        {
            switch (GetLastError())
            {
            case ERROR_WINHTTP_NAME_NOT_RESOLVED: return Result::lookup;
            case ERROR_WINHTTP_INVALID_URL:
            case ERROR_WINHTTP_UNRECOGNIZED_SCHEME: return Result::invalidUrl;
            case ERROR_WINHTTP_REDIRECT_FAILED: return Result::rejected;
            case ERROR_WINHTTP_OPERATION_CANCELLED: return Result::cancelled;
            case ERROR_WINHTTP_SECURE_FAILURE:
            case ERROR_WINHTTP_SECURE_CERT_CN_INVALID:
            case ERROR_WINHTTP_SECURE_CERT_DATE_INVALID:
            case ERROR_WINHTTP_SECURE_INVALID_CA:
            case ERROR_WINHTTP_SECURE_CHANNEL_ERROR:
            case ERROR_WINHTTP_SECURE_CERT_REVOKED: return Result::encryption;
            default: return Result::connection;
            }
        }

        Result FileError()
        {
            const auto error = GetLastError();
            return error == ERROR_DISK_FULL || error == ERROR_HANDLE_DISK_FULL ? Result::diskFull : Result::write;
        }

        bool Option(HINTERNET handle, DWORD option, DWORD value)
        {
            return !!WinHttpSetOption(handle, option, &value, sizeof(value));
        }

        bool ValidUrl(std::string_view url)
        {
            ParsedUrl parsed;
            return Parse(url, parsed);
        }
#else
        bool CurlReady()
        {
            struct Runtime
            {
                CURLcode status = curl_global_init(CURL_GLOBAL_DEFAULT);
                ~Runtime() { if (status == CURLE_OK) curl_global_cleanup(); }
            };
            static const Runtime runtime;
            return runtime.status == CURLE_OK;
        }

        bool ValidUrl(std::string_view url)
        {
            if (!ValidUrlText(url) || !CurlReady()) return false;
            const auto authority = url.find("://");
            if (authority == url.npos) return false;
            const auto slash = url.find_first_of("/?", authority + 3);
            if (slash == url.npos || slash == authority + 3 || url[slash] != '/') return false;

            std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> parsed(curl_url(), curl_url_cleanup);
            const std::string text(url);
            return parsed && curl_url_set(parsed.get(), CURLUPART_URL, text.c_str(), CURLU_DISALLOW_USER) == CURLUE_OK;
        }

        Result HttpStatus(long status)
        {
            switch (status)
            {
            case 200: return Result::complete;
            case 401: return Result::unauthorized;
            case 403: return Result::forbidden;
            case 404: return Result::missing;
            default: return status >= 500 ? Result::server : Result::rejected;
            }
        }

        Result FileError()
        {
            return errno == ENOSPC || errno == EDQUOT ? Result::diskFull : Result::write;
        }

        struct Download
        {
            CURL* curl;
            std::stop_token stop;
            int fd;
            curl_off_t expected;
            std::atomic<float>& progress;
            curl_off_t received = 0;
            Result error = Result::running;

            static int CheckStop(void* context, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
            {
                return static_cast<Download*>(context)->stop.stop_requested() ? 1 : 0;
            }

            static size_t Write(char* data, size_t size, size_t count, void* context)
            {
                auto& download = *static_cast<Download*>(context);
                const size_t bytes = size * count;
                download.error = download.Append(data, bytes);
                return download.error == Result::running ? bytes : 0;
            }

            Result Append(const char* data, size_t bytes)
            {
                if (stop.stop_requested()) return Result::cancelled;
                long status{};
                curl_off_t length = -1;
                if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK ||
                    curl_easy_getinfo(curl, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &length) != CURLE_OK)
                    return Result::response;
                if (status != 200) return Result::running; // Discard redirect and error bodies.
                if (length > static_cast<curl_off_t>(MaxArchiveBytes) || bytes > MaxArchiveBytes - received)
                    return Result::tooLarge;
                if (expected > 0 && length >= 0 && length != expected) return Result::incomplete;
                const auto total = length >= 0 ? length : expected;
                if (total > 0 && received + static_cast<curl_off_t>(bytes) > total) return Result::incomplete;
                size_t offset = 0;
                while (offset < bytes)
                {
                    const auto n = write(fd, data + offset, bytes - offset);
                    if (n < 0 && errno == EINTR) continue;
                    if (n < 0) return FileError();
                    if (n == 0) return Result::write;
                    offset += static_cast<size_t>(n);
                }
                received += static_cast<curl_off_t>(bytes);
                if (total > 0) progress = static_cast<float>(static_cast<double>(received) / total);
                return Result::running;
            }
        };

        Result CurlError(CURLcode code)
        {
            switch (code)
            {
            case CURLE_OK: return Result::complete;
            case CURLE_COULDNT_RESOLVE_HOST:
            case CURLE_COULDNT_RESOLVE_PROXY: return Result::lookup;
            case CURLE_ABORTED_BY_CALLBACK: return Result::cancelled;
            case CURLE_FILESIZE_EXCEEDED: return Result::tooLarge;
            case CURLE_PARTIAL_FILE: return Result::incomplete;
            case CURLE_URL_MALFORMAT: return Result::invalidUrl;
            case CURLE_UNSUPPORTED_PROTOCOL:
            case CURLE_TOO_MANY_REDIRECTS: return Result::rejected;
            case CURLE_PEER_FAILED_VERIFICATION:
            case CURLE_SSL_CONNECT_ERROR:
            case CURLE_SSL_CACERT_BADFILE: return Result::encryption;
            case CURLE_OUT_OF_MEMORY: return Result::memory;
            default: return Result::connection;
            }
        }
#endif

        bool Retryable(Result result)
        {
            return result == Result::lookup || result == Result::connection ||
                   result == Result::incomplete || result == Result::server;
        }
    }

    Scheme Protocol(std::string_view url) noexcept
    {
        if (StartsWith(url, "https://")) return Scheme::https;
        if (StartsWith(url, "http://")) return Scheme::http;
        return Scheme::invalid;
    }

    std::string DisplayOrigin(std::string_view url)
    {
        if (Protocol(url) == Scheme::invalid || !ValidUrl(url)) return {};
        // Paths and query strings can contain authorization material.
        return std::string(url.substr(0, url.find('/', url.find("://") + 3)));
    }

    HttpsMap::HttpsMap(std::string url, std::string folder, std::string level, int expectedSize, int attempts)
        : worker([this, url = std::move(url), folder = std::move(folder), level = std::move(level),
                  expectedSize, attempts](std::stop_token stop)
        {
            Result outcome = Result::cancelled;
            try
            {
                for (int i = 0; i < std::clamp(attempts, 1, 3) && !stop.stop_requested(); ++i)
                {
                    progress = 0.0f;
                    outcome = Fetch(stop, url, folder, level, expectedSize);
                    if (!Retryable(outcome)) break;
                    Discard();
                }
            }
            catch (const std::bad_alloc&) { outcome = Result::memory; }
            catch (...) { outcome = Result::write; }
            if (stop.stop_requested()) outcome = Result::cancelled;
            if (outcome != Result::complete) Discard();
            else progress = 1.0f;
            result = outcome;
        })
    {
    }

    HttpsMap::~HttpsMap()
    {
        Cancel();
        if (worker.joinable()) worker.join();
        Discard();
    }

    void HttpsMap::Cancel() noexcept
    {
        worker.request_stop();
    }

    void HttpsMap::Discard() noexcept
    {
        if (!path.empty())
        {
#ifdef _WIN32
            DeleteFileA(path.c_str());
#else
            unlink(path.c_str());
#endif
            path.clear();
        }
    }

    Result HttpsMap::Fetch(std::stop_token stop, const std::string& url, const std::string& folder,
                           const std::string& level, int expectedSize)
    {
#ifdef _WIN32
        ParsedUrl parsed;
        if (Protocol(url) != Scheme::https || !Parse(url, parsed)) return Result::invalidUrl;
#else
        if (Protocol(url) != Scheme::https || !ValidUrl(url)) return Result::invalidUrl;
#endif
        if (level.empty()) return Result::invalidArchive;
        if (folder.empty() || folder.find('\0') != folder.npos) return Result::write;
        if (expectedSize > 0 && static_cast<std::uint64_t>(expectedSize) > MaxArchiveBytes)
            return Result::tooLarge;

#ifdef _WIN32
        Http session(WinHttpOpen(L"CrysisWars-Map/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle);
        if (!session || !WinHttpSetTimeouts(session.get(), 5000, 10000, 10000, 15000) ||
            !Option(session.get(), WINHTTP_OPTION_REJECT_USERPWD_IN_URL, TRUE))
            return NetworkError();
        if (stop.stop_requested()) return Result::cancelled;
        Http server(WinHttpConnect(session.get(), parsed.host.c_str(), parsed.port, 0), WinHttpCloseHandle);
        if (!server) return NetworkError();
        Http request(WinHttpOpenRequest(server.get(), L"GET", parsed.resource.c_str(), nullptr,
                         WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                         WINHTTP_FLAG_SECURE | WINHTTP_FLAG_ESCAPE_DISABLE), WinHttpCloseHandle);
        // Retain Windows certificate and hostname validation. No HTTP downgrade,
        // cookies or ambient credentials on a server-supplied URL.
        if (!request ||
            !Option(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_COOKIES) ||
            !Option(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP) ||
            !Option(request.get(), WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS, 5))
            return NetworkError();

        if (stop.stop_requested()) return Result::cancelled;
        if (!WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                               WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.get(), nullptr))
            return NetworkError();

        DWORD status = 0, bytes = sizeof(status);
        if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 nullptr, &status, &bytes, nullptr))
            return Result::response;
        switch (status)
        {
        case 200: break;
        case 401: return Result::unauthorized;
        case 403: return Result::forbidden;
        case 404: return Result::missing;
        default: return status >= 500 ? Result::server : Result::rejected;
        }

        std::uint64_t total = 0;
        bytes = sizeof(total);
        if (WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER64,
                                nullptr, &total, &bytes, nullptr))
        {
            if (!total) return Result::incomplete;
            if (total > MaxArchiveBytes) return Result::tooLarge;
            if (expectedSize > 0 && total != static_cast<std::uint64_t>(expectedSize)) return Result::incomplete;
        }
        else if (GetLastError() != ERROR_WINHTTP_HEADER_NOT_FOUND)
            return Result::response;
        else if (expectedSize > 0)
            total = static_cast<std::uint64_t>(expectedSize);

        // Never use a remote filename or replace an existing archive. CryPak
        // extracts in the ZIP's own directory, so use a unique file in Levels.
        if (stop.stop_requested()) return Result::cancelled;
        static std::atomic<unsigned> serial{0};
        File output(nullptr, CloseHandle);
        for (int i = 0; i < 32; ++i)
        {
            std::string candidate = folder + "/map-" + std::to_string(GetCurrentProcessId()) +
                                    "-" + std::to_string(++serial) + ".zip";
            HANDLE handle = CreateFileA(candidate.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
            if (handle != INVALID_HANDLE_VALUE)
            {
                output.reset(handle);
                path.swap(candidate);
                break;
            }
            if (GetLastError() != ERROR_FILE_EXISTS) return FileError();
        }
        if (!output) return Result::write;

        std::array<char, 65536> buffer;
        std::uint64_t received = 0;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::minutes(30);
        for (;;)
        {
            if (stop.stop_requested()) return Result::cancelled;
            if (std::chrono::steady_clock::now() >= deadline) return Result::incomplete;
            DWORD got = 0;
            if (!WinHttpReadData(request.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &got))
                return NetworkError();
            if (!got) break;
            received += got;
            if (received > MaxArchiveBytes) return Result::tooLarge;
            if (total && received > total) return Result::incomplete;
            DWORD written = 0;
            if (!WriteFile(output.get(), buffer.data(), got, &written, nullptr) || written != got)
                return FileError();
            if (total) progress = static_cast<float>(static_cast<double>(received) / total);
        }
        if (!received || (total && received != total)) return Result::incomplete;
        if (!FlushFileBuffers(output.get())) return FileError();
        output.reset();
#else
        using Easy = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;
        Easy easy(curl_easy_init(), curl_easy_cleanup);
        if (!easy) return Result::memory;
        if (stop.stop_requested()) return Result::cancelled;
        std::string candidate = folder + "/map-XXXXXX.zip";
        const int fd = mkostemps(candidate.data(), 4, O_CLOEXEC);
        if (fd == -1) return FileError();
        path.swap(candidate);
        struct Output
        {
            int fd;
            ~Output() { if (fd >= 0) close(fd); }
        } output{fd};
        Download download{easy.get(), stop, fd, expectedSize, progress};
        const auto option = [&](CURLoption key, auto value) {
            return curl_easy_setopt(easy.get(), key, value) == CURLE_OK;
        };
        if (!option(CURLOPT_URL, url.c_str()) ||
            !option(CURLOPT_PROTOCOLS_STR, "https") || !option(CURLOPT_REDIR_PROTOCOLS_STR, "https") ||
            !option(CURLOPT_FOLLOWLOCATION, 1L) || !option(CURLOPT_MAXREDIRS, 5L) ||
            !option(CURLOPT_DISALLOW_USERNAME_IN_URL, 1L) ||
            !option(CURLOPT_NETRC, static_cast<long>(CURL_NETRC_IGNORED)) ||
            !option(CURLOPT_HTTPAUTH, static_cast<long>(CURLAUTH_NONE)) ||
            !option(CURLOPT_SSL_VERIFYPEER, 1L) || !option(CURLOPT_SSL_VERIFYHOST, 2L) ||
            !option(CURLOPT_NOSIGNAL, 1L) || !option(CURLOPT_CONNECTTIMEOUT, 10L) ||
            !option(CURLOPT_TIMEOUT, 1800L) || !option(CURLOPT_LOW_SPEED_LIMIT, 1L) ||
            !option(CURLOPT_LOW_SPEED_TIME, 15L) ||
            !option(CURLOPT_MAXFILESIZE_LARGE, static_cast<curl_off_t>(MaxArchiveBytes)) ||
            !option(CURLOPT_USERAGENT, "CrysisWars-Map/1.0") ||
            !option(CURLOPT_NOPROGRESS, 0L) || !option(CURLOPT_XFERINFOFUNCTION, &Download::CheckStop) ||
            !option(CURLOPT_XFERINFODATA, &download) || !option(CURLOPT_WRITEFUNCTION, &Download::Write) ||
            !option(CURLOPT_WRITEDATA, &download))
            return Result::connection;

        const auto transfer = curl_easy_perform(easy.get());
        if (download.error != Result::running) return download.error;
        if (transfer != CURLE_OK) return CurlError(transfer);
        long status{};
        if (curl_easy_getinfo(easy.get(), CURLINFO_RESPONSE_CODE, &status) != CURLE_OK) return Result::response;
        if (status != 200) return HttpStatus(status);
        if (!download.received || (expectedSize > 0 && download.received != expectedSize)) return Result::incomplete;
        if (fsync(fd) != 0) return FileError();
        output.fd = -1;
        if (close(fd) != 0) return FileError();
#endif
        if (stop.stop_requested()) return Result::cancelled;
        std::ifstream archive(path, std::ios::binary);
        if (!archive) return Result::write;
        return CheckArchive(archive, level) ? Result::complete : Result::invalidArchive;
    }
}

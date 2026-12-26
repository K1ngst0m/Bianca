#pragma once
#include "rig.hpp"
#ifdef _WIN32
#include <winhttp.h>
#else
#include <dlfcn.h>
#include <curl/curl.h>
#endif

namespace extras {
inline constexpr char revision[] = "122ff6f9517a05d748b8435eb4e322fa28bd7cae";
// Use the same pinned object through GitHub's contents endpoint if the
// download host is unavailable. Both transports enforce the same byte limit.
inline std::string assetPath(const Model &model, bool api) {
    const std::string project = "/K1ngst0m/Bianca-Assets/";
    const std::string name = std::string("models/debora/") + model.name;
    if (api)
        return "/repos" + project + "contents/" + name + "?ref=" + revision;
    return project + revision + "/" + name;
}

// The request contains only an immutable public path, never an input name,
// disc fingerprint, file path or player identifier.
#ifdef _WIN32
inline Bytes download(const Model &model, bool api) {
    using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    Handle session(WinHttpOpen(L"Bianca", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle);
    require(session && WinHttpSetTimeouts(session.get(), 6000, 6000, 8000, 14000), "Cannot start HTTPS.");
    Handle server(WinHttpConnect(session.get(), api ? L"api.github.com" : L"raw.githubusercontent.com",
                                 INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
    require(bool(server), "Cannot reach the art repository.");
    const std::string relative = assetPath(model, api);
    const wchar_t *media[] = {L"application/vnd.github.raw+json", nullptr};
    std::wstring path(relative.begin(), relative.end());
    Handle request(WinHttpOpenRequest(server.get(), L"GET", path.c_str(), nullptr,
                   WINHTTP_NO_REFERER, api ? media : WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE),
                   WinHttpCloseHandle);
    DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable)) ||
        !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) {
        const auto code = GetLastError();
        throw std::runtime_error("Cannot download companion art (WinHTTP " + std::to_string(code) + ").");
    }
    DWORD status{}, size = sizeof(status);
    require(WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX),
            "Cannot read the response from the art repository.");
    if (status != 200)
        throw std::runtime_error("Companion art unavailable (HTTP " + std::to_string(status) + ").");
    Bytes bytes(model.length + 1);
    size_t used = 0;
    while (used < bytes.size()) {
        DWORD n{};
        require(WinHttpReadData(request.get(), bytes.data() + used, DWORD(bytes.size() - used), &n),
                "Interrupted art download.");
        if (!n)
            break;
        used += n;
    }
    bytes.resize(used);
    return bytes;
}
#else
// Load libcurl only when the player elects to install downloadable art.
// The offline game has no network or libcurl dependency.
struct Transfer {
    size_t limit;
    Bytes bytes;
    static size_t receive(char *ptr, size_t n, size_t count, void *opaque) noexcept {
        auto &self = *static_cast<Transfer *>(opaque);
        if (!n || count > (self.limit - self.bytes.size()) / n)
            return 0;
        self.bytes.insert(self.bytes.end(), ptr, ptr + n * count);
        return n * count;
    }
};
inline Bytes download(const Model &model, bool api) {
    auto close = [](void *p) { dlclose(p); };
    std::unique_ptr<void, decltype(close)> curl(dlopen("libcurl.so.4", RTLD_LOCAL | RTLD_NOW), close);
    require(bool(curl), "Install libcurl or choose an offline art folder.");
    auto sym = [&](const char *name) {
        auto ptr = dlsym(curl.get(), name);
        require(ptr, "Missing libcurl function.");
        return ptr;
    };
    auto init = reinterpret_cast<decltype(&curl_easy_init)>(sym("curl_easy_init"));
    auto destroy = reinterpret_cast<decltype(&curl_easy_cleanup)>(sym("curl_easy_cleanup"));
    auto perform = reinterpret_cast<decltype(&curl_easy_perform)>(sym("curl_easy_perform"));
    auto set = reinterpret_cast<decltype(&curl_easy_setopt)>(sym("curl_easy_setopt"));
    auto info = reinterpret_cast<decltype(&curl_easy_getinfo)>(sym("curl_easy_getinfo"));
    auto append = reinterpret_cast<decltype(&curl_slist_append)>(sym("curl_slist_append"));
    auto clear = reinterpret_cast<decltype(&curl_slist_free_all)>(sym("curl_slist_free_all"));
    std::unique_ptr<curl_slist, decltype(clear)> headers(
        api ? append(nullptr, "Accept: application/vnd.github.raw+json") : nullptr, clear);
    std::unique_ptr<CURL, decltype(destroy)> handle(init(), destroy);
    CURL *c = handle.get();
    Transfer transfer{model.length, {}};
    transfer.bytes.reserve(model.length);
    const std::string url = (api ? "https://api.github.com" : "https://raw.githubusercontent.com") +
                            assetPath(model, api);
    long status{};
    require(c && (!api || (headers && !set(c, CURLOPT_HTTPHEADER, headers.get()))) &&
            !set(c, CURLOPT_URL, url.c_str()) && !set(c, CURLOPT_WRITEFUNCTION, &Transfer::receive) &&
            !set(c, CURLOPT_WRITEDATA, &transfer) && !set(c, CURLOPT_CONNECTTIMEOUT, 6L) &&
            !set(c, CURLOPT_NOSIGNAL, 1L) && !set(c, CURLOPT_TIMEOUT, 14L) &&
            !set(c, CURLOPT_FAILONERROR, 1L) && !set(c, CURLOPT_USERAGENT, "Bianca"),
            "Cannot configure the companion art download.");
    const auto result = perform(c);
    if (!info(c, CURLINFO_RESPONSE_CODE, &status) && status && status != 200)
        throw std::runtime_error("Companion art unavailable (HTTP " + std::to_string(status) + ").");
    if (result != CURLE_OK || status != 200) {
        auto message = reinterpret_cast<decltype(&curl_easy_strerror)>(sym("curl_easy_strerror"));
        throw std::runtime_error(std::string("Cannot download companion art: ") + message(result));
    }
    return std::move(transfer.bytes);
}
#endif
} // namespace extras

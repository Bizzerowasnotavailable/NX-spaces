#include "online.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <netdb.h>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>

#include "logger.hpp"

namespace {

// The public content repository. Keep these in sync with docs/FORMAT.md.
constexpr const char* kHost = "raw.githubusercontent.com";
constexpr const char* kRepoPath = "/Bizzerowasnotavailable/NX-spaces-content/main/";
constexpr const char* kIndexPath = "/Bizzerowasnotavailable/NX-spaces-content/main/index.json";
constexpr size_t kMaxIndexBytes = 512 * 1024;
constexpr uint64_t kMaxPackBytes = 32ull * 1024ull * 1024ull;
constexpr uint64_t kMaxMapBytes = 2ull * 1024ull * 1024ull;
constexpr uint64_t kMaxAddonBytes = 2ull * 1024ull * 1024ull;
constexpr int kMaxRemoteItems = 128;
constexpr uint32_t kReadTimeoutMs = 15000;
constexpr uint32_t kConnectTimeoutMs = 15000;

const char* kindName(RemoteKind kind) {
    switch (kind) {
        case RemoteKind::Map: return "map";
        case RemoteKind::Addon: return "add-on";
        default: return "game";
    }
}

void mbedErrorText(int rc, char* out, size_t outSize) {
    char detail[128];
    mbedtls_strerror(rc, detail, sizeof(detail));
    if (detail[0]) {
        snprintf(out, outSize, "-0x%04x (%s)", static_cast<unsigned>(-rc), detail);
    } else {
        snprintf(out, outSize, "-0x%04x", static_cast<unsigned>(-rc));
    }
}

// Small HTTPS GET client on top of mbedtls and libnx sockets.
// It does not use the Switch SSL service, so it also works in Eden.
class HttpsClient {
public:
    HttpsClient() = default;
    ~HttpsClient() { close(); }
    HttpsClient(const HttpsClient&) = delete;
    HttpsClient& operator=(const HttpsClient&) = delete;

    bool get(const char* host, const char* path, std::string* err) {
        if (!open(host, err)) return false;

        char req[512];
        int n = snprintf(req, sizeof(req),
                         "GET %s HTTP/1.1\r\n"
                         "Host: %s\r\n"
                         "User-Agent: NX-spaces/0.5.2\r\n"
                         "Accept: */*\r\n"
                         "Connection: close\r\n"
                         "\r\n",
                         path, host);
        if (n <= 0 || n >= static_cast<int>(sizeof(req))) {
            if (err) *err = "request is too long";
            return false;
        }
        if (!writeAll(req, static_cast<size_t>(n), err)) return false;

        std::string headerBuf;
        headerBuf.reserve(2048);
        char buf[2048];
        size_t headerEnd = std::string::npos;
        while (headerEnd == std::string::npos) {
            int rc = mbedtls_ssl_read(&ssl_, reinterpret_cast<unsigned char*>(buf), sizeof(buf));
            if (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
            if (rc == 0 || rc == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
                if (err) *err = "connection closed before response headers";
                return false;
            }
            if (rc < 0) {
                char code[192];
                mbedErrorText(rc, code, sizeof(code));
                if (err) *err = std::string("TLS read failed: ") + code;
                return false;
            }
            headerBuf.append(buf, static_cast<size_t>(rc));
            headerEnd = headerBuf.find("\r\n\r\n");
            if (headerEnd == std::string::npos && headerBuf.size() > 16384) {
                if (err) *err = "response headers are too large";
                return false;
            }
        }

        std::string headers = headerBuf.substr(0, headerEnd);
        leftover_ = headerBuf.substr(headerEnd + 4);
        if (!parseHeaders(headers, err)) return false;
        return true;
    }

    int status() const { return status_; }
    long contentLength() const { return contentLength_; }

    bool readBody(std::string* out, size_t maxBytes, std::string* err) {
        out->clear();
        if (contentLength_ > 0 && static_cast<uint64_t>(contentLength_) > maxBytes) {
            if (err) *err = "response is too large";
            return false;
        }
        if (!leftover_.empty()) {
            if (leftover_.size() > maxBytes) {
                if (err) *err = "response is too large";
                return false;
            }
            out->append(leftover_);
            leftover_.clear();
        }
        char buf[4096];
        for (;;) {
            if (contentLength_ >= 0 && static_cast<long>(out->size()) >= contentLength_) break;
            int rc = mbedtls_ssl_read(&ssl_, reinterpret_cast<unsigned char*>(buf), sizeof(buf));
            if (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
            if (rc == 0 || rc == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) break;
            if (rc < 0) {
                char code[192];
                mbedErrorText(rc, code, sizeof(code));
                if (err) *err = std::string("TLS read failed: ") + code;
                return false;
            }
            if (out->size() + static_cast<size_t>(rc) > maxBytes) {
                if (err) *err = "response is too large";
                return false;
            }
            out->append(buf, static_cast<size_t>(rc));
        }
        if (contentLength_ >= 0 && static_cast<long>(out->size()) < contentLength_) {
            if (err) *err = "response ended early";
            return false;
        }
        if (contentLength_ >= 0 && static_cast<long>(out->size()) > contentLength_) {
            out->resize(static_cast<size_t>(contentLength_));
        }
        return true;
    }

    bool readBodyToFile(FILE* file, uint64_t maxBytes, uint64_t* written, std::string* err) {
        *written = 0;
        if (contentLength_ > 0 && static_cast<uint64_t>(contentLength_) > maxBytes) {
            if (err) *err = "file is too large";
            return false;
        }
        auto writeChunk = [&](const char* data, size_t len) -> bool {
            if (*written + len > maxBytes) {
                if (err) *err = "file is too large";
                return false;
            }
            if (len == 0) return true;
            if (fwrite(data, 1, len, file) != len) {
                if (err) *err = "could not write file on SD card";
                return false;
            }
            *written += len;
            return true;
        };
        if (!leftover_.empty()) {
            if (!writeChunk(leftover_.data(), leftover_.size())) return false;
            leftover_.clear();
        }
        char buf[4096];
        for (;;) {
            if (contentLength_ >= 0 && *written >= static_cast<uint64_t>(contentLength_)) break;
            int rc = mbedtls_ssl_read(&ssl_, reinterpret_cast<unsigned char*>(buf), sizeof(buf));
            if (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
            if (rc == 0 || rc == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) break;
            if (rc < 0) {
                char code[192];
                mbedErrorText(rc, code, sizeof(code));
                if (err) *err = std::string("TLS read failed: ") + code;
                return false;
            }
            if (!writeChunk(buf, static_cast<size_t>(rc))) return false;
        }
        if (contentLength_ >= 0 && *written < static_cast<uint64_t>(contentLength_)) {
            if (err) *err = "download ended early";
            return false;
        }
        return true;
    }

    void close() {
        if (sslInit_ && handshakeDone_) {
            mbedtls_ssl_close_notify(&ssl_);
        }
        if (netInit_) {
            mbedtls_net_free(&net_);
            netInit_ = false;
        }
        if (sslInit_) {
            mbedtls_ssl_free(&ssl_);
            sslInit_ = false;
        }
        if (confInit_) {
            mbedtls_ssl_config_free(&conf_);
            confInit_ = false;
        }
        if (drbgInit_) {
            mbedtls_ctr_drbg_free(&ctr_drbg_);
            drbgInit_ = false;
        }
        if (entropyInit_) {
            mbedtls_entropy_free(&entropy_);
            entropyInit_ = false;
        }
        handshakeDone_ = false;
        status_ = 0;
        contentLength_ = -1;
        leftover_.clear();
    }

private:
    bool open(const char* host, std::string* err) {
        mbedtls_net_init(&net_);
        netInit_ = true;
        mbedtls_ssl_init(&ssl_);
        sslInit_ = true;
        mbedtls_ssl_config_init(&conf_);
        confInit_ = true;
        mbedtls_ctr_drbg_init(&ctr_drbg_);
        drbgInit_ = true;
        mbedtls_entropy_init(&entropy_);
        entropyInit_ = true;

        const char* pers = "nxspaces";
        int rc = mbedtls_ctr_drbg_seed(&ctr_drbg_, mbedtls_entropy_func, &entropy_,
                                       reinterpret_cast<const unsigned char*>(pers), strlen(pers));
        if (rc != 0) {
            char code[192];
            mbedErrorText(rc, code, sizeof(code));
            if (err) *err = std::string("random setup failed: ") + code;
            return false;
        }

        rc = mbedtls_ssl_config_defaults(&conf_, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                         MBEDTLS_SSL_PRESET_DEFAULT);
        if (rc != 0) {
            char code[192];
            mbedErrorText(rc, code, sizeof(code));
            if (err) *err = std::string("TLS config failed: ") + code;
            return false;
        }
        // No CA store is bundled, so HTTPS is encrypted but not verified.
        mbedtls_ssl_conf_authmode(&conf_, MBEDTLS_SSL_VERIFY_NONE);
        mbedtls_ssl_conf_rng(&conf_, mbedtls_ctr_drbg_random, &ctr_drbg_);
        mbedtls_ssl_conf_read_timeout(&conf_, kReadTimeoutMs);

        rc = mbedtls_ssl_setup(&ssl_, &conf_);
        if (rc != 0) {
            char code[192];
            mbedErrorText(rc, code, sizeof(code));
            if (err) *err = std::string("TLS setup failed: ") + code;
            return false;
        }
        rc = mbedtls_ssl_set_hostname(&ssl_, host);
        if (rc != 0) {
            char code[192];
            mbedErrorText(rc, code, sizeof(code));
            if (err) *err = std::string("TLS hostname failed: ") + code;
            return false;
        }

        // Connect with a timeout: create the socket manually, set it
        // non-blocking, call connect, then use select() to wait for the
        // connection to complete. mbedtls_net_connect() blocks forever in
        // emulators where external HTTPS isn't available, so we do it ourselves
        // and store the fd in net_ so mbedtls_net_send/recv still work.
        struct addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;
        struct addrinfo* res = nullptr;
        int gai = getaddrinfo(host, "443", &hints, &res);
        if (gai != 0 || res == nullptr) {
            if (err) *err = "DNS resolution failed";
            return false;
        }

        int sock = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
        if (sock < 0) {
            freeaddrinfo(res);
            if (err) *err = "could not create socket";
            return false;
        }

        // Non-blocking connect so we can enforce a timeout with select().
        int flags = fcntl(sock, F_GETFL, 0);
        fcntl(sock, F_SETFL, flags | O_NONBLOCK);

        rc = connect(sock, res->ai_addr, static_cast<int>(res->ai_addrlen));
        freeaddrinfo(res);
        if (rc < 0 && errno != EINPROGRESS && errno != EWOULDBLOCK) {
            ::close(sock);
            if (err) *err = "connect failed";
            return false;
        }

        // Wait for the socket to become writable (connection complete).
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(static_cast<unsigned int>(sock), &wfds);
        struct timeval tv;
        tv.tv_sec = static_cast<long>(kConnectTimeoutMs / 1000);
        tv.tv_usec = static_cast<long>((kConnectTimeoutMs % 1000) * 1000);
        rc = select(static_cast<int>(sock) + 1, nullptr, &wfds, nullptr, &tv);
        if (rc <= 0) {
            ::close(sock);
            if (err) *err = "connect timed out";
            return false;
        }

        // Check for connection errors.
        int so_error = 0;
        socklen_t len = static_cast<socklen_t>(sizeof(so_error));
        if (getsockopt(sock, SOL_SOCKET, SO_ERROR, &so_error, &len) != 0 || so_error != 0) {
            ::close(sock);
            if (err) *err = "connect failed";
            return false;
        }

        // Back to blocking mode for mbedtls.
        fcntl(sock, F_SETFL, flags);

        net_.fd = sock;
        netInit_ = true;

        // Set socket send/receive timeouts so connect/handshake don't hang
        // forever (for example in emulators where TLS to external hosts is not
        // available). mbedtls_net_set_*_timeout is not in all versions, so use
        // a manual iteration budget on the handshake loop instead.
        mbedtls_ssl_set_bio(&ssl_, &net_, mbedtls_net_send, mbedtls_net_recv, mbedtls_net_recv_timeout);
        int handshakeTries = 0;
        const int kMaxHandshakeTries = 3000;  // ~30 seconds at 10ms polls
        for (;;) {
            rc = mbedtls_ssl_handshake(&ssl_);
            if (rc == 0) break;
            if (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE) {
                if (++handshakeTries > kMaxHandshakeTries) {
                    if (err) *err = "TLS handshake timed out";
                    return false;
                }
                svcSleepThread(10 * 1000LL);
                continue;
            }
            char code[192];
            mbedErrorText(rc, code, sizeof(code));
            if (err) *err = std::string("TLS handshake failed: ") + code;
            return false;
        }
        handshakeDone_ = true;
        return true;
    }

    bool writeAll(const char* data, size_t len, std::string* err) {
        size_t sent = 0;
        while (sent < len) {
            int rc = mbedtls_ssl_write(&ssl_, reinterpret_cast<const unsigned char*>(data + sent), len - sent);
            if (rc == MBEDTLS_ERR_SSL_WANT_READ || rc == MBEDTLS_ERR_SSL_WANT_WRITE) continue;
            if (rc <= 0) {
                char code[192];
                mbedErrorText(rc, code, sizeof(code));
                if (err) *err = std::string("TLS write failed: ") + code;
                return false;
            }
            sent += static_cast<size_t>(rc);
        }
        return true;
    }

    bool parseHeaders(const std::string& headers, std::string* err) {
        status_ = 0;
        contentLength_ = -1;
        size_t pos = 0;
        bool first = true;
        while (pos <= headers.size()) {
            size_t end = headers.find("\r\n", pos);
            if (end == std::string::npos) end = headers.size();
            std::string line = headers.substr(pos, end - pos);
            if (first) {
                first = false;
                if (line.compare(0, 5, "HTTP/") != 0) {
                    if (err) *err = "bad HTTP response";
                    return false;
                }
                size_t sp = line.find(' ');
                if (sp == std::string::npos) {
                    if (err) *err = "bad HTTP status line";
                    return false;
                }
                status_ = atoi(line.c_str() + sp + 1);
            } else if (!line.empty()) {
                size_t colon = line.find(':');
                if (colon != std::string::npos) {
                    std::string name = line.substr(0, colon);
                    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    std::string value = line.substr(colon + 1);
                    size_t a = 0;
                    while (a < value.size() && (value[a] == ' ' || value[a] == '\t')) ++a;
                    value = value.substr(a);
                    if (name == "content-length") {
                        contentLength_ = strtol(value.c_str(), nullptr, 10);
                    } else if (name == "transfer-encoding") {
                        std::string lower = value;
                        for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                        if (lower.find("chunked") != std::string::npos) {
                            if (err) *err = "chunked HTTP responses are not supported";
                            return false;
                        }
                    }
                }
            }
            if (end == headers.size()) break;
            pos = end + 2;
        }
        if (status_ == 0) {
            if (err) *err = "missing HTTP status";
            return false;
        }
        return true;
    }

    mbedtls_net_context net_{};
    mbedtls_ssl_context ssl_{};
    mbedtls_ssl_config conf_{};
    mbedtls_ctr_drbg_context ctr_drbg_{};
    mbedtls_entropy_context entropy_{};
    bool netInit_ = false;
    bool sslInit_ = false;
    bool confInit_ = false;
    bool drbgInit_ = false;
    bool entropyInit_ = false;
    bool handshakeDone_ = false;
    int status_ = 0;
    long contentLength_ = -1;
    std::string leftover_;
};

// ---------------------------------------------------------------------------
// Minimal JSON reader for the flat index.json schema.
// ---------------------------------------------------------------------------

struct JsonReader {
    const std::string& text;
    size_t pos = 0;

    void skipWs() {
        while (pos < text.size()) {
            char c = text[pos];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos;
            } else {
                break;
            }
        }
    }

    bool consume(char c) {
        skipWs();
        if (pos < text.size() && text[pos] == c) {
            ++pos;
            return true;
        }
        return false;
    }

    bool parseString(std::string* out) {
        skipWs();
        if (pos >= text.size() || text[pos] != '"') return false;
        ++pos;
        out->clear();
        while (pos < text.size()) {
            char c = text[pos++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') {
                out->push_back(c);
                continue;
            }
            if (pos >= text.size()) return false;
            char esc = text[pos++];
            switch (esc) {
                case '"': out->push_back('"'); break;
                case '\\': out->push_back('\\'); break;
                case '/': out->push_back('/'); break;
                case 'b': out->push_back('\b'); break;
                case 'f': out->push_back('\f'); break;
                case 'n': out->push_back('\n'); break;
                case 'r': out->push_back('\r'); break;
                case 't': out->push_back('\t'); break;
                case 'u': {
                    if (pos + 4 > text.size()) return false;
                    unsigned code = 0;
                    for (int i = 0; i < 4; ++i) {
                        char h = text[pos + i];
                        code <<= 4;
                        if (h >= '0' && h <= '9') code |= static_cast<unsigned>(h - '0');
                        else if (h >= 'a' && h <= 'f') code |= static_cast<unsigned>(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') code |= static_cast<unsigned>(h - 'A' + 10);
                        else return false;
                    }
                    pos += 4;
                    if (code >= 32 && code <= 126) {
                        out->push_back(static_cast<char>(code));
                    } else if (out->size() < 512) {
                        out->push_back('?');
                    }
                    break;
                }
                default: return false;
            }
            if (out->size() > 1024) return false;
        }
        return false;
    }

    bool skipValue(int depth = 0) {
        if (depth > 16) return false;
        skipWs();
        if (pos >= text.size()) return false;
        char c = text[pos];
        if (c == '"') {
            std::string tmp;
            return parseString(&tmp);
        }
        if (c == '{') {
            ++pos;
            if (consume('}')) return true;
            for (;;) {
                std::string key;
                if (!parseString(&key)) return false;
                if (!consume(':')) return false;
                if (!skipValue(depth + 1)) return false;
                if (consume(',')) continue;
                return consume('}');
            }
        }
        if (c == '[') {
            ++pos;
            if (consume(']')) return true;
            for (;;) {
                if (!skipValue(depth + 1)) return false;
                if (consume(',')) continue;
                return consume(']');
            }
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            ++pos;
            while (pos < text.size()) {
                char n = text[pos];
                if ((n >= '0' && n <= '9') || n == '.' || n == 'e' || n == 'E' || n == '+' || n == '-') {
                    ++pos;
                } else {
                    break;
                }
            }
            return true;
        }
        if (text.compare(pos, 4, "true") == 0) { pos += 4; return true; }
        if (text.compare(pos, 5, "false") == 0) { pos += 5; return true; }
        if (text.compare(pos, 4, "null") == 0) { pos += 4; return true; }
        return false;
    }

    bool parseNumber(uint64_t* out) {
        skipWs();
        size_t start = pos;
        if (pos < text.size() && text[pos] == '-') ++pos;
        while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') ++pos;
        if (pos == start) return false;
        std::string num = text.substr(start, pos - start);
        *out = strtoull(num.c_str(), nullptr, 10);
        return true;
    }
};

bool validId(const std::string& id) {
    if (id.empty() || id.size() > 48) return false;
    for (char c : id) {
        unsigned char u = static_cast<unsigned char>(c);
        if (!(std::isalnum(u) || c == '_' || c == '-')) return false;
    }
    return true;
}

bool validItemPath(RemoteKind kind, const std::string& file) {
    const char* prefix = "packs/";
    const char* ext = ".nxgame";
    if (kind == RemoteKind::Map) {
        prefix = "maps/";
        ext = ".nxmap";
    } else if (kind == RemoteKind::Addon) {
        prefix = "addons/";
        ext = ".nxaddon";
    }
    const size_t prefixLen = strlen(prefix);
    const size_t extLen = strlen(ext);
    if (file.size() < prefixLen + extLen + 1 || file.size() > 128) return false;
    if (file.compare(0, prefixLen, prefix) != 0) return false;
    if (file.compare(file.size() - extLen, extLen, ext) != 0) return false;
    if (file.find("..") != std::string::npos) return false;
    for (char c : file) {
        unsigned char u = static_cast<unsigned char>(c);
        if (!(std::isalnum(u) || c == '_' || c == '-' || c == '.' || c == '/')) return false;
    }
    return true;
}

bool parseItem(JsonReader* r, RemoteKind kind, RemoteItem* item, bool* valid) {
    *valid = false;
    item->kind = kind;
    if (!r->consume('{')) return false;
    if (!r->consume('}')) {
        for (;;) {
            std::string key;
            if (!r->parseString(&key)) return false;
            if (!r->consume(':')) return false;
            if (key == "id" || key == "title" || key == "author" || key == "version" ||
                key == "description" || key == "file") {
                std::string value;
                if (!r->parseString(&value)) return false;
                if (key == "id") item->id = value;
                else if (key == "title") item->title = value;
                else if (key == "author") item->author = value;
                else if (key == "version") item->version = value;
                else if (key == "description") item->description = value;
                else if (key == "file") item->file = value;
            } else if (key == "size") {
                if (!r->parseNumber(&item->size)) return false;
            } else {
                if (!r->skipValue()) return false;
            }
            if (r->consume(',')) continue;
            if (!r->consume('}')) return false;
            break;
        }
    }
    *valid = validId(item->id) && validItemPath(kind, item->file);
    if (item->title.empty()) item->title = item->id;
    return true;
}

bool parseItemList(JsonReader* r, RemoteKind kind, std::vector<RemoteItem>* out, const char* listName,
                   std::string* err) {
    if (!r->consume('[')) {
        if (err) *err = std::string("index.json ") + listName + " is not an array";
        return false;
    }
    if (r->consume(']')) return true;
    for (;;) {
        RemoteItem item;
        bool valid = false;
        if (!parseItem(r, kind, &item, &valid)) {
            if (err) *err = std::string("index.json has a bad ") + listName + " entry";
            return false;
        }
        if (valid && static_cast<int>(out->size()) < kMaxRemoteItems) {
            bool duplicate = false;
            for (const RemoteItem& existing : *out) {
                if (existing.id == item.id) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) out->push_back(item);
        } else if (!valid) {
            LOG_WARN("online: skipped bad %s entry (id '%s', file '%s')", kindName(kind),
                     item.id.c_str(), item.file.c_str());
        }
        if (r->consume(',')) continue;
        if (!r->consume(']')) {
            if (err) *err = std::string("index.json ") + listName + " array is not closed";
            return false;
        }
        break;
    }
    return true;
}

void sortItems(std::vector<RemoteItem>* items) {
    std::sort(items->begin(), items->end(), [](const RemoteItem& a, const RemoteItem& b) {
        std::string ta = a.title;
        std::string tb = b.title;
        for (char& c : ta) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (char& c : tb) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ta != tb) return ta < tb;
        return a.id < b.id;
    });
}

bool parseIndex(const std::string& body, std::vector<RemoteItem>* games, std::vector<RemoteItem>* maps,
                std::vector<RemoteItem>* addons, std::string* err) {
    JsonReader r{body, 0};
    if (!r.consume('{')) {
        if (err) *err = "index.json is not a JSON object";
        return false;
    }
    bool sawList = false;
    if (!r.consume('}')) {
        for (;;) {
            std::string key;
            if (!r.parseString(&key)) {
                if (err) *err = "index.json has a bad key";
                return false;
            }
            if (!r.consume(':')) {
                if (err) *err = "index.json is missing ':'";
                return false;
            }
            if (key == "games") {
                sawList = true;
                if (!parseItemList(&r, RemoteKind::Game, games, "games", err)) return false;
            } else if (key == "maps") {
                sawList = true;
                if (!parseItemList(&r, RemoteKind::Map, maps, "maps", err)) return false;
            } else if (key == "addons" || key == "add-ons") {
                sawList = true;
                if (!parseItemList(&r, RemoteKind::Addon, addons, "add-ons", err)) return false;
            } else if (!r.skipValue()) {
                if (err) *err = "index.json has a bad value";
                return false;
            }
            if (r.consume(',')) continue;
            if (!r.consume('}')) {
                if (err) *err = "index.json object is not closed";
                return false;
            }
            break;
        }
    }
    if (!sawList) {
        if (err) *err = "index.json has no games, maps, or add-ons list";
        return false;
    }
    sortItems(games);
    sortItems(maps);
    sortItems(addons);
    return true;
}

} // namespace

OnlineCatalog::~OnlineCatalog() {
    shutdown();
}

bool OnlineCatalog::start() {
    if (threadStarted_) return true;
    if (!mutexReady_) {
        mutexInit(&mutex_);
        mutexReady_ = true;
    }
    stop_ = false;
    Result rc = threadCreate(&thread_, &OnlineCatalog::threadProc, this, nullptr, 512 * 1024, 0x2C, -2);
    if (R_FAILED(rc)) {
        LOG_ERROR("online: could not create worker thread (0x%x)", rc);
        return false;
    }
    rc = threadStart(&thread_);
    if (R_FAILED(rc)) {
        threadClose(&thread_);
        LOG_ERROR("online: could not start worker thread (0x%x)", rc);
        return false;
    }
    threadStarted_ = true;
    LOG_INFO("online: worker started, index https://%s%s", kHost, kIndexPath);
    return true;
}

void OnlineCatalog::shutdown() {
    if (!threadStarted_) return;
    mutexLock(&mutex_);
    stop_ = true;
    mutexUnlock(&mutex_);
    threadWaitForExit(&thread_);
    threadClose(&thread_);
    threadStarted_ = false;
}

void OnlineCatalog::refreshIndex() {
    if (!threadStarted_) return;
    mutexLock(&mutex_);
    if (!wantRefresh_ && indexState_ != IndexState::Loading) {
        wantRefresh_ = true;
        LOG_INFO("online: index refresh requested");
    }
    mutexUnlock(&mutex_);
}

void OnlineCatalog::checkAppUpdate() {
    if (!threadStarted_) return;
    mutexLock(&mutex_);
    if (!wantAppUpdate_ && !appUpdateChecked_) {
        wantAppUpdate_ = true;
        LOG_INFO("online: app update check requested");
    }
    mutexUnlock(&mutex_);
}

void OnlineCatalog::download(const RemoteItem& item) {
    if (!threadStarted_) return;
    mutexLock(&mutex_);
    if (!downloading_ && !wantDownload_) {
        wantDownload_ = true;
        downloadItem_ = item;
        downloadDone_ = false;
        LOG_INFO("online: download requested for %s '%s' (%s)", kindName(item.kind), item.id.c_str(),
                 item.file.c_str());
    }
    mutexUnlock(&mutex_);
}

void OnlineCatalog::poll(Status* out) {
    if (!out) return;
    if (!mutexReady_) {
        *out = Status{};
        return;
    }
    mutexLock(&mutex_);
    out->indexState = indexState_;
    out->indexMessage = indexMessage_;
    out->games = games_;
    out->maps = maps_;
    out->addons = addons_;
    out->downloading = downloading_;
    out->downloadKind = downloadKind_;
    out->downloadId = downloadId_;
    out->downloadTitle = downloadTitle_;
    out->downloadDone = downloadDone_;
    out->downloadOk = downloadOk_;
    out->downloadMessage = downloadMessage_;
    out->notice = notice_;
    out->noticeError = noticeError_;
    out->appUpdateChecked = appUpdateChecked_;
    out->appUpdateAvailable = appUpdateAvailable_;
    out->appLatestVersion = appLatestVersion_;
    downloadDone_ = false;
    mutexUnlock(&mutex_);
}

void OnlineCatalog::threadProc(void* arg) {
    static_cast<OnlineCatalog*>(arg)->run();
}

void OnlineCatalog::run() {
    for (;;) {
        bool stop = false;
        bool refresh = false;
        bool download = false;
        RemoteItem item;
        mutexLock(&mutex_);
        stop = stop_;
        refresh = wantRefresh_;
        wantRefresh_ = false;
        download = wantDownload_;
        wantDownload_ = false;
        bool appUpdate = wantAppUpdate_;
        wantAppUpdate_ = false;
        item = downloadItem_;
        if (refresh) {
            indexState_ = IndexState::Loading;
        }
        if (appUpdate) {
            appUpdateChecked_ = false;
        }
        if (download) {
            downloading_ = true;
            downloadKind_ = item.kind;
            downloadId_ = item.id;
            downloadTitle_ = item.title;
            downloadDone_ = false;
            downloadMessage_.clear();
        }
        mutexUnlock(&mutex_);

        if (stop) break;
        if (refresh) doRefresh();
        if (appUpdate) doAppUpdateCheck();
        if (download) doDownload(item);
        svcSleepThread(40 * 1000 * 1000LL);
    }
}

void OnlineCatalog::doRefresh() {
    LOG_INFO("online: fetching index");
    std::string body;
    std::string err;
    bool ok = false;
    {
        HttpsClient client;
        if (!client.get(kHost, kIndexPath, &err)) {
            ok = false;
        } else if (client.status() != 200) {
            char msg[64];
            snprintf(msg, sizeof(msg), "HTTP %d", client.status());
            err = msg;
        } else {
            ok = client.readBody(&body, kMaxIndexBytes, &err);
        }
    }

    std::vector<RemoteItem> games;
    std::vector<RemoteItem> maps;
    std::vector<RemoteItem> addons;
    if (ok) {
        ok = parseIndex(body, &games, &maps, &addons, &err);
    }

    mutexLock(&mutex_);
    if (ok) {
        games_ = std::move(games);
        maps_ = std::move(maps);
        addons_ = std::move(addons);
        indexState_ = IndexState::Ready;
        indexMessage_.clear();
        LOG_INFO("online: index ready, %d game(s), %d map(s), %d add-on(s)",
                 static_cast<int>(games_.size()), static_cast<int>(maps_.size()),
                 static_cast<int>(addons_.size()));
    } else {
        indexState_ = IndexState::Error;
        indexMessage_ = err;
        // Keep any earlier list so the hub still shows something useful.
        LOG_ERROR("online: index failed: %s", err.c_str());
    }
    mutexUnlock(&mutex_);
}

void OnlineCatalog::doAppUpdateCheck() {
    LOG_INFO("online: checking for app updates");
    std::string body;
    std::string err;
    bool ok = false;
    {
        HttpsClient client;
        if (!client.get("api.github.com", "/repos/Bizzerowasnotavailable/NX-spaces/releases/latest", &err)) {
            ok = false;
        } else if (client.status() != 200) {
            char msg[64];
            snprintf(msg, sizeof(msg), "HTTP %d", client.status());
            err = msg;
        } else {
            ok = client.readBody(&body, 65536, &err);
        }
    }

    std::string latest;
    if (ok) {
        // Find "tag_name" in the JSON.
        size_t pos = body.find("\"tag_name\"");
        if (pos != std::string::npos) {
            size_t colon = body.find(':', pos);
            if (colon != std::string::npos) {
                size_t q1 = body.find('"', colon);
                if (q1 != std::string::npos) {
                    size_t q2 = body.find('"', q1 + 1);
                    if (q2 != std::string::npos) {
                        latest = body.substr(q1 + 1, q2 - q1 - 1);
                    }
                }
            }
        }
    }

    bool available = false;
    if (!latest.empty()) {
        // Strip leading 'v'.
        std::string v = latest;
        if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v = v.substr(1);
        // Compare to client version "0.5.2".
        if (v != "0.5.2") {
            available = true;
        }
    }

    mutexLock(&mutex_);
    appUpdateChecked_ = true;
    appUpdateAvailable_ = available;
    appLatestVersion_ = latest;
    mutexUnlock(&mutex_);

    if (ok) {
        LOG_INFO("online: latest release %s (update available: %s)", latest.c_str(), available ? "yes" : "no");
    } else {
        LOG_WARN("online: app update check failed: %s", err.c_str());
    }
}

void OnlineCatalog::doDownload(const RemoteItem& item) {
    std::string err;
    bool ok = false;
    std::string finalPath;
    std::string tmpPath;

    const char* dir = NXSPACES_GAMES_DIR;
    const char* ext = ".nxgame";
    uint64_t maxBytes = kMaxPackBytes;
    if (item.kind == RemoteKind::Map) {
        dir = NXSPACES_MAPS_DIR;
        ext = ".nxmap";
        maxBytes = kMaxMapBytes;
    } else if (item.kind == RemoteKind::Addon) {
        dir = NXSPACES_ADDONS_DIR;
        ext = ".nxaddon";
        maxBytes = kMaxAddonBytes;
    }

    if (!validId(item.id) || !validItemPath(item.kind, item.file)) {
        err = std::string("bad ") + kindName(item.kind) + " entry in index";
    } else {
        mkdir(dir, 0777);
        finalPath = std::string(dir) + "/" + item.id + ext;
        tmpPath = finalPath + ".part";
        std::string path = std::string(kRepoPath) + item.file;
        LOG_INFO("online: downloading https://%s%s", kHost, path.c_str());

        HttpsClient client;
        if (!client.get(kHost, path.c_str(), &err)) {
            ok = false;
        } else if (client.status() != 200) {
            char msg[64];
            snprintf(msg, sizeof(msg), "HTTP %d", client.status());
            err = msg;
        } else if (client.contentLength() > 0 && static_cast<uint64_t>(client.contentLength()) > maxBytes) {
            err = "file is too large";
        } else {
            FILE* file = fopen(tmpPath.c_str(), "wb");
            if (!file) {
                err = "could not open file on SD card";
            } else {
                uint64_t written = 0;
                ok = client.readBodyToFile(file, maxBytes, &written, &err);
                fflush(file);
                fclose(file);
                if (ok && written == 0) {
                    ok = false;
                    err = "downloaded file is empty";
                }
                if (ok) {
                    remove(finalPath.c_str());
                    if (rename(tmpPath.c_str(), finalPath.c_str()) != 0) {
                        ok = false;
                        err = "could not save file on SD card";
                    }
                }
                if (!ok) {
                    remove(tmpPath.c_str());
                }
            }
        }
    }

    std::string notice;
    if (ok) {
        notice = "\"" + item.title + "\" installed";
        LOG_INFO("online: installed %s '%s' as %s", kindName(item.kind), item.title.c_str(), finalPath.c_str());
    } else {
        notice = "Download failed: " + item.title;
        LOG_ERROR("online: download failed for %s '%s': %s", kindName(item.kind), item.id.c_str(), err.c_str());
    }

    mutexLock(&mutex_);
    downloading_ = false;
    downloadDone_ = true;
    downloadOk_ = ok;
    downloadMessage_ = ok ? finalPath : err;
    notice_ = notice;
    noticeError_ = !ok;
    mutexUnlock(&mutex_);
}

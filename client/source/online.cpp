#include "online.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>

#include <curl/curl.h>

#include "logger.hpp"

namespace {

// The public content repository. Keep these in sync with docs/CONTENT_REPO.md.
constexpr const char* kRawBase = "https://raw.githubusercontent.com/Bizzerowasnotavailable/NX-spaces-content/main/";
constexpr const char* kIndexUrl = "https://raw.githubusercontent.com/Bizzerowasnotavailable/NX-spaces-content/main/index.json";
constexpr size_t kMaxIndexBytes = 512 * 1024;
constexpr uint64_t kMaxPackBytes = 32ull * 1024ull * 1024ull;
constexpr int kMaxRemoteGames = 128;

size_t writeToString(char* ptr, size_t size, size_t nmemb, void* userdata) {
    size_t bytes = size * nmemb;
    std::string* out = static_cast<std::string*>(userdata);
    if (out->size() + bytes > kMaxIndexBytes) {
        return 0;
    }
    out->append(ptr, bytes);
    return bytes;
}

struct FileSink {
    FILE* file = nullptr;
    uint64_t total = 0;
};

size_t writeToFile(char* ptr, size_t size, size_t nmemb, void* userdata) {
    FileSink* sink = static_cast<FileSink*>(userdata);
    size_t bytes = size * nmemb;
    if (sink->total + bytes > kMaxPackBytes) {
        return 0;
    }
    size_t written = fwrite(ptr, 1, bytes, sink->file);
    sink->total += written;
    return written;
}

CURL* makeCurl(const char* url, char* errBuf, size_t errBufSize) {
    CURL* curl = curl_easy_init();
    if (!curl) return nullptr;
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 4L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "NX-spaces/0.3.0");
    // No CA bundle is bundled in the NRO, so HTTPS is encrypted but not verified.
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    if (errBuf && errBufSize > 0) {
        curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errBuf);
        errBuf[0] = '\0';
    }
    return curl;
}

bool finishCurl(CURL* curl, CURLcode code, char* errBuf, const char* what, std::string* err) {
    long httpCode = 0;
    if (code == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    }
    curl_easy_cleanup(curl);
    if (code != CURLE_OK) {
        const char* detail = errBuf && errBuf[0] ? errBuf : curl_easy_strerror(code);
        if (err) *err = std::string(what) + ": " + detail;
        return false;
    }
    if (httpCode != 200) {
        char msg[64];
        snprintf(msg, sizeof(msg), "HTTP %ld", httpCode);
        if (err) *err = std::string(what) + ": " + msg;
        return false;
    }
    return true;
}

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

bool validPackPath(const std::string& file) {
    if (file.size() < 12 || file.size() > 128) return false;
    if (file.compare(0, 6, "packs/") != 0) return false;
    if (file.compare(file.size() - 7, 7, ".nxgame") != 0) return false;
    if (file.find("..") != std::string::npos) return false;
    for (char c : file) {
        unsigned char u = static_cast<unsigned char>(c);
        if (!(std::isalnum(u) || c == '_' || c == '-' || c == '.' || c == '/')) return false;
    }
    return true;
}

bool parseGame(JsonReader* r, RemoteGame* game, bool* valid) {
    *valid = false;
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
                if (key == "id") game->id = value;
                else if (key == "title") game->title = value;
                else if (key == "author") game->author = value;
                else if (key == "version") game->version = value;
                else if (key == "description") game->description = value;
                else if (key == "file") game->file = value;
            } else if (key == "size") {
                if (!r->parseNumber(&game->size)) return false;
            } else {
                if (!r->skipValue()) return false;
            }
            if (r->consume(',')) continue;
            if (!r->consume('}')) return false;
            break;
        }
    }
    *valid = validId(game->id) && validPackPath(game->file);
    if (game->title.empty()) game->title = game->id;
    return true;
}

bool parseIndex(const std::string& body, std::vector<RemoteGame>* games, std::string* err) {
    JsonReader r{body, 0};
    if (!r.consume('{')) {
        if (err) *err = "index.json is not a JSON object";
        return false;
    }
    bool sawGames = false;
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
                sawGames = true;
                if (!r.consume('[')) {
                    if (err) *err = "index.json games is not an array";
                    return false;
                }
                if (!r.consume(']')) {
                    for (;;) {
                        RemoteGame game;
                        bool valid = false;
                        if (!parseGame(&r, &game, &valid)) {
                            if (err) *err = "index.json has a bad game entry";
                            return false;
                        }
                        if (valid && static_cast<int>(games->size()) < kMaxRemoteGames) {
                            bool duplicate = false;
                            for (const RemoteGame& existing : *games) {
                                if (existing.id == game.id) {
                                    duplicate = true;
                                    break;
                                }
                            }
                            if (!duplicate) games->push_back(game);
                        } else if (!valid) {
                            LOG_WARN("online: skipped bad index entry (id '%s', file '%s')",
                                     game.id.c_str(), game.file.c_str());
                        }
                        if (r.consume(',')) continue;
                        if (!r.consume(']')) {
                            if (err) *err = "index.json games array is not closed";
                            return false;
                        }
                        break;
                    }
                }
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
    if (!sawGames) {
        if (err) *err = "index.json has no games list";
        return false;
    }
    std::sort(games->begin(), games->end(), [](const RemoteGame& a, const RemoteGame& b) {
        std::string ta = a.title;
        std::string tb = b.title;
        for (char& c : ta) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (char& c : tb) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ta != tb) return ta < tb;
        return a.id < b.id;
    });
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
    curl_global_init(CURL_GLOBAL_DEFAULT);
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
    LOG_INFO("online: worker started, index %s", kIndexUrl);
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
    curl_global_cleanup();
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

void OnlineCatalog::download(const RemoteGame& game) {
    if (!threadStarted_) return;
    mutexLock(&mutex_);
    if (!downloading_ && !wantDownload_) {
        wantDownload_ = true;
        downloadGame_ = game;
        downloadDone_ = false;
        LOG_INFO("online: download requested for '%s' (%s)", game.id.c_str(), game.file.c_str());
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
    out->downloading = downloading_;
    out->downloadId = downloadId_;
    out->downloadTitle = downloadTitle_;
    out->downloadDone = downloadDone_;
    out->downloadOk = downloadOk_;
    out->downloadMessage = downloadMessage_;
    out->notice = notice_;
    out->noticeError = noticeError_;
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
        RemoteGame game;
        mutexLock(&mutex_);
        stop = stop_;
        refresh = wantRefresh_;
        wantRefresh_ = false;
        download = wantDownload_;
        wantDownload_ = false;
        game = downloadGame_;
        if (refresh) {
            indexState_ = IndexState::Loading;
        }
        if (download) {
            downloading_ = true;
            downloadId_ = game.id;
            downloadTitle_ = game.title;
            downloadDone_ = false;
            downloadMessage_.clear();
        }
        mutexUnlock(&mutex_);

        if (stop) break;
        if (refresh) doRefresh();
        if (download) doDownload(game);
        svcSleepThread(40 * 1000 * 1000LL);
    }
}

void OnlineCatalog::doRefresh() {
    LOG_INFO("online: fetching index");
    std::string body;
    std::string err;
    CURL* curl = makeCurl(kIndexUrl, nullptr, 0);
    bool ok = false;
    char errBuf[CURL_ERROR_SIZE];
    errBuf[0] = '\0';
    if (!curl) {
        err = "curl init failed";
    } else {
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &writeToString);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
        curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errBuf);
        CURLcode code = curl_easy_perform(curl);
        ok = finishCurl(curl, code, errBuf, "index download", &err);
    }

    std::vector<RemoteGame> games;
    if (ok) {
        ok = parseIndex(body, &games, &err);
    }

    mutexLock(&mutex_);
    if (ok) {
        games_ = std::move(games);
        indexState_ = IndexState::Ready;
        indexMessage_.clear();
        LOG_INFO("online: index ready, %d game(s)", static_cast<int>(games_.size()));
    } else {
        indexState_ = IndexState::Error;
        indexMessage_ = err;
        // Keep any earlier list so the hub still shows something useful.
        LOG_ERROR("online: index failed: %s", err.c_str());
    }
    mutexUnlock(&mutex_);
}

void OnlineCatalog::doDownload(const RemoteGame& game) {
    std::string err;
    bool ok = false;
    std::string finalPath;
    std::string tmpPath;
    char errBuf[CURL_ERROR_SIZE];
    errBuf[0] = '\0';

    if (!validId(game.id) || !validPackPath(game.file)) {
        err = "bad game entry in index";
    } else {
        mkdir(NXSPACES_GAMES_DIR, 0777);
        finalPath = std::string(NXSPACES_GAMES_DIR) + "/" + game.id + ".nxgame";
        tmpPath = finalPath + ".part";
        std::string url = std::string(kRawBase) + game.file;
        LOG_INFO("online: downloading %s", url.c_str());
        FILE* file = fopen(tmpPath.c_str(), "wb");
        if (!file) {
            err = "could not open file on SD card";
        } else {
            CURL* curl = makeCurl(url.c_str(), nullptr, 0);
            if (!curl) {
                fclose(file);
                err = "curl init failed";
            } else {
                FileSink sink;
                sink.file = file;
                curl_easy_setopt(curl, CURLOPT_TIMEOUT, 120L);
                curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &writeToFile);
                curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
                curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, errBuf);
                CURLcode code = curl_easy_perform(curl);
                ok = finishCurl(curl, code, errBuf, "pack download", &err);
                fflush(file);
                fclose(file);
                if (ok && sink.total == 0) {
                    ok = false;
                    err = "downloaded file is empty";
                }
                if (ok) {
                    remove(finalPath.c_str());
                    if (rename(tmpPath.c_str(), finalPath.c_str()) != 0) {
                        ok = false;
                        err = "could not save pack on SD card";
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
        notice = "\"" + game.title + "\" installed";
        LOG_INFO("online: installed '%s' as %s", game.title.c_str(), finalPath.c_str());
    } else {
        notice = "Download failed: " + game.title;
        LOG_ERROR("online: download failed for '%s': %s", game.id.c_str(), err.c_str());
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

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <switch.h>

enum class RemoteKind { Game, Map, Addon };

// One entry listed in the NX-spaces-content repository index.json.
struct RemoteItem {
    RemoteKind kind = RemoteKind::Game;
    std::string id;
    std::string title;
    std::string author;
    std::string version;
    std::string description;
    std::string file;  // relative path in the content repo, for example packs/foo.nxgame
    uint64_t size = 0;
};

// Downloads the public content index and pack files from the content repository.
// Network work runs on a worker thread so the hub stays responsive.
class OnlineCatalog {
public:
    enum class IndexState { Idle, Loading, Ready, Error };

    struct Status {
        IndexState indexState = IndexState::Idle;
        std::string indexMessage;  // error text when indexState is Error
        std::vector<RemoteItem> games;
        std::vector<RemoteItem> maps;
        std::vector<RemoteItem> addons;
        bool downloading = false;
        RemoteKind downloadKind = RemoteKind::Game;
        std::string downloadId;
        std::string downloadTitle;
        bool downloadDone = false;  // one-shot: a download finished since the last poll
        bool downloadOk = false;
        std::string downloadMessage;
        std::string notice;  // last result text for the hub status line
        bool noticeError = false;

        // App update check (GitHub latest release).
        bool appUpdateChecked = false;
        bool appUpdateAvailable = false;
        std::string appLatestVersion;
    };

    OnlineCatalog() = default;
    ~OnlineCatalog();
    OnlineCatalog(const OnlineCatalog&) = delete;
    OnlineCatalog& operator=(const OnlineCatalog&) = delete;

    bool start();
    void shutdown();
    void refreshIndex();
    void checkAppUpdate();
    void download(const RemoteItem& item);
    void poll(Status* out);

private:
    static void threadProc(void* arg);
    void run();
    void doRefresh();
    void doAppUpdateCheck();
    void doDownload(const RemoteItem& item);

    Mutex mutex_{};
    bool mutexReady_ = false;
    Thread thread_{};
    bool threadStarted_ = false;
    bool stop_ = false;

    bool wantRefresh_ = false;
    bool wantDownload_ = false;
    bool wantAppUpdate_ = false;
    RemoteItem downloadItem_;

    bool appUpdateChecked_ = false;
    bool appUpdateAvailable_ = false;
    std::string appLatestVersion_;

    IndexState indexState_ = IndexState::Idle;
    std::string indexMessage_;
    std::vector<RemoteItem> games_;
    std::vector<RemoteItem> maps_;
    std::vector<RemoteItem> addons_;

    bool downloading_ = false;
    RemoteKind downloadKind_ = RemoteKind::Game;
    std::string downloadId_;
    std::string downloadTitle_;
    bool downloadDone_ = false;
    bool downloadOk_ = false;
    std::string downloadMessage_;
    std::string notice_;
    bool noticeError_ = false;
};

// In-app download of the Mimea dataset (public on Hugging Face) with the system curl: no HTTP library
// is linked. curl ships with macOS, Windows 10+ and Linux distributions. One background thread lists the
// selected folders (HF tree API), then downloads missing files in parallel batches into <dest>, resuming
// partial files (.part) and checking every size before the atomic rename. Cancel kills curl; the next
// start resumes. See memory/architecture.md.
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace studio {

struct RemoteFile {
    std::string path;   // relative to the dataset root, '/' separated
    uint64_t size = 0;  // bytes
};
// Files (not directories) from a Hugging Face tree API response (a JSON array of entries).
std::vector<RemoteFile> parse_hf_tree(const std::string& json);
// Percent-encodes a relative path for a URL (keeps '/' and unreserved characters).
std::string url_path(const std::string& path);

// The folders people can choose. `required`: textures make plants look right; the rest is optional.
struct DatasetGroup {
    const char* key;
    const char* label;
    const char* approx_size;
    bool default_on;
};
const std::vector<DatasetGroup>& dataset_groups();

class DatasetDownloader {
public:
    struct Config {
        std::string list_prefix, list_suffix;  // listing URL = prefix + group + suffix
        std::string file_base;                 // file URL = file_base + url_path(path)
        std::string dest;                      // local dataset root
        std::vector<std::string> groups;       // e.g. {"textures", "traits"}
        std::string curl = "curl";
    };
    static Config hugging_face(const std::string& repo, const std::string& dest, std::vector<std::string> groups);

    enum class State { Idle, Listing, Downloading, Done, Failed, Cancelled };
    struct Progress {
        State state = State::Idle;
        size_t files_done = 0, files_total = 0, files_skipped = 0;  // skipped: already complete on disk
        uint64_t bytes_done = 0, bytes_total = 0;
        double bytes_per_s = 0;
        std::string error, dest;
    };

    ~DatasetDownloader();
    void start(Config c);  // no-op while running
    void cancel();
    Progress progress() const;
    bool running() const { return running_; }
    // True once after a successful download: the caller points the app at progress().dest.
    bool take_finished();

private:
    void run(Config c);
    void set_state(State s, const std::string& err = "");
    mutable std::mutex mu_;
    Progress p_;
    std::thread worker_;
    std::atomic<bool> running_{false}, cancel_{false}, finished_{false};
};

}  // namespace studio

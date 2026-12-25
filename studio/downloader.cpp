#include "downloader.h"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "log.h"
#include "platform.h"

namespace fs = std::filesystem;

namespace studio {

std::vector<RemoteFile> parse_hf_tree(const std::string& j) {
    // Minimal scanner for [{"type":"file","path":"...","size":N,"lfs":{...}}, ...]: keys of the top-level
    // objects only (depth 2); nested objects (lfs, security) are skipped. No JSON library needed.
    std::vector<RemoteFile> out;
    int depth = 0;
    bool want_value = false;
    std::string key, type, path;
    uint64_t size = 0;
    for (size_t i = 0; i < j.size(); ++i) {
        const char c = j[i];
        if (c == '"') {
            std::string s;
            for (++i; i < j.size() && j[i] != '"'; ++i) {
                if (j[i] == '\\' && i + 1 < j.size()) {
                    ++i;
                    s += j[i] == 'n' ? '\n' : j[i] == 't' ? '\t' : j[i];
                } else {
                    s += j[i];
                }
            }
            if (depth == 2) {
                if (want_value) {
                    if (key == "type") type = s;
                    else if (key == "path") path = s;
                    want_value = false;
                } else {
                    key = s;
                }
            }
        } else if (c == '{' || c == '[') {
            ++depth;
            if (depth == 2 && c == '{') type.clear(), path.clear(), size = 0;
            want_value = false;
        } else if (c == '}' || c == ']') {
            if (depth == 2 && c == '}' && type == "file" && !path.empty()) out.push_back({path, size});
            --depth;
        } else if (c == ':' && depth == 2) {
            want_value = true;
        } else if (c == ',' && depth == 2) {
            want_value = false;
        } else if (depth == 2 && want_value && std::isdigit(static_cast<unsigned char>(c))) {
            uint64_t v = 0;
            for (; i < j.size() && std::isdigit(static_cast<unsigned char>(j[i])); ++i) v = v * 10 + uint64_t(j[i] - '0');
            --i;
            if (key == "size") size = v;
            want_value = false;
        }
    }
    return out;
}

std::string url_path(const std::string& path) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : path) {
        if (std::isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') out += char(c);
        else out += '%', out += hex[c >> 4], out += hex[c & 15];
    }
    return out;
}

const std::vector<DatasetGroup>& dataset_groups() {
    static const std::vector<DatasetGroup> g = {
        {"textures", "Bark and leaf textures (needed for realistic plants)", "~110 MB", true},
        {"traits", "Tree trait data (Tallo, BAAD)", "~50 MB", false},
        {"scans", "Oak scan sample (TLS point clouds)", "~170 MB", false},
        {"assets", "Pre-built plants: every preset as .glb with LODs", "~880 MB", false},
    };
    return g;
}

DatasetDownloader::Config DatasetDownloader::hugging_face(const std::string& repo, const std::string& dest, std::vector<std::string> groups) {
    Config c;
    c.list_prefix = "https://huggingface.co/api/datasets/" + repo + "/tree/main/";
    c.list_suffix = "?recursive=true";
    c.file_base = "https://huggingface.co/datasets/" + repo + "/resolve/main/";
    c.dest = dest;
    c.groups = std::move(groups);
    return c;
}

DatasetDownloader::~DatasetDownloader() {
    cancel();
    if (worker_.joinable()) worker_.join();
}

void DatasetDownloader::start(Config c) {
    if (running_) return;
    if (worker_.joinable()) worker_.join();
    cancel_ = false;
    finished_ = false;
    running_ = true;
    {
        std::lock_guard<std::mutex> lk(mu_);
        p_ = Progress{};
        p_.state = State::Listing;
        p_.dest = c.dest;
    }
    worker_ = std::thread([this, c = std::move(c)] { run(c); });
}

void DatasetDownloader::cancel() { cancel_ = true; }

DatasetDownloader::Progress DatasetDownloader::progress() const {
    std::lock_guard<std::mutex> lk(mu_);
    return p_;
}

bool DatasetDownloader::take_finished() { return finished_.exchange(false); }

void DatasetDownloader::set_state(State s, const std::string& err) {
    std::lock_guard<std::mutex> lk(mu_);
    p_.state = s;
    p_.error = err;
}

void DatasetDownloader::run(Config c) {
    auto fail = [&](const std::string& e) {
        set_state(cancel_ ? State::Cancelled : State::Failed, cancel_ ? "" : e);
        if (!cancel_) MIMEA_LOG_ERROR("dataset download: %s", e.c_str());
        running_ = false;
    };
    std::error_code ec;
    const fs::path dest(c.dest), work = dest / ".mimea-download";
    fs::create_directories(work, ec);
    if (ec) return fail("cannot create " + work.string() + ": " + ec.message());
    auto keep_going = [&] { return !cancel_.load(); };

    // 1. List the selected folders.
    std::vector<RemoteFile> files;
    for (const std::string& g : c.groups) {
        // Never trust curl's exit code alone: with --retry, curl 8.14 exits 0 after some failed transfers.
        // A listing counts only if a fresh file arrived and names at least one file.
        const fs::path list = work / (g + ".json");
        fs::remove(list, ec);
        std::string err;
        const int rc = run_process({c.curl, "--fail", "--silent", "--show-error", "--location", "--retry", "3", "-o", list.string(),
                                    c.list_prefix + g + c.list_suffix},
                                   keep_going, err);
        if (rc != 0) return fail(rc < 0 ? err : "listing " + g + " failed (curl exit " + std::to_string(rc) + ")");
        std::ifstream f(list, std::ios::binary);
        if (!f) return fail("listing " + g + " failed (no response)");
        std::stringstream ss;
        ss << f.rdbuf();
        std::vector<RemoteFile> got = parse_hf_tree(ss.str());
        if (got.empty()) return fail("listing " + g + " returned no files");
        for (RemoteFile& r : got) {
            // The server names the files: accept only plain relative paths inside the folder that was asked for.
            const fs::path rel(r.path);
            bool safe = r.path.rfind(g + "/", 0) == 0 && r.path.find_first_of("\\:") == std::string::npos;
            for (const fs::path& part : rel) safe = safe && part != "..";
            if (!safe) return fail("the listing of " + g + " names an unsafe path: " + r.path);
            files.push_back(std::move(r));
        }
    }
    if (files.empty()) return fail("the dataset listing is empty");

    // 2. Plan: skip files already complete on disk (resume after cancel or a failed run).
    std::vector<RemoteFile> todo;
    {
        std::lock_guard<std::mutex> lk(mu_);
        p_.state = State::Downloading;
        p_.files_total = files.size();
        for (const RemoteFile& f : files) {
            p_.bytes_total += f.size;
            const fs::path local = dest / fs::path(f.path);
            if (fs::is_regular_file(local, ec) && fs::file_size(local, ec) == f.size) {
                ++p_.files_done, ++p_.files_skipped, p_.bytes_done += f.size;
            } else {
                todo.push_back(f);
            }
        }
    }
    MIMEA_LOG_INFO("dataset download: %zu files to fetch into %s", todo.size(), c.dest.c_str());

    // 3. Download in parallel batches; progress counts the growing .part files.
    const auto t0 = std::chrono::steady_clock::now();
    uint64_t done_bytes = 0;  // bytes completed in this run (for the speed estimate)
    constexpr size_t kBatch = 12;
    for (size_t b = 0; b < todo.size(); b += kBatch) {
        const size_t e = std::min(todo.size(), b + kBatch);
        std::vector<std::string> args{c.curl, "--fail", "--silent", "--show-error", "--location", "--retry", "3", "--retry-delay", "2",
                                      "--create-dirs", "--parallel", "--parallel-max", "4", "--continue-at", "-"};
        for (size_t i = b; i < e; ++i) {
            args.push_back("-o");
            args.push_back((dest / fs::path(todo[i].path + ".part")).string());
            args.push_back(c.file_base + url_path(todo[i].path));
        }
        uint64_t base_done = 0;
        {
            std::lock_guard<std::mutex> lk(mu_);
            base_done = p_.bytes_done;
        }
        auto poll = [&] {
            uint64_t partial = 0;
            std::error_code pe;
            for (size_t i = b; i < e; ++i) {
                const fs::path part = dest / fs::path(todo[i].path + ".part");
                if (fs::exists(part, pe)) partial += fs::file_size(part, pe);
            }
            const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::lock_guard<std::mutex> lk(mu_);
            p_.bytes_done = base_done + partial;
            p_.bytes_per_s = secs > 0.5 ? double(done_bytes + partial) / secs : 0.0;
            return !cancel_.load();
        };
        std::string err;
        const int rc = run_process(args, poll, err);
        if (rc != 0) return fail(rc < 0 ? err : "download failed (curl exit " + std::to_string(rc) + "); start again to resume");
        for (size_t i = b; i < e; ++i) {  // verify sizes, then move into place atomically
            const fs::path part = dest / fs::path(todo[i].path + ".part"), final_path = dest / fs::path(todo[i].path);
            const uint64_t got = fs::exists(part, ec) ? fs::file_size(part, ec) : 0;
            if (got != todo[i].size) {
                fs::remove(part, ec);
                return fail(todo[i].path + ": got " + std::to_string(got) + " bytes, expected " + std::to_string(todo[i].size));
            }
            fs::rename(part, final_path, ec);
            if (ec) return fail("cannot move " + final_path.string() + ": " + ec.message());
            done_bytes += todo[i].size;
            std::lock_guard<std::mutex> lk(mu_);
            ++p_.files_done;
        }
        std::lock_guard<std::mutex> lk(mu_);
        p_.bytes_done = base_done;
        for (size_t i = b; i < e; ++i) p_.bytes_done += todo[i].size;
    }
    fs::remove_all(work, ec);
    MIMEA_LOG_INFO("dataset download: done (%zu files, %zu already present)", files.size(), progress().files_skipped);
    set_state(State::Done);
    finished_ = true;
    running_ = false;
}

}  // namespace studio

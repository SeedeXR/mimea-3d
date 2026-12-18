#include "platform.h"

#include <filesystem>

#include "log.h"

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char** environ;
#endif

namespace studio {

bool reveal_in_file_manager(const std::string& path, std::string& err) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(path, ec)) return err = "not found: " + path, false;
#if defined(_WIN32)
    const std::wstring arg = L"/select,\"" + fs::path(path).wstring() + L"\"";
    const auto rc = reinterpret_cast<intptr_t>(ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL));
    if (rc <= 32) return err = "explorer failed (" + std::to_string(rc) + ")", false;
    return true;
#else
#if defined(__APPLE__)
    const std::string tool = "open";
    std::string a1 = "-R", a2 = path;  // -R: reveal (select) in Finder
    char* argv[] = {const_cast<char*>(tool.c_str()), a1.data(), a2.data(), nullptr};
#else
    const std::string tool = "xdg-open";
    std::string dir = fs::is_directory(path, ec) ? path : fs::path(path).parent_path().string();
    char* argv[] = {const_cast<char*>(tool.c_str()), dir.data(), nullptr};
#endif
    pid_t pid = 0;
    const int rc = posix_spawnp(&pid, tool.c_str(), nullptr, nullptr, argv, environ);
    if (rc != 0) return err = tool + " could not start (" + std::to_string(rc) + ")", false;
    int status = 0;
    waitpid(pid, &status, 0);  // `open`/`xdg-open` return immediately after handing off
    MIMEA_LOG_INFO("revealed %s", path.c_str());
    return true;
#endif
}

namespace {
bool spawn(const char* tool, std::vector<std::string> args, std::string& err) {
#if defined(_WIN32)
    (void)tool, (void)args;
    return err = "not supported", false;
#else
    std::vector<char*> argv{const_cast<char*>(tool)};
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    pid_t pid = 0;
    const int rc = posix_spawnp(&pid, tool, nullptr, nullptr, argv.data(), environ);
    if (rc != 0) return err = std::string(tool) + " could not start (" + std::to_string(rc) + ")", false;
    int status = 0;
    waitpid(pid, &status, 0);
    return true;
#endif
}
}  // namespace

bool open_url(const std::string& url, std::string& err) {
    if (url.rfind("https://", 0) != 0) return err = "only https:// links are opened", false;
#if defined(_WIN32)
    const std::wstring w(url.begin(), url.end());  // ASCII URLs only (our own constants)
    const auto rc = reinterpret_cast<intptr_t>(ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    if (rc <= 32) return err = "browser failed (" + std::to_string(rc) + ")", false;
    return true;
#elif defined(__APPLE__)
    return spawn("open", {url}, err);
#else
    return spawn("xdg-open", {url}, err);
#endif
}

#if !defined(__APPLE__)
void mac_install_open_handler(std::vector<std::string>*) {}
void mac_set_dock_icon(const std::string&) {}
#endif

}  // namespace studio

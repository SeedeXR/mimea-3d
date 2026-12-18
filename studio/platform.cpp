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

}  // namespace studio

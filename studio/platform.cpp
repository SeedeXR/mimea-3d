#include "platform.h"

#include <chrono>
#include <filesystem>
#include <thread>

#include "log.h"

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#else
#include <spawn.h>
#include <csignal>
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

int run_process(const std::vector<std::string>& args, const std::function<bool()>& poll, std::string& err) {
    if (args.empty()) return err = "no program", -1;
#if defined(_WIN32)
    // CreateProcess takes one command line: quote every argument (ours never contain quotes).
    std::wstring cmd;
    for (const std::string& a : args) {
        const std::wstring w = std::filesystem::path(a).wstring();  // UTF-8 -> UTF-16
        cmd += (cmd.empty() ? L"\"" : L" \"") + w + L"\"";
    }
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return err = args[0] + " could not start (error " + std::to_string(GetLastError()) + ")", -1;
    CloseHandle(pi.hThread);
    int rc = -1;
    while (true) {
        if (WaitForSingleObject(pi.hProcess, 150) == WAIT_OBJECT_0) {
            DWORD code = 1;
            GetExitCodeProcess(pi.hProcess, &code);
            rc = int(code);
            break;
        }
        if (poll && !poll()) {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 5000);
            err = "cancelled";
            break;
        }
    }
    CloseHandle(pi.hProcess);
    return rc;
#else
    std::vector<char*> argv;
    std::vector<std::string> copy(args);
    for (std::string& a : copy) argv.push_back(a.data());
    argv.push_back(nullptr);
    pid_t pid = 0;
    if (const int e = posix_spawnp(&pid, argv[0], nullptr, nullptr, argv.data(), environ); e != 0)
        return err = args[0] + " could not start (" + std::to_string(e) + ")", -1;
    while (true) {
        int status = 0;
        const pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : (err = args[0] + " was killed", -1);
        if (r < 0) return err = "waitpid failed", -1;
        if (poll && !poll()) {
            kill(pid, SIGTERM);
            waitpid(pid, &status, 0);
            return err = "cancelled", -1;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }
#endif
}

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

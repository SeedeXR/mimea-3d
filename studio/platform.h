// OS integration behind small interfaces: native file dialogs (NFD in the app, fakes in tests) and
// "reveal in file manager". UI code only sees these, so it stays testable headless.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace studio {

class FileDialogs {
public:
    virtual ~FileDialogs() = default;
    // Each returns the chosen path, or nullopt when cancelled. Errors are logged by the implementation.
    virtual std::optional<std::string> open_preset(const std::string& start_dir) = 0;
    virtual std::optional<std::string> save_preset(const std::string& start_dir, const std::string& default_name) = 0;
    virtual std::optional<std::string> pick_folder(const std::string& start_dir) = 0;
};

// Shows `path` in Finder / Explorer / the desktop file manager. Spawns without a shell (no injection).
bool reveal_in_file_manager(const std::string& path, std::string& err);
// Runs a program (looked up on PATH) with arguments, without a shell. Calls `poll` about every 150 ms
// while it runs; when poll returns false the process is terminated (cancel). Returns the exit code,
// or -1 when it could not start / was cancelled (err says which).
int run_process(const std::vector<std::string>& argv, const std::function<bool()>& poll, std::string& err);

// Opens an https:// URL in the default browser (other schemes are refused).
bool open_url(const std::string& url, std::string& err);

// macOS only (no-ops elsewhere), implemented in platform_mac.mm:
// - files opened from Finder (double-click on a .mimea, drag onto the Dock icon) are appended to *sink;
//   call before glfwInit so launch-time documents are caught.
// - the Dock icon for unbundled development runs (a bundled app uses Info.plist).
void mac_install_open_handler(std::vector<std::string>* sink);
void mac_set_dock_icon(const std::string& png_path);

}  // namespace studio

// OS integration behind small interfaces: native file dialogs (NFD in the app, fakes in tests) and
// "reveal in file manager". UI code only sees these, so it stays testable headless.
#pragma once
#include <optional>
#include <string>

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

}  // namespace studio

// Native file dialogs via nativefiledialog-extended (zlib): Cocoa on macOS, IFileDialog on Windows,
// xdg-desktop-portal on Linux. Linked into the app only; tests use fakes.
#include "dialogs_native.h"

#include <nfd.h>

#include "log.h"

namespace studio {
namespace {
std::optional<std::string> take(nfdresult_t r, nfdu8char_t* out, const char* what) {
    if (r == NFD_OKAY) {
        std::string s(out);
        NFD_FreePathU8(out);
        return s;
    }
    if (r == NFD_ERROR) MIMEA_LOG_ERROR("%s dialog: %s", what, NFD_GetError());
    return std::nullopt;  // NFD_CANCEL: user closed the dialog
}
const nfdu8filteritem_t kOpenFilter[] = {{"Mimea project or preset", "mimea,species"}};
const nfdu8filteritem_t kSaveProject[] = {{"Mimea project", "mimea"}, {"Mimea preset", "species"}};
const nfdu8filteritem_t kSavePreset[] = {{"Mimea preset", "species"}, {"Mimea project", "mimea"}};
}  // namespace

NativeDialogs::NativeDialogs() {
    ok_ = NFD_Init() == NFD_OKAY;
    if (!ok_) MIMEA_LOG_WARN("native dialogs unavailable (%s): falling back to in-app dialogs", NFD_GetError());
}
NativeDialogs::~NativeDialogs() {
    if (ok_) NFD_Quit();
}
std::optional<std::string> NativeDialogs::open_preset(const std::string& start) {
    nfdu8char_t* out = nullptr;
    return take(NFD_OpenDialogU8(&out, kOpenFilter, 1, start.empty() ? nullptr : start.c_str()), out, "open");
}
std::optional<std::string> NativeDialogs::save_preset(const std::string& start, const std::string& name) {
    nfdu8char_t* out = nullptr;
    const bool project = name.size() >= 6 && name.compare(name.size() - 6, 6, ".mimea") == 0;  // first filter = default type
    return take(NFD_SaveDialogU8(&out, project ? kSaveProject : kSavePreset, 2, start.empty() ? nullptr : start.c_str(), name.c_str()), out, "save");
}
std::optional<std::string> NativeDialogs::pick_folder(const std::string& start) {
    nfdu8char_t* out = nullptr;
    return take(NFD_PickFolderU8(&out, start.empty() ? nullptr : start.c_str()), out, "folder");
}

}  // namespace studio

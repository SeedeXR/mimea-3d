#pragma once
#include "platform.h"

namespace studio {
class NativeDialogs final : public FileDialogs {
public:
    NativeDialogs();
    ~NativeDialogs() override;
    bool ok() const { return ok_; }
    std::optional<std::string> open_preset(const std::string& start_dir) override;
    std::optional<std::string> save_preset(const std::string& start_dir, const std::string& default_name) override;
    std::optional<std::string> pick_folder(const std::string& start_dir) override;

private:
    bool ok_ = false;
};
}  // namespace studio

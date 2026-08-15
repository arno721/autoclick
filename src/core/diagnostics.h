#pragma once

#include "core/v2_model.h"

#include <filesystem>
#include <string>
#include <vector>

namespace autoclicker::v2 {

struct DiagnosticCheck {
    std::string id;
    bool passed{false};
    std::string message;
};

struct DiagnosticReport {
    std::vector<DiagnosticCheck> checks;
    bool passed() const noexcept;
    std::string to_text() const;
};

DiagnosticReport run_diagnostics(const ConfigV2& config,
                                 const std::filesystem::path& config_path = {});

} // namespace autoclicker::v2

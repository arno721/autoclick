#pragma once

#include "core/v2_model.h"

#include <string>
#include <vector>

namespace autoclicker::v2 {

struct ValidationIssue {
    std::string path;
    std::string message;
};

std::vector<ValidationIssue> validate(const ActionGraph& graph);
std::vector<ValidationIssue> validate(const ProfileV2& profile);
std::vector<ValidationIssue> validate(const ConfigV2& config);

} // namespace autoclicker::v2


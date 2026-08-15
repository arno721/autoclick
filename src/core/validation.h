#pragma once

#include "core/model.h"

#include <string>
#include <vector>

namespace autoclicker {

struct ValidationIssue {
    std::string path;
    std::string message;
};

std::vector<ValidationIssue> validate(const AppConfig& config);
std::vector<ValidationIssue> validate(const Profile& profile);

} // namespace autoclicker


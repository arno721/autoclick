#include "core/diagnostics.h"

#include "core/feature_catalog.h"
#include "core/v2_validation.h"

#include <filesystem>
#include <sstream>

namespace autoclicker::v2 {

bool DiagnosticReport::passed() const noexcept {
    for (const auto& check : checks) if (!check.passed) return false;
    return true;
}

std::string DiagnosticReport::to_text() const {
    std::ostringstream output;
    for (const auto& check : checks) {
        output << (check.passed ? "PASS " : "FAIL ") << check.id << ": " << check.message << '\n';
    }
    output << "summary: " << (passed() ? "passed" : "failed") << " (" << checks.size() << " checks)\n";
    return output.str();
}

DiagnosticReport run_diagnostics(const ConfigV2& config, const std::filesystem::path& config_path) {
    DiagnosticReport report;
    const auto issues = validate(config);
    report.checks.push_back({"config.validation", issues.empty(),
                             issues.empty() ? "schema v2 and graph validation passed"
                                             : issues.front().path + ": " + issues.front().message});
    report.checks.push_back({"feature.catalog", kFeatureCatalog.size() == 100,
                             std::to_string(kFeatureCatalog.size()) + " catalog entries"});
    std::size_t enabled = 0;
    for (const auto& feature : kFeatureCatalog) {
        const auto found = config.features.find(std::string(feature.id));
        if (found != config.features.end() && found->second.enabled) ++enabled;
    }
    report.checks.push_back({"feature.defaults", config.features.size() >= 100,
                             std::to_string(enabled) + "/100 features enabled"});
    report.checks.push_back({"config.path", config_path.empty() || std::filesystem::exists(config_path),
                             config_path.empty() ? "portable path not supplied" : config_path.string()});
    report.checks.push_back({"profiles", !config.profiles.empty(),
                             std::to_string(config.profiles.size()) + " profile(s)"});
    return report;
}

} // namespace autoclicker::v2

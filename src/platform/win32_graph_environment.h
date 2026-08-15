#pragma once

#include "core/graph_engine.h"
#include "core/target_services.h"
#include "platform/win32_target.h"
#include "platform/win32_vision.h"

#include <filesystem>

namespace autoclicker::v2 {

class Win32GraphEnvironment final : public IGraphEnvironment {
public:
    explicit Win32GraphEnvironment(std::filesystem::path output_directory = {});

    Result<bool> evaluate_condition(const std::string& expression,
                                    const VariableTable& variables) override;
    Result<void> window_operation(const TargetSelector& target,
                                  const NodePayload& payload) override;
    Result<void> capture_screenshot(const TargetSelector& target,
                                    const NodePayload& payload) override;
    void notify(std::string_view title, std::string_view message) override;
    void log(std::string_view message) override;

    Win32TargetResolver& target_resolver() noexcept { return target_; }
    Win32VisionProvider& vision_provider() noexcept { return vision_; }

private:
    std::filesystem::path output_directory_;
    Win32TargetResolver target_;
    Win32VisionProvider vision_;
    ConditionEvaluator conditions_;
};

} // namespace autoclicker::v2

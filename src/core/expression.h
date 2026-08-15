#pragma once

#include "core/result.h"
#include "core/v2_model.h"

#include <string>
#include <variant>

namespace autoclicker::v2 {

using ExpressionValue = std::variant<double, bool, std::string>;

Result<ExpressionValue> evaluate_expression(const std::string& expression,
                                            const VariableTable& variables);
Result<bool> evaluate_condition(const std::string& expression,
                                const VariableTable& variables);
std::string expression_to_string(const ExpressionValue& value);

} // namespace autoclicker::v2


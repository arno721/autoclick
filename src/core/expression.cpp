#include "core/expression.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace autoclicker::v2 {
namespace {

std::string trim(std::string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

bool is_number(const std::string& text) {
    if (text.empty()) return false;
    char* end = nullptr;
    std::strtod(text.c_str(), &end);
    return end == text.c_str() + text.size();
}

bool is_truthy(const ExpressionValue& value) {
    if (const auto* number = std::get_if<double>(&value)) return *number != 0.0;
    if (const auto* boolean = std::get_if<bool>(&value)) return *boolean;
    return !std::get<std::string>(value).empty();
}

Result<ExpressionValue> atom(const std::string& source, const VariableTable& variables) {
    const auto text = trim(source);
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
        return Result<ExpressionValue>::success(text.substr(1, text.size() - 2));
    }
    if (text == "true") return Result<ExpressionValue>::success(true);
    if (text == "false") return Result<ExpressionValue>::success(false);
    if (is_number(text)) return Result<ExpressionValue>::success(std::stod(text));
    const auto found = variables.find(text);
    if (found != variables.end()) {
        if (found->second == "true") return Result<ExpressionValue>::success(true);
        if (found->second == "false") return Result<ExpressionValue>::success(false);
        if (is_number(found->second)) return Result<ExpressionValue>::success(std::stod(found->second));
        return Result<ExpressionValue>::success(found->second);
    }
    return Result<ExpressionValue>::failure("unknown expression value: " + text);
}

std::size_t find_operator(const std::string& text, const std::string& op) {
    bool quoted = false;
    for (std::size_t i = 0; i + op.size() <= text.size(); ++i) {
        if (text[i] == '"') quoted = !quoted;
        if (!quoted && text.compare(i, op.size(), op) == 0) return i;
    }
    return std::string::npos;
}

} // namespace

Result<ExpressionValue> evaluate_expression(const std::string& expression,
                                            const VariableTable& variables) {
    const auto text = trim(expression);
    for (const auto& op : {std::string("+"), std::string("-"), std::string("*"), std::string("/")}) {
        const auto position = find_operator(text, op);
        if (position != std::string::npos && position > 0) {
            const auto left = evaluate_expression(text.substr(0, position), variables);
            const auto right = evaluate_expression(text.substr(position + op.size()), variables);
            if (!left || !right) return Result<ExpressionValue>::failure("invalid arithmetic expression");
            if (!std::holds_alternative<double>(left.value()) || !std::holds_alternative<double>(right.value())) {
                return Result<ExpressionValue>::failure("arithmetic operands must be numeric");
            }
            const auto a = std::get<double>(left.value());
            const auto b = std::get<double>(right.value());
            if (op == "/" && b == 0.0) return Result<ExpressionValue>::failure("division by zero");
            if (op == "+") return Result<ExpressionValue>::success(a + b);
            if (op == "-") return Result<ExpressionValue>::success(a - b);
            if (op == "*") return Result<ExpressionValue>::success(a * b);
            return Result<ExpressionValue>::success(a / b);
        }
    }
    return atom(text, variables);
}

Result<bool> evaluate_condition(const std::string& expression,
                                const VariableTable& variables) {
    const auto text = trim(expression);
    for (const auto& op : {std::string("||"), std::string("&&")}) {
        const auto position = find_operator(text, op);
        if (position != std::string::npos) {
            const auto left = evaluate_condition(text.substr(0, position), variables);
            const auto right = evaluate_condition(text.substr(position + op.size()), variables);
            if (!left || !right) return Result<bool>::failure("invalid logical expression");
            return op == "&&" ? Result<bool>::success(left.value() && right.value())
                              : Result<bool>::success(left.value() || right.value());
        }
    }
    if (!text.empty() && text.front() == '!') {
        const auto result = evaluate_condition(text.substr(1), variables);
        return result ? Result<bool>::success(!result.value()) : result;
    }
    for (const auto& op : {std::string("=="), std::string("!="), std::string(">="),
                           std::string("<="), std::string(">"), std::string("<")}) {
        const auto position = find_operator(text, op);
        if (position != std::string::npos) {
            const auto left = evaluate_expression(text.substr(0, position), variables);
            const auto right = evaluate_expression(text.substr(position + op.size()), variables);
            if (!left || !right) return Result<bool>::failure("invalid comparison");
            if (std::holds_alternative<double>(left.value()) && std::holds_alternative<double>(right.value())) {
                const auto a = std::get<double>(left.value());
                const auto b = std::get<double>(right.value());
                if (op == "==") return Result<bool>::success(a == b);
                if (op == "!=") return Result<bool>::success(a != b);
                if (op == ">=") return Result<bool>::success(a >= b);
                if (op == "<=") return Result<bool>::success(a <= b);
                if (op == ">") return Result<bool>::success(a > b);
                return Result<bool>::success(a < b);
            }
            const auto a = expression_to_string(left.value());
            const auto b = expression_to_string(right.value());
            return op == "==" ? Result<bool>::success(a == b) : Result<bool>::success(a != b);
        }
    }
    const auto value = evaluate_expression(text, variables);
    return value ? Result<bool>::success(is_truthy(value.value()))
                 : Result<bool>::failure(value.error().message);
}

std::string expression_to_string(const ExpressionValue& value) {
    if (const auto* text = std::get_if<std::string>(&value)) return *text;
    if (const auto* boolean = std::get_if<bool>(&value)) return *boolean ? "true" : "false";
    std::ostringstream output;
    output << std::get<double>(value);
    return output.str();
}

} // namespace autoclicker::v2


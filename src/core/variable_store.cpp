#include "core/variable_store.h"

#include "core/expression.h"

#include <charconv>
#include <cctype>
#include <iomanip>
#include <sstream>

namespace autoclicker::v2 {
namespace {

bool valid_name(const std::string& name) {
    if (name.empty()) return false;
    if (!(std::isalpha(static_cast<unsigned char>(name.front())) || name.front() == '_')) return false;
    for (const auto character : name) {
        if (!(std::isalnum(static_cast<unsigned char>(character)) || character == '_')) return false;
    }
    return true;
}

std::string format_number(double value) {
    std::ostringstream output;
    output << std::setprecision(15) << value;
    return output.str();
}

} // namespace

VariableStore::VariableStore(std::map<std::string, std::string> initial)
    : values_(std::move(initial)) {}

Result<void> VariableStore::set(std::string name, std::string value) {
    if (!valid_name(name)) return Result<void>::failure("variable name must contain letters, digits or _");
    std::lock_guard lock(mutex_);
    values_[std::move(name)] = std::move(value);
    return Result<void>::success();
}

Result<std::string> VariableStore::get(const std::string& name) const {
    std::lock_guard lock(mutex_);
    const auto found = values_.find(name);
    return found == values_.end() ? Result<std::string>::failure("variable not found: " + name)
                                  : Result<std::string>::success(found->second);
}

Result<double> VariableStore::increment(const std::string& name, double amount) {
    std::lock_guard lock(mutex_);
    auto found = values_.find(name);
    if (found == values_.end()) {
        found = values_.emplace(name, "0").first;
    }
    try {
        const auto value = std::stod(found->second) + amount;
        found->second = format_number(value);
        return Result<double>::success(value);
    } catch (...) {
        return Result<double>::failure("variable is not numeric: " + name);
    }
}

Result<void> VariableStore::assign_expression(const std::string& name,
                                              const std::string& expression) {
    if (!valid_name(name)) return Result<void>::failure("invalid variable name: " + name);
    const auto result = evaluate_expression(expression, snapshot());
    if (!result) return Result<void>::failure(result.error().message);
    return set(name, expression_to_string(result.value()));
}

std::string VariableStore::substitute(const std::string& text) const {
    const auto values = snapshot();
    std::string output;
    output.reserve(text.size());
    for (std::size_t index = 0; index < text.size();) {
        if (text[index] == '$' && index + 1 < text.size() && text[index + 1] == '{') {
            const auto end = text.find('}', index + 2);
            if (end != std::string::npos) {
                const auto name = text.substr(index + 2, end - index - 2);
                const auto found = values.find(name);
                if (found != values.end()) output += found->second;
                else output += text.substr(index, end - index + 1);
                index = end + 1;
                continue;
            }
        }
        output.push_back(text[index++]);
    }
    return output;
}

std::map<std::string, std::string> VariableStore::snapshot() const {
    std::lock_guard lock(mutex_);
    return values_;
}

void VariableStore::replace(std::map<std::string, std::string> values) {
    std::lock_guard lock(mutex_);
    values_ = std::move(values);
}

} // namespace autoclicker::v2

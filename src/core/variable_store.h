#pragma once

#include "core/result.h"

#include <map>
#include <mutex>
#include <string>

namespace autoclicker::v2 {

class VariableStore {
public:
    explicit VariableStore(std::map<std::string, std::string> initial = {});

    Result<void> set(std::string name, std::string value);
    Result<std::string> get(const std::string& name) const;
    Result<double> increment(const std::string& name, double amount = 1.0);
    Result<void> assign_expression(const std::string& name, const std::string& expression);
    std::string substitute(const std::string& text) const;
    std::map<std::string, std::string> snapshot() const;
    void replace(std::map<std::string, std::string> values);

private:
    mutable std::mutex mutex_;
    std::map<std::string, std::string> values_;
};

} // namespace autoclicker::v2

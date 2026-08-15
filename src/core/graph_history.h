#pragma once

#include "core/result.h"
#include "core/v2_model.h"

#include <cstddef>
#include <deque>

namespace autoclicker::v2 {

class GraphHistory {
public:
    explicit GraphHistory(std::size_t capacity = 100);

    void reset(ActionGraph graph);
    void commit(ActionGraph graph);
    Result<ActionGraph> undo();
    Result<ActionGraph> redo();
    const ActionGraph& current() const noexcept { return current_; }
    bool can_undo() const noexcept { return !undo_.empty(); }
    bool can_redo() const noexcept { return !redo_.empty(); }
    std::size_t size() const noexcept { return undo_.size() + redo_.size() + 1; }

private:
    std::size_t capacity_;
    ActionGraph current_;
    std::deque<ActionGraph> undo_;
    std::deque<ActionGraph> redo_;
};

} // namespace autoclicker::v2

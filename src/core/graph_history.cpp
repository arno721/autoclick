#include "core/graph_history.h"

#include <utility>

namespace autoclicker::v2 {

GraphHistory::GraphHistory(std::size_t capacity) : capacity_(capacity == 0 ? 1 : capacity) {}

void GraphHistory::reset(ActionGraph graph) {
    current_ = std::move(graph);
    undo_.clear();
    redo_.clear();
}

void GraphHistory::commit(ActionGraph graph) {
    undo_.push_back(current_);
    while (undo_.size() > capacity_) undo_.pop_front();
    current_ = std::move(graph);
    redo_.clear();
}

Result<ActionGraph> GraphHistory::undo() {
    if (undo_.empty()) return Result<ActionGraph>::failure("nothing to undo");
    redo_.push_back(current_);
    current_ = std::move(undo_.back());
    undo_.pop_back();
    return Result<ActionGraph>::success(current_);
}

Result<ActionGraph> GraphHistory::redo() {
    if (redo_.empty()) return Result<ActionGraph>::failure("nothing to redo");
    undo_.push_back(current_);
    current_ = std::move(redo_.back());
    redo_.pop_back();
    return Result<ActionGraph>::success(current_);
}

} // namespace autoclicker::v2

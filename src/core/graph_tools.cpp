#include "core/graph_tools.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <sstream>
#include <utility>

namespace autoclicker::v2 {
namespace {

std::string number(std::int32_t value) { return std::to_string(value); }
std::string anchor_name(CoordinateAnchor anchor) {
    switch (anchor) {
    case CoordinateAnchor::ScreenAbsolute: return "screen";
    case CoordinateAnchor::VirtualDesktop: return "virtual_desktop";
    case CoordinateAnchor::Window: return "window";
    case CoordinateAnchor::Client: return "client";
    case CoordinateAnchor::Cursor: return "cursor";
    }
    return "screen";
}
std::string curve_name(MouseCurve curve) {
    switch (curve) {
    case MouseCurve::Linear: return "linear";
    case MouseCurve::EaseIn: return "ease_in";
    case MouseCurve::EaseOut: return "ease_out";
    case MouseCurve::EaseInOut: return "ease_in_out";
    case MouseCurve::Bezier: return "bezier";
    }
    return "linear";
}

void substitute(std::string& text, const VariableTable& variables) {
    for (const auto& [name, value] : variables) {
        const auto token = "{{" + name + "}}";
        std::size_t position = 0;
        while ((position = text.find(token, position)) != std::string::npos) {
            text.replace(position, token.size(), value);
            position += value.size();
        }
    }
}

bool parse_control(const std::string& text, ScreenPoint& first, ScreenPoint& second) {
    if (text.empty()) return false;
    char separator = 0;
    auto normalized = text;
    std::replace(normalized.begin(), normalized.end(), ';', ',');
    std::stringstream input(normalized);
    char first_separator = 0, second_separator = 0, third_separator = 0;
    if (!(input >> first.x >> first_separator >> first.y >> second_separator >> second.x >> third_separator >> second.y)) return false;
    separator = third_separator;
    return first_separator == ',' && second_separator == ',' && separator == ',';
}

void walk(ActionNode& node, const VariableTable& variables) {
    for (auto& [key, value] : node.payload.parameters) {
        (void)key;
        substitute(value, variables);
    }
    substitute(node.payload.text, variables);
    substitute(node.payload.expression, variables);
    substitute(node.payload.condition, variables);
    substitute(node.payload.operation, variables);
    substitute(node.payload.path, variables);
    for (auto& child : node.children) walk(child, variables);
    for (auto& child : node.else_children) walk(child, variables);
}

void collect(const std::vector<ActionNode>& nodes, std::vector<const ActionNode*>& result) {
    for (const auto& node : nodes) {
        result.push_back(&node);
        collect(node.children, result);
        collect(node.else_children, result);
    }
}

std::uint64_t duration(const ActionNode& node) {
    std::uint64_t total = node.before_delay.max_ms + node.after_delay.max_ms;
    if (node.type == NodeType::Input) {
        total += node.payload.input_action.delay_after.max_ms;
        if (node.payload.input_action.type == ActionType::MouseButton) {
            total += std::get<MouseButtonPayload>(node.payload.input_action.payload).hold_ms;
        } else if (node.payload.input_action.type == ActionType::Delay) {
            total += std::get<DelayPayload>(node.payload.input_action.payload).ms;
        }
        total *= std::max<std::uint32_t>(1, node.payload.input_action.repeat_count);
    } else if (node.type == NodeType::Delay) {
        total += static_cast<std::uint64_t>(std::max<std::int64_t>(0, node.payload.integer));
    }
    std::uint64_t children = 0;
    for (const auto& child : node.children) children += duration(child);
    if (node.type == NodeType::Loop && !node.payload.flag) children *= std::max<std::int64_t>(1, node.payload.integer);
    return total + children;
}

} // namespace

ActionNode make_click_node(NodeId id, ScreenPoint point, MouseButton button,
                           std::uint32_t count, TimingRange interval) {
    ActionNode node;
    node.id = id;
    node.type = NodeType::Group;
    node.label = "click";
    node.payload.parameters["x"] = number(point.x);
    node.payload.parameters["y"] = number(point.y);
    node.payload.parameters["anchor"] = "screen";
    node.children.push_back(make_input_node(id + 1,
        Action{ActionType::MouseMove, MouseMovePayload{point.x, point.y, CoordinateMode::Absolute}, 1, {0, 0}}));
    node.children.push_back(make_input_node(id + 2,
        Action{ActionType::MouseButton, MouseButtonPayload{button, MouseButtonAction::Click, 0},
               std::max<std::uint32_t>(1, count), interval}));
    return node;
}

ActionNode make_drag_group(NodeId id, const DragSpec& spec, MouseButton button) {
    ActionNode group;
    group.id = id;
    group.type = NodeType::Group;
    group.label = "drag";
    group.payload.parameters["duration_ms"] = std::to_string(spec.duration_ms);
    group.payload.parameters["curve"] = curve_name(spec.curve);
    group.payload.parameters["anchor"] = anchor_name(spec.anchor);
    group.payload.parameters["bezier_control"] = spec.bezier_control;
    auto start = make_input_node(id + 1, Action{ActionType::MouseMove,
                                                 MouseMovePayload{spec.start.x, spec.start.y, CoordinateMode::Absolute}, 1, {0, 0}});
    auto down = make_input_node(id + 2, Action{ActionType::MouseButton,
                                               MouseButtonPayload{button, MouseButtonAction::Down, 0}, 1, {0, 0}});
    group.children = {std::move(start), std::move(down)};
    ScreenPoint control_first{}, control_second{};
    const auto has_controls = parse_control(spec.bezier_control, control_first, control_second);
    const auto steps = std::clamp<std::uint32_t>(spec.duration_ms / 16, 2, 120);
    for (std::uint32_t step = 1; step <= steps; ++step) {
        const auto raw = static_cast<double>(step) / static_cast<double>(steps);
        double t = raw;
        if (spec.curve == MouseCurve::EaseIn) t = raw * raw;
        else if (spec.curve == MouseCurve::EaseOut) t = 1.0 - (1.0 - raw) * (1.0 - raw);
        else if (spec.curve == MouseCurve::EaseInOut) t = raw < 0.5 ? 2.0 * raw * raw
                                                                      : 1.0 - std::pow(-2.0 * raw + 2.0, 2.0) / 2.0;
        double x_value = spec.start.x + (spec.end.x - spec.start.x) * t;
        double y_value = spec.start.y + (spec.end.y - spec.start.y) * t;
        if (spec.curve == MouseCurve::Bezier && has_controls) {
            const auto inverse = 1.0 - t;
            x_value = inverse * inverse * inverse * spec.start.x +
                      3.0 * inverse * inverse * t * control_first.x +
                      3.0 * inverse * t * t * control_second.x + t * t * t * spec.end.x;
            y_value = inverse * inverse * inverse * spec.start.y +
                      3.0 * inverse * inverse * t * control_first.y +
                      3.0 * inverse * t * t * control_second.y + t * t * t * spec.end.y;
        }
        auto x = static_cast<std::int32_t>(std::llround(x_value));
        auto y = static_cast<std::int32_t>(std::llround(y_value));
        group.children.push_back(make_input_node(id + 2 + step,
            Action{ActionType::MouseMove, MouseMovePayload{x, y, CoordinateMode::Absolute}, 1,
                   {spec.duration_ms / steps, spec.duration_ms / steps}}));
    }
    group.children.push_back(make_input_node(id + 3 + steps,
        Action{ActionType::MouseButton, MouseButtonPayload{button, MouseButtonAction::Up, 0}, 1, {0, 0}}));
    return group;
}

ActionNode make_hotkey_node(NodeId id, std::uint16_t key, std::vector<std::uint16_t> modifiers) {
    return make_input_node(id, Action{ActionType::Key, KeyPayload{key, KeyActionKind::Tap, std::move(modifiers)}, 1, {0, 0}});
}

void set_template_parameter(ActionNode& node, std::string name, std::string value) {
    node.payload.parameters[std::move(name)] = std::move(value);
}

void substitute_templates(ActionNode& node, const VariableTable& variables) { walk(node, variables); }

std::vector<const ActionNode*> flatten_nodes(const ActionGraph& graph) {
    std::vector<const ActionNode*> result;
    collect(graph.root, result);
    return result;
}

std::uint64_t estimate_duration_ms(const ActionGraph& graph) {
    std::uint64_t result = 0;
    for (const auto& node : graph.root) result += duration(node);
    return result;
}

} // namespace autoclicker::v2

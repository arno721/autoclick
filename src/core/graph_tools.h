#pragma once

#include "core/target_services.h"

#include <cstdint>
#include <string>
#include <vector>

namespace autoclicker::v2 {

enum class MouseCurve { Linear, EaseIn, EaseOut, EaseInOut, Bezier };
enum class CoordinateAnchor { ScreenAbsolute, VirtualDesktop, Window, Client, Cursor };

struct DragSpec {
    ScreenPoint start;
    ScreenPoint end;
    std::uint32_t duration_ms{250};
    MouseCurve curve{MouseCurve::Linear};
    CoordinateAnchor anchor{CoordinateAnchor::ScreenAbsolute};
    std::string bezier_control;
};

ActionNode make_click_node(NodeId id, ScreenPoint point, MouseButton button = MouseButton::Left,
                           std::uint32_t count = 1, TimingRange interval = {});
ActionNode make_drag_group(NodeId id, const DragSpec& spec,
                           MouseButton button = MouseButton::Left);
ActionNode make_hotkey_node(NodeId id, std::uint16_t key,
                            std::vector<std::uint16_t> modifiers = {});
void set_template_parameter(ActionNode& node, std::string name, std::string value);
void substitute_templates(ActionNode& node, const VariableTable& variables);
std::vector<const ActionNode*> flatten_nodes(const ActionGraph& graph);
std::uint64_t estimate_duration_ms(const ActionGraph& graph);

} // namespace autoclicker::v2

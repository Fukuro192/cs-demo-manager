#include "icvar.h"
#include "log.h"
#include "ui/mouse_panel.h"

static void OnMouseGraphChanged(CConVar<bool>* convar, CSplitScreenSlot slot, const bool* newValue,
                                const bool* oldValue) {
    SetMousePanelVisible(*newValue);
    Log("Mouse graph %s", *newValue ? "enabled" : "disabled");
}

static CConVar<bool> csdm_mouse_graph(
    "csdm_mouse_graph", FCVAR_RELEASE,
    "Draws where the spectated player's view moves, orange while firing, left of the keys panel. Past an edge it "
    "comes back in on the other side. "
    "Needs csdm_buttons_overlay 1. 0 to hide it, 1 to show it.",
    false, OnMouseGraphChanged);

static void OnMouseGraphRangeChanged(CConVar<float>* convar, CSplitScreenSlot slot, const float* newValue,
                                     const float* oldValue) {
    SetMousePanelRange(*newValue);
    Log("Mouse graph vertical range set to %g degrees", *newValue);
}

static CConVar<float> csdm_mouse_graph_range(
    "csdm_mouse_graph_range", FCVAR_RELEASE,
    "Degrees of turn from the centre to the top or bottom edge of the mouse graph, from 1 to 90.",
    MOUSE_DEFAULT_RANGE_DEGREES, true, MOUSE_MIN_RANGE_DEGREES, true, MOUSE_MAX_RANGE_DEGREES, OnMouseGraphRangeChanged);

static void OnMouseGraphHorizontalRangeChanged(CConVar<float>* convar, CSplitScreenSlot slot, const float* newValue,
                                               const float* oldValue) {
    SetMousePanelHorizontalRange(*newValue);
    Log("Mouse graph horizontal range set to %g degrees", *newValue);
}

static CConVar<float> csdm_mouse_graph_range_x(
    "csdm_mouse_graph_range_x", FCVAR_RELEASE,
    "Degrees of turn from the centre to the left or right edge of the mouse graph, from 1 to 180. 45 makes the left "
    "edge to the right edge a quarter turn.",
    MOUSE_DEFAULT_HORIZONTAL_RANGE_DEGREES, true, MOUSE_MIN_RANGE_DEGREES, true, MOUSE_MAX_HORIZONTAL_RANGE_DEGREES,
    OnMouseGraphHorizontalRangeChanged);

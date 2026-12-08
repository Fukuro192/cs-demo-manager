#include "ui/mouse_panel.h"

// Drawing side of the mouse graph. The data it draws comes from ui/mouse_data.cpp.

#ifdef _WIN32

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "maths.h"
#include "overlay_palette.h"

namespace {

constexpr float PANEL_SIZE = 190.f;

void AddLabel(ImDrawList* drawList, ImVec2 position, float fontSize, ImU32 color, const char* text) {
    drawList->AddText(ImGui::GetFont(), fontSize, position, color, text);
}

ImU32 WithAlpha(ImU32 color, float alphaFactor) {
    ImVec4 components = ImGui::ColorConvertU32ToFloat4(color);
    components.w = ClampToRange(components.w * alphaFactor, 0.f, 1.f);

    return ImGui::ColorConvertFloat4ToU32(components);
}

}  // namespace

void DrawMousePanel(ImVec2 anchorPosition, ImVec2 anchorSize, ImVec2 displaySize, float scale, float opacity) {
    if (displaySize.x <= 0.f || displaySize.y <= 0.f) {
        return;
    }

    MouseSnapshot snapshot = GetMousePanelSnapshot();

    float padding = 10.f * scale;
    float gap = 8.f * scale;
    float panelWidth = std::min(PANEL_SIZE * scale, displaySize.x);
    float panelHeight = std::min((PANEL_SIZE + 24.f) * scale, displaySize.y);

    float left = anchorPosition.x - panelWidth - gap;
    if (left < 0.f) {
        left = anchorPosition.x + anchorSize.x + gap;
    }
    left = ClampToRange(left, 0.f, displaySize.x - panelWidth);
    float top = ClampToRange(anchorPosition.y + anchorSize.y - panelHeight, 0.f, displaySize.y - panelHeight);

    ImDrawList* drawList = ImGui::GetForegroundDrawList();
    ImVec2 panelStart = ImVec2(left, top);
    ImVec2 panelEnd = ImVec2(left + panelWidth, top + panelHeight);
    drawList->AddRectFilled(panelStart, panelEnd,
                            ImGui::ColorConvertFloat4ToU32(ToBackgroundColor(overlayPanelBackgroundColor, opacity)),
                            8.f * scale);
    drawList->AddRect(panelStart, panelEnd, overlayBorderColor.ToU32(), 8.f * scale, 0, 1.5f * scale);

    float fontSize = ImGui::GetFontSize() * scale;
    ImU32 white = overlayTextColor.ToU32();
    ImU32 muted = overlayMutedTextColor.ToU32();
    ImU32 orange = overlayTerroristColor.ToU32();
    ImU32 gridColor = WithAlpha(overlayIdleBorderColor.ToU32(), 0.55f);

    AddLabel(drawList, ImVec2(left + padding, top + padding * 0.7f), fontSize * 0.95f, white, "MOUSE / RECOIL");

    float latestYaw = snapshot.samples.empty() ? 0.f : snapshot.samples.back().deltaYaw;
    float latestPitch = snapshot.samples.empty() ? 0.f : snapshot.samples.back().deltaPitch;
    char readout[48];
    snprintf(readout, sizeof(readout), "X:%+.2f  Y:%+.2f", latestYaw, latestPitch);
    AddLabel(drawList, ImVec2(left + padding, top + padding * 0.7f + fontSize * 1.15f), fontSize * 0.8f, muted,
             readout);

    float plotTop = top + padding + fontSize * 2.4f;
    float plotBottom = panelEnd.y - padding - fontSize * 1.1f;
    float plotLeft = left + padding;
    float plotRight = panelEnd.x - padding;
    float plotSize = std::min(plotRight - plotLeft, plotBottom - plotTop);
    if (plotSize <= 10.f) {
        return;
    }

    ImVec2 center = ImVec2((plotLeft + plotRight) * 0.5f, (plotTop + plotBottom) * 0.5f);
    float radius = plotSize * 0.5f;
    ImVec2 plotStart = ImVec2(center.x - radius, center.y - radius);
    ImVec2 plotEnd = ImVec2(center.x + radius, center.y + radius);
    drawList->AddRect(plotStart, plotEnd, gridColor, 0.f, 0, 1.f * scale);
    drawList->AddLine(ImVec2(center.x - radius, center.y), ImVec2(center.x + radius, center.y), gridColor, 1.f * scale);
    drawList->AddLine(ImVec2(center.x, center.y - radius), ImVec2(center.x, center.y + radius), gridColor, 1.f * scale);

    // The position wraps: past the right edge it comes back in on the left, past the bottom at the top.
    float rangeYaw = snapshot.rangeYaw > 0.f ? snapshot.rangeYaw : MOUSE_DEFAULT_HORIZONTAL_RANGE_DEGREES;
    float rangePitch = snapshot.rangePitch > 0.f ? snapshot.rangePitch : MOUSE_DEFAULT_RANGE_DEGREES;
    auto toPoint = [&](float wrappedYaw, float wrappedPitch) {
        return ImVec2(center.x + wrappedYaw / rangeYaw * radius, center.y + wrappedPitch / rangePitch * radius);
    };
    auto wrappedPoint = [&](const MouseSample& sample) {
        return toPoint(WrapToRange(sample.positionYaw, rangeYaw), WrapToRange(sample.positionPitch, rangePitch));
    };

    // A segment that crosses an edge is drawn twice, clipped to the plot: once leaving from where it starts, once
    // arriving where it ends, so no line cuts across the whole graph.
    drawList->PushClipRect(plotStart, plotEnd, true);
    size_t sampleCount = snapshot.samples.size();
    for (size_t i = 1; i < sampleCount; i++) {
        const MouseSample& previous = snapshot.samples[i - 1];
        const MouseSample& sample = snapshot.samples[i];
        float age = (float)i / (float)sampleCount;  // Older segments fade out
        ImU32 color = sample.isFiring ? WithAlpha(orange, 0.25f + 0.75f * age) : WithAlpha(white, 0.15f + 0.75f * age);
        float thickness = (sample.isFiring ? 2.4f : 1.6f) * scale;

        ImVec2 from = wrappedPoint(previous);
        ImVec2 to = wrappedPoint(sample);
        ImVec2 move = ImVec2((float)(sample.positionYaw - previous.positionYaw) / rangeYaw * radius,
                             (float)(sample.positionPitch - previous.positionPitch) / rangePitch * radius);
        bool crossesEdge = std::fabs(from.x + move.x - to.x) > 0.5f || std::fabs(from.y + move.y - to.y) > 0.5f;
        if (crossesEdge) {
            drawList->AddLine(from, ImVec2(from.x + move.x, from.y + move.y), color, thickness);
            drawList->AddLine(ImVec2(to.x - move.x, to.y - move.y), to, color, thickness);
        } else {
            drawList->AddLine(from, to, color, thickness);
        }
    }
    drawList->PopClipRect();

    if (sampleCount > 0) {
        const MouseSample& latest = snapshot.samples.back();
        drawList->AddCircleFilled(wrappedPoint(latest), 3.5f * scale, latest.isFiring ? orange : white);
    }

    AddLabel(drawList, ImVec2(left + padding, plotBottom + 2.f * scale), fontSize * 0.75f, muted,
             "White = aim  Orange = spray");
}

#endif

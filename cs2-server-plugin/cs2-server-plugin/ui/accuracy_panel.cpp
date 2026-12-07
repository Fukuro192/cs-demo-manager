#include "ui/accuracy_panel.h"

// Drawing side of the accuracy graph. The data it draws comes from ui/accuracy_data.cpp.

#ifdef _WIN32

#include <cfloat>
#include <cmath>
#include <cstdio>
#include <vector>

#include "maths.h"
#include "overlay_palette.h"

namespace {

// Highest speed of the vertical axis, above every weapon's maximum speed.
constexpr float GRAPH_MAX_SPEED = 260.f;

void AddLabel(ImDrawList* drawList, ImVec2 position, float fontSize, ImU32 color, const char* text) {
    drawList->AddText(ImGui::GetFont(), fontSize, position, color, text);
}

ImVec2 TextSize(float fontSize, const char* text) {
    return ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.f, text);
}

void DrawDashedHorizontalLine(ImDrawList* drawList, float left, float right, float y, ImU32 color, float dash,
                              float thickness) {
    for (float x = left; x < right; x += dash * 2.f) {
        drawList->AddLine(ImVec2(x, y), ImVec2(x + dash < right ? x + dash : right, y), color, thickness);
    }
}

}  // namespace

void DrawAccuracyPanel(ImVec2 anchorPosition, ImVec2 anchorSize, ImVec2 displaySize, float scale, float opacity) {
    if (!IsAccuracyPanelVisible() || displaySize.x <= 0.f || displaySize.y <= 0.f) {
        return;
    }

    AccuracySnapshot snapshot = GetAccuracyPanelSnapshot();
    const std::vector<AccuracySample>& sampleCopy = snapshot.samples;

    float limit = snapshot.limit;
    bool hasData = !sampleCopy.empty();
    int latestTick = hasData ? sampleCopy.back().tick : 0;
    float currentSpeed = hasData ? sampleCopy.back().speed : 0.f;

    float padding = 10.f * scale;
    float gap = 6.f * scale;
    float panelWidth = (anchorSize.x > 330.f * scale ? anchorSize.x : 330.f * scale);
    float panelHeight = 170.f * scale;
    float left = ClampToRange(anchorPosition.x + anchorSize.x - panelWidth, 0.f, displaySize.x - panelWidth);
    float top = anchorPosition.y - panelHeight - gap;
    if (top < 0.f) {
        top = anchorPosition.y + anchorSize.y + gap;
    }
    top = ClampToRange(top, 0.f, displaySize.y - panelHeight);

    ImDrawList* drawList = ImGui::GetForegroundDrawList();
    ImVec2 panelStart = ImVec2(left, top);
    ImVec2 panelEnd = ImVec2(left + panelWidth, top + panelHeight);
    drawList->AddRectFilled(panelStart, panelEnd,
                            ImGui::ColorConvertFloat4ToU32(ToBackgroundColor(overlayPanelBackgroundColor, opacity)),
                            8.f * scale);
    drawList->AddRect(panelStart, panelEnd, overlayBorderColor.ToU32(), 8.f * scale, 0, 2.f * scale);

    ImU32 orange = overlayTerroristColor.ToU32();
    ImU32 white = overlayTextColor.ToU32();
    ImU32 muted = overlayMutedTextColor.ToU32();
    ImU32 red = overlayErrorTextColor.ToU32();

    // Header: verdict and distance to the limit on the left, speed on the right.
    float fontSize = ImGui::GetFontSize() * scale;
    float bigFontSize = fontSize * 1.8f;
    char text[64];
    if (hasData) {
        bool isAccurate = currentSpeed <= limit;
        AddLabel(drawList, ImVec2(left + padding, top + padding), fontSize * 1.2f,
                 isAccurate ? overlayActiveBorderColor.ToU32() : orange, isAccurate ? "ACCURATE" : "MOVING");
        snprintf(text, sizeof(text), "%d %s limit", (int)(fabsf(currentSpeed - limit) + 0.5f),
                 isAccurate ? "under" : "over");
        AddLabel(drawList, ImVec2(left + padding, top + padding + fontSize * 1.5f), fontSize * 0.9f, muted, text);

        snprintf(text, sizeof(text), "%d", (int)(currentSpeed + 0.5f));
        ImVec2 speedSize = TextSize(bigFontSize, text);
        AddLabel(drawList, ImVec2(panelEnd.x - padding - speedSize.x - fontSize * 2.4f, top + padding * 0.6f),
                 bigFontSize, white, text);
        AddLabel(drawList, ImVec2(panelEnd.x - padding - fontSize * 2.2f, top + padding + fontSize * 1.2f),
                 fontSize * 0.9f, muted, "u/s");
    } else {
        AddLabel(drawList, ImVec2(left + padding, top + padding), fontSize, muted, "Waiting for the player to move...");
    }

    // Graph area.
    float graphLeft = left + padding;
    float graphRight = panelEnd.x - padding;
    float graphTop = top + padding + fontSize * 3.3f;
    float graphBottom = panelEnd.y - padding - fontSize * 1.3f;
    float graphWidth = graphRight - graphLeft;
    float graphHeight = graphBottom - graphTop;
    if (graphWidth <= 0.f || graphHeight <= 0.f) {
        return;
    }

    auto toX = [&](int tick) {
        return graphRight - (float)(latestTick - tick) / (float)ACCURACY_HISTORY_TICKS * graphWidth;
    };
    auto toY = [&](float speed) {
        return graphBottom - ClampToRange(speed / GRAPH_MAX_SPEED, 0.f, 1.f) * graphHeight;
    };

    drawList->AddLine(ImVec2(graphLeft, graphBottom), ImVec2(graphRight, graphBottom), overlayIdleBorderColor.ToU32(),
                      1.f * scale);

    float limitY = toY(limit);
    DrawDashedHorizontalLine(drawList, graphLeft, graphRight, limitY, muted, 4.f * scale, 1.5f * scale);

    for (size_t i = 1; i < sampleCopy.size(); i++) {
        const AccuracySample& previous = sampleCopy[i - 1];
        const AccuracySample& current = sampleCopy[i];
        ImU32 color = current.isTagged ? red : (current.speed > limit ? orange : white);
        drawList->AddLine(ImVec2(toX(previous.tick), toY(previous.speed)), ImVec2(toX(current.tick), toY(current.speed)),
                          color, 2.5f * scale);
    }

    // Damage taken: a red triangle on the top edge pointing down at the line, under the shots drawn next.
    float damageSize = 6.f * scale;
    for (int damageTick : snapshot.damageTicks) {
        float x = toX(damageTick);
        if (x < graphLeft) {
            continue;
        }

        float damageSpeed = 0.f;
        if (FindAccuracySpeedAtTick(sampleCopy, damageTick, &damageSpeed)) {
            drawList->AddLine(ImVec2(x, graphTop + damageSize), ImVec2(x, toY(damageSpeed)), red, 1.f * scale);
        }
        drawList->AddTriangleFilled(ImVec2(x - damageSize, graphTop), ImVec2(x + damageSize, graphTop),
                                    ImVec2(x, graphTop + damageSize * 1.5f), red);
    }

    float markerRadius = 5.5f * scale;
    float markerThickness = 2.f * scale;
    ImU32 green = overlayActiveBorderColor.ToU32();
    for (const AccuracyShot& shot : snapshot.shots) {
        float shotSpeed = 0.f;
        if (!FindAccuracySpeedAtTick(sampleCopy, shot.tick, &shotSpeed)) {
            continue;
        }

        ImVec2 center = ImVec2(toX(shot.tick), toY(shotSpeed));
        ImU32 color = shot.isHit ? green : white;
        if (center.x < graphLeft - markerRadius) {
            continue;
        }

        if (shotSpeed <= limit) {
            drawList->AddCircleFilled(center, markerRadius, color);
        } else {
            drawList->AddLine(ImVec2(center.x - markerRadius, center.y - markerRadius),
                              ImVec2(center.x + markerRadius, center.y + markerRadius), color, markerThickness);
            drawList->AddLine(ImVec2(center.x + markerRadius, center.y - markerRadius),
                              ImVec2(center.x - markerRadius, center.y + markerRadius), color, markerThickness);
        }
    }

    snprintf(text, sizeof(text), "limit %d   X too fast   O accurate   green hit   red tagged", (int)(limit + 0.5f));
    AddLabel(drawList, ImVec2(left + padding, graphBottom + 3.f * scale), fontSize * 0.8f, muted, text);
}

#endif

#include "ui/voice_picker_panel.h"

#include <atomic>

namespace {
std::atomic<bool> isVoicePickerVisible{false};
}

void SetVoicePickerVisible(bool visible) { isVoicePickerVisible = visible; }

#ifndef _WIN32

bool IsVoicePickerVisible() { return false; }

#else

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

#include "maths.h"
#include "overlay.h"
#include "overlay_palette.h"
#include "playback_overlay.h"
#include "playback_overlay_state.h"
#include "plugin.h"
#include "ui/playback_controls.h"

bool IsVoicePickerVisible() { return isVoicePickerVisible; }

namespace {

// A press that moves the icon further than this many pixels drags it, a shorter one clicks it.
constexpr float DRAG_THRESHOLD = 4.f;

struct PickerRect {
    float left;
    float top;
    float right;
    float bottom;

    bool Contains(float x, float y) const { return x >= left && x <= right && y >= top && y <= bottom; }
};

enum PickerActionKind {
    PICKER_ACTION_ALL,
    PICKER_ACTION_NONE,
    PICKER_ACTION_TOGGLE_SLOT,
};

struct PickerRowHitbox {
    PickerRect rect;
    PickerActionKind kind;
    int slot;
};

// Icon center as fractions of the display size.
std::atomic<float> iconFractionX{0.96f};
std::atomic<float> iconFractionY{0.38f};
std::atomic<bool> isPopupOpen{false};
std::atomic<bool> isDraggingIcon{false};

// Published by the render thread every frame for the mouse handlers.
std::mutex hitboxMutex;
PickerRect iconRect = {};
PickerRect popupRect = {};
std::vector<PickerRowHitbox> rowHitboxes;
std::atomic<float> publishedDisplayWidth{0.f};
std::atomic<float> publishedDisplayHeight{0.f};

// Only touched by the mouse handlers.
bool hasDraggedFar = false;
float dragStartX = 0.f;
float dragStartY = 0.f;
float dragGrabOffsetX = 0.f;
float dragGrabOffsetY = 0.f;

void ClearHitboxes() {
    std::lock_guard<std::mutex> lock(hitboxMutex);
    iconRect = {};
    popupRect = {};
    rowHitboxes.clear();
}

void DrawMicGlyph(ImDrawList* drawList, ImVec2 center, float size, ImU32 color) {
    float halfWidth = size * 0.28f;
    float height = size * 0.44f;
    float thickness = size * 0.085f;
    // Capsule
    drawList->AddRectFilled(ImVec2(center.x - halfWidth, center.y - height * 0.75f),
                            ImVec2(center.x + halfWidth, center.y + height * 0.25f), color, halfWidth);
    // Cradle
    float arcRadius = halfWidth * 1.45f;
    drawList->PathArcTo(ImVec2(center.x, center.y - height * 0.05f), arcRadius, 0.1f, 3.04f, 12);
    drawList->PathStroke(color, 0, thickness);
    // Stand and base
    float stemTop = center.y - height * 0.05f + arcRadius;
    float stemBottom = stemTop + size * 0.16f;
    drawList->AddLine(ImVec2(center.x, stemTop), ImVec2(center.x, stemBottom), color, thickness);
    drawList->AddLine(ImVec2(center.x - halfWidth * 0.9f, stemBottom), ImVec2(center.x + halfWidth * 0.9f, stemBottom),
                      color, thickness);
}

// Goes through the playback panel's own action, which updates the mask the panels show and sets the game's convars
// on the game thread.
void ApplyPickerAction(const PickerRowHitbox& hit) {
    uint32_t maskLow = voiceMaskLow;
    uint32_t maskHigh = voiceMaskHigh;
    switch (hit.kind) {
        case PICKER_ACTION_ALL:
            maskLow = UINT32_MAX;
            maskHigh = UINT32_MAX;
            break;
        case PICKER_ACTION_NONE:
            maskLow = 0;
            maskHigh = 0;
            break;
        case PICKER_ACTION_TOGGLE_SLOT: {
            uint32_t bitLow = 0;
            uint32_t bitHigh = 0;
            GetVoiceSlotBit(hit.slot, &bitLow, &bitHigh);
            maskLow ^= bitLow;
            maskHigh ^= bitHigh;
            break;
        }
    }

    PlaybackAction action = {};
    action.type = PLAYBACK_ACTION_SET_VOICE_MASK;
    action.voiceMask.low = maskLow;
    action.voiceMask.high = maskHigh;
    ApplyPlaybackAction(action);
}

}  // namespace

bool VoicePickerHandleMouseDown(float x, float y) {
    if (!isVoicePickerVisible) {
        return false;
    }

    bool hasHitRow = false;
    PickerRowHitbox hitRow = {};
    {
        std::lock_guard<std::mutex> lock(hitboxMutex);
        if (iconRect.Contains(x, y)) {
            isDraggingIcon = true;
            hasDraggedFar = false;
            dragStartX = x;
            dragStartY = y;
            dragGrabOffsetX = x - iconRect.left;
            dragGrabOffsetY = y - iconRect.top;
            return true;
        }

        if (!isPopupOpen || !popupRect.Contains(x, y)) {
            // A click anywhere else closes the list and goes on to the game.
            isPopupOpen = false;
            return false;
        }

        for (const PickerRowHitbox& hit : rowHitboxes) {
            if (hit.rect.Contains(x, y)) {
                hasHitRow = true;
                hitRow = hit;
                break;
            }
        }
    }

    if (hasHitRow) {
        ApplyPickerAction(hitRow);
    }

    return true;
}

bool VoicePickerHandleMouseMove(float x, float y, bool isLeftButtonHeld) {
    if (!isDraggingIcon) {
        return false;
    }

    // The game owns the mouse capture, so a release outside of the window can be missed.
    if (!isLeftButtonHeld) {
        isDraggingIcon = false;
        return false;
    }

    if (fabsf(x - dragStartX) > DRAG_THRESHOLD || fabsf(y - dragStartY) > DRAG_THRESHOLD) {
        hasDraggedFar = true;
    }
    if (!hasDraggedFar) {
        return true;
    }

    float displayWidth = publishedDisplayWidth;
    float displayHeight = publishedDisplayHeight;
    if (displayWidth <= 0.f || displayHeight <= 0.f) {
        return true;
    }

    PickerRect rect;
    {
        std::lock_guard<std::mutex> lock(hitboxMutex);
        rect = iconRect;
    }
    float width = rect.right - rect.left;
    float height = rect.bottom - rect.top;
    float left = ClampToRange(x - dragGrabOffsetX, 0.f, (std::max)(0.f, displayWidth - width));
    float top = ClampToRange(y - dragGrabOffsetY, 0.f, (std::max)(0.f, displayHeight - height));
    iconFractionX = (left + width * 0.5f) / displayWidth;
    iconFractionY = (top + height * 0.5f) / displayHeight;

    return true;
}

bool VoicePickerHandleMouseUp(float x, float y) {
    (void)x;
    (void)y;
    if (!isDraggingIcon) {
        return false;
    }

    isDraggingIcon = false;
    if (!hasDraggedFar) {
        isPopupOpen = !isPopupOpen;
    }

    return true;
}

void VoicePickerCancelDrag() { isDraggingIcon = false; }

bool VoicePickerIsMouseBusy() {
    if (isDraggingIcon) {
        return true;
    }

    float x;
    float y;
    if (!isVoicePickerVisible || !OverlayGetCursorPositionInWindow(&x, &y)) {
        return false;
    }

    std::lock_guard<std::mutex> lock(hitboxMutex);
    return iconRect.Contains(x, y) || (isPopupOpen && popupRect.Contains(x, y));
}

void DrawVoicePickerPanel(ImVec2 displaySize, float scale, float opacity) {
    if (!isVoicePickerVisible || !isPlaybackActive || displaySize.x <= 0.f || displaySize.y <= 0.f) {
        isPopupOpen = false;
        ClearHitboxes();
        return;
    }

    publishedDisplayWidth = displaySize.x;
    publishedDisplayHeight = displaySize.y;

    PlaybackPlayer players[playbackMaxPlayers];
    int playerCount = 0;
    {
        std::lock_guard<std::mutex> lock(playbackPlayersMutex);
        playerCount = std::clamp(playbackPlayerCount, 0, playbackMaxPlayers);
        if (playerCount > 0) {
            memcpy(players, playbackPlayers, sizeof(PlaybackPlayer) * playerCount);
        }
    }

    uint32_t maskLow = voiceMaskLow;
    uint32_t maskHigh = voiceMaskHigh;
    int heardCount = 0;
    for (int i = 0; i < playerCount; i++) {
        if (IsVoiceSlotEnabled(maskLow, maskHigh, players[i].slot)) {
            heardCount++;
        }
    }

    float iconWidth = 54.f * scale;
    float iconHeight = 34.f * scale;
    float iconLeft = ClampToRange(iconFractionX * displaySize.x - iconWidth * 0.5f, 0.f, displaySize.x - iconWidth);
    float iconTop = ClampToRange(iconFractionY * displaySize.y - iconHeight * 0.5f, 0.f, displaySize.y - iconHeight);

    bool isHovered = VoicePickerIsMouseBusy();
    ImDrawList* drawList = ImGui::GetForegroundDrawList();
    ImVec2 iconStart = ImVec2(iconLeft, iconTop);
    ImVec2 iconEnd = ImVec2(iconLeft + iconWidth, iconTop + iconHeight);
    drawList->AddRectFilled(iconStart, iconEnd,
                            ImGui::ColorConvertFloat4ToU32(ToBackgroundColor(overlayPanelBackgroundColor, opacity)),
                            8.f * scale);
    drawList->AddRect(iconStart, iconEnd,
                      isPopupOpen || isHovered ? overlayActiveBorderColor.ToU32() : overlayBorderColor.ToU32(),
                      8.f * scale, 0, 1.5f * scale);

    ImU32 white = overlayTextColor.ToU32();
    ImU32 muted = overlayMutedTextColor.ToU32();
    ImU32 green = IM_COL32(74, 222, 128, 255);
    ImU32 red = IM_COL32(244, 63, 94, 255);
    DrawMicGlyph(drawList, ImVec2(iconLeft + 16.f * scale, iconTop + iconHeight * 0.5f), 20.f * scale,
                 heardCount > 0 ? green : red);

    char countText[16];
    snprintf(countText, sizeof(countText), "%d", heardCount);
    float fontSize = ImGui::GetFontSize() * scale;
    ImVec2 countSize = ImGui::GetFont()->CalcTextSizeA(fontSize * 0.95f, FLT_MAX, 0.f, countText);
    drawList->AddText(ImGui::GetFont(), fontSize * 0.95f,
                      ImVec2(iconLeft + 31.f * scale, iconTop + (iconHeight - countSize.y) * 0.5f), white, countText);

    std::vector<PickerRowHitbox> hitboxes;
    PickerRect popup = {};
    if (isPopupOpen) {
        float rowHeight = 22.f * scale;
        float padding = 10.f * scale;
        float popupWidth = 210.f * scale;
        int rowCount = 1 + (std::max)(playerCount, 1);
        float popupHeight = (std::min)(padding * 2.f + rowCount * rowHeight + 8.f * scale, displaySize.y);

        float popupLeft = iconLeft - popupWidth - 6.f * scale;
        if (popupLeft < 0.f) {
            popupLeft = iconLeft + iconWidth + 6.f * scale;
        }
        popupLeft = ClampToRange(popupLeft, 0.f, displaySize.x - popupWidth);
        float popupTop = ClampToRange(iconTop, 0.f, displaySize.y - popupHeight);

        popup = {popupLeft, popupTop, popupLeft + popupWidth, popupTop + popupHeight};
        drawList->AddRectFilled(ImVec2(popup.left, popup.top), ImVec2(popup.right, popup.bottom),
                                ImGui::ColorConvertFloat4ToU32(ToBackgroundColor(overlayPanelBackgroundColor, 0.92f)),
                                8.f * scale);
        drawList->AddRect(ImVec2(popup.left, popup.top), ImVec2(popup.right, popup.bottom), overlayBorderColor.ToU32(),
                          8.f * scale, 0, 1.5f * scale);

        float rowTop = popupTop + padding;
        float buttonWidth = (popupWidth - padding * 2.f - 6.f * scale) * 0.5f;
        PickerRect allRect = {popupLeft + padding, rowTop, popupLeft + padding + buttonWidth,
                              rowTop + rowHeight - 2.f * scale};
        PickerRect noneRect = {allRect.right + 6.f * scale, rowTop, popupLeft + popupWidth - padding,
                               rowTop + rowHeight - 2.f * scale};
        for (const PickerRect& rect : {allRect, noneRect}) {
            drawList->AddRectFilled(ImVec2(rect.left, rect.top), ImVec2(rect.right, rect.bottom),
                                    overlayIdleColor.ToU32(), 4.f * scale);
        }
        drawList->AddText(ImGui::GetFont(), fontSize * 0.85f,
                          ImVec2(allRect.left + 8.f * scale, allRect.top + 3.f * scale), white, "HEAR ALL");
        drawList->AddText(ImGui::GetFont(), fontSize * 0.85f,
                          ImVec2(noneRect.left + 8.f * scale, noneRect.top + 3.f * scale), muted, "MUTE ALL");
        hitboxes.push_back({allRect, PICKER_ACTION_ALL, -1});
        hitboxes.push_back({noneRect, PICKER_ACTION_NONE, -1});
        rowTop += rowHeight + 4.f * scale;

        if (playerCount == 0) {
            drawList->AddText(ImGui::GetFont(), fontSize * 0.85f, ImVec2(popupLeft + padding, rowTop + 2.f * scale),
                              muted, "No players yet");
        }

        // CT, then T, then the others.
        for (int group = 0; group < 3; group++) {
            for (int i = 0; i < playerCount && rowTop + rowHeight <= popup.bottom; i++) {
                const PlaybackPlayer& player = players[i];
                bool isCt = player.team == playbackTeamCT;
                bool isT = player.team == playbackTeamT;
                bool isInGroup = group == 0 ? isCt : (group == 1 ? isT : !isCt && !isT);
                if (!isInGroup) {
                    continue;
                }

                bool isHeard = IsVoiceSlotEnabled(maskLow, maskHigh, player.slot);
                PickerRect rowRect = {popupLeft + padding, rowTop, popupLeft + popupWidth - padding,
                                      rowTop + rowHeight - 2.f * scale};
                ImU32 teamColor =
                    isCt ? overlayCounterTerroristColor.ToU32() : (isT ? overlayTerroristColor.ToU32() : muted);
                float boxSize = 11.f * scale;
                ImVec2 boxStart =
                    ImVec2(rowRect.left + 2.f * scale, rowRect.top + (rowHeight - 2.f * scale - boxSize) * 0.5f);
                ImVec2 boxEnd = ImVec2(boxStart.x + boxSize, boxStart.y + boxSize);
                drawList->AddRect(boxStart, boxEnd, isHeard ? green : muted, 3.f * scale, 0, 1.5f * scale);
                if (isHeard) {
                    drawList->AddRectFilled(ImVec2(boxStart.x + 2.5f * scale, boxStart.y + 2.5f * scale),
                                            ImVec2(boxEnd.x - 2.5f * scale, boxEnd.y - 2.5f * scale), green,
                                            2.f * scale);
                }
                drawList->AddText(ImGui::GetFont(), fontSize * 0.85f,
                                  ImVec2(boxEnd.x + 7.f * scale, rowRect.top + 2.f * scale),
                                  isHeard ? teamColor : muted, player.name);
                hitboxes.push_back({rowRect, PICKER_ACTION_TOGGLE_SLOT, player.slot});
                rowTop += rowHeight;
            }
        }
    }

    std::lock_guard<std::mutex> lock(hitboxMutex);
    iconRect = {iconLeft, iconTop, iconLeft + iconWidth, iconTop + iconHeight};
    popupRect = popup;
    rowHitboxes.swap(hitboxes);
}

#endif

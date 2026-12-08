#include "icvar.h"
#include "log.h"
#include "ui/voice_picker_panel.h"

static void OnVoicePickerChanged(CConVar<bool>* convar, CSplitScreenSlot slot, const bool* newValue,
                                 const bool* oldValue) {
    SetVoicePickerVisible(*newValue);
#ifdef _WIN32
    Log("Voice picker %s", *newValue ? "enabled" : "disabled");
#else
    Log("Voice picker %s, it is only drawn on Windows", *newValue ? "enabled" : "disabled");
#endif
}

static CConVar<bool> csdm_voice_picker(
    "csdm_voice_picker", FCVAR_RELEASE,
    "Draws a mic icon that can be dragged anywhere: click it to mute or unmute players without csdm_ui. Windows only. "
    "0 to hide it, 1 to show it.",
    false, OnVoicePickerChanged);

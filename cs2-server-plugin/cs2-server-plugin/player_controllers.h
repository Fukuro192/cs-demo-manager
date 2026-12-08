#pragma once

#include <cstdint>

#include "entity_system.h"
#include "player_slots.h"
#include "shareddefs.h"

constexpr int playerNameSize = 128;

struct SpectatedPlayer {
    uint64_t steamId;
    int controllerEntityIndex;  // Its player slot + 1.
    char name[playerNameSize];
};

struct PlayerController {
    int entityIndex;  // Its player slot + 1.
    uint64_t steamId;
    char name[playerNameSize];
    SharedTeams_t team;
    bool isLocal;
    bool isHltv;
    bool isAlive;
};

struct PawnPosition {
    float x;
    float y;
    float z;
};

bool GetSpectatedPlayer(SpectatedPlayer* spectated);
// Resolves the player the local player spectates, every few frames.
void RefreshSpectatedPlayer();
// Forgets the spectated player so the next frame resolves it again.
void ResetSpectatedPlayer();

// Reads the world position of the pawn driven by the controller at this entity index. A `steamId` of 0 matches any
// controller.
bool GetPlayerPawnPosition(int controllerEntityIndex, uint64_t steamId, PawnPosition* position);

// What the accuracy graph reads from the player pawn besides its position. -1 for a value that can't be read.
struct PlayerCombatState {
    int shotsFired;  // m_iShotsFired: the bullets fired since the attack button was pressed, 0 once it is released
    int totalHits;  // m_totalHitsOnServer of the pawn's bullet services: the hits the server registered for the player
    int health;  // m_iHealth
    float velocityModifier;  // m_flVelocityModifier: below 1 while the player is slowed down by damage
};

// Reads the combat state of the player pawn driven by the controller at this entity index. False when the pawn can't be
// found, every value is then -1.
bool GetPlayerCombatState(int controllerEntityIndex, uint64_t steamId, PlayerCombatState* state);

struct PlayerViewAngles {
    float pitch;  // Degrees, positive looking down
    float yaw;  // Degrees, growing to the left
};

// Reads where the player pawn driven by the controller at this entity index looks (m_angEyeAngles). False when the pawn
// or the field can't be read.
bool GetPlayerViewAngles(int controllerEntityIndex, uint64_t steamId, PlayerViewAngles* angles);

int ListPlayerControllers(PlayerController* controllers, int maxCount);
const PlayerController* FindControllerBySteamId(const PlayerController* controllers, int count, uint64_t steamId);
const PlayerController* FindControllerBySlot(const PlayerController* controllers, int count, int slot);

CEntityIdentity* FindPlayerController(int entityIndex, uint64_t steamId);

void LogPlayerControllersState();

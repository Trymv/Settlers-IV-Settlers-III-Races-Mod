#pragma once
#include <cstdint>

constexpr int kUsualGuardDirection = -1;

struct CombatCallbacks {
    // Whether soldiers of this kind, which fight side by side in other races, attack from a distance.
    bool (*hasDistantAttack)(int playerNumber, int settlerType);
    // Where archers on towers look while no enemy is near, or kUsualGuardDirection.
    int (*findGuardDirection)(int playerNumber);
};

// Whether swordsmen and squad leaders of every race suffer a third less from distant attacks.
// Switched off because the user fears for the balance of the game.
constexpr bool kAreSwordsmenShielded = false;

bool isCombatCodeSupported(const uint8_t* gameImageBase);
bool installCombatHooks(uint8_t* gameImageBase, const CombatCallbacks& combatCallbacks);

// Hits are only a few points, so the seed decides which ones are rounded up: on average exactly a third is missing.
// Every third hit of a single point is blocked, or squad leaders, whom most arrows cost one point, would gain nothing.
int removeThird(int damage, uint32_t roundingSeed);

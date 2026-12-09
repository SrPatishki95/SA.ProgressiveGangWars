#include "plugin.h"
#include "CGangWars.h"
#include "CGame.h"
#include "CStats.h"
#include "CTheScripts.h"
#include "CMenuManager.h"
#include "CTimer.h"
#include "CCutsceneMgr.h"
#include "CTheZones.h"
#include "CZone.h"
#include "CHud.h"
#include <windows.h>

using namespace plugin;

static bool gWeForcedActive = false;
static bool gF11Down = false;

// Tecla rapida F11 para recuperar territorios perdidos instantaneamente
static void HandleQuickClaimHotkey() {
    bool f11Pressed = (GetAsyncKeyState(VK_F11) & 0x8000) != 0;
    if (f11Pressed && !gF11Down) {
        gF11Down = true;

        CPlayerPed *player = FindPlayerPed();
        if (player) {
            CVector pos = player->GetPosition();
            CZone *zone = nullptr;
            CZoneInfo *info = CTheZones::GetZoneInfo(&pos, &zone);

            if (zone && info) {
                unsigned char *densities = reinterpret_cast<unsigned char *>(info);

                bool hasAnyGang = false;
                for (int g = 0; g < 10; ++g) {
                    if (densities[g] > 0) {
                        hasAnyGang = true;
                        break;
                    }
                }

                if (hasAnyGang) {
                    for (int g = 0; g < 10; ++g) {
                        densities[g] = (g == 1) ? 40 : 0; // 1 = Grove Street
                    }
                    short zoneIndex = static_cast<short>(info - reinterpret_cast<CZoneInfo *>(CTheZones::ZoneInfoArray));
                    if (zoneIndex >= 0 && zoneIndex < 1300) {
                        CTheZones::SetZoneRadarColours(zoneIndex, 1, 25, 175, 25);
                    }
                    CHud::SetHelpMessage("Territorio recuperado para Grove Street.", true, false, false);
                } else {
                    CHud::SetHelpMessage("Esta zona no pertenece a ninguna banda.", true, false, false);
                }
            }
        }
    } else if (!f11Pressed) {
        gF11Down = false;
    }
}

class ProgressiveGangWarsPlugin {
public:
    ProgressiveGangWarsPlugin() {
        Events::gameProcessEvent += [] {
            if (FrontEndMenuManager.m_bMenuActive || CTimer::m_UserPause || CCutsceneMgr::ms_running) {
                return;
            }

            if (CTheScripts::IsPlayerOnAMission() || CGame::currArea != 0) {
                if (gWeForcedActive) {
                    CGangWars::bGangWarsActive = false;
                    gWeForcedActive = false;
                }
                return;
            }

            // 1. DESBLOQUEO DE GUERRAS POR ISLA
            int citiesUnlocked = static_cast<int>(CStats::GetStatValue(181));
            int currentIsland = CGame::currLevel;

            bool shouldAllowOnThisIsland = false;
            if (currentIsland == 2 && citiesUnlocked >= 1) {
                shouldAllowOnThisIsland = true;
            } else if (currentIsland == 3 && citiesUnlocked >= 2) {
                shouldAllowOnThisIsland = true;
            } else if (currentIsland == 0 && citiesUnlocked >= 1) {
                shouldAllowOnThisIsland = true;
            }

            if (shouldAllowOnThisIsland) {
                if (!CGangWars::bGangWarsActive) {
                    CGangWars::bGangWarsActive = true;
                    gWeForcedActive = true;
                }
            } else {
                if (gWeForcedActive) {
                    CGangWars::bGangWarsActive = false;
                    gWeForcedActive = false;
                }
            }

            // 2. FRENAR ATAQUES ALEATORIOS LEJANOS
            if (static_cast<int>(CGangWars::State) == 0) {
                CGangWars::TimeTillNextAttack = 60000.0f;
            }

            // 3. TECLA F11 PARA RECUPERAR BARRIOS
            HandleQuickClaimHotkey();
        };
    }
} gProgressiveGangWars;

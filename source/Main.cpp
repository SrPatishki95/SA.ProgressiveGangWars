#include "plugin.h"
#include "CGangWars.h"
#include "CGame.h"
#include "CStats.h"
#include "CTheScripts.h"
#include "CMenuManager.h"
#include "CTimer.h"
#include "CCutsceneMgr.h"

using namespace plugin;

static bool gWeForcedActive = false;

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

            // 1. DESBLOQUEO PROGRESIVO DE GUERRAS POR ISLA
            int citiesUnlocked = static_cast<int>(CStats::GetStatValue(181));
            int currentIsland = CGame::currLevel;

            bool shouldAllowOnThisIsland = false;
            if (currentIsland == 2 && citiesUnlocked >= 1) {
                shouldAllowOnThisIsland = true; // San Fierro
            } else if (currentIsland == 3 && citiesUnlocked >= 2) {
                shouldAllowOnThisIsland = true; // Las Venturas
            } else if (currentIsland == 0 && citiesUnlocked >= 1) {
                shouldAllowOnThisIsland = true; // Campo / Desierto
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

            // 2. EVITAR ATAQUES ALEATORIOS DE OTRAS ISLAS (Patea el timer sin tocar territorios)
            if (static_cast<int>(CGangWars::State) == 0) {
                CGangWars::TimeTillNextAttack = CTimer::m_snTimeInMilliseconds + 60000;
            }
        };
    }
} gProgressiveGangWars;

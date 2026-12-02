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
            // No tocar nada en menus, pausa o cinematicas
            if (FrontEndMenuManager.m_bMenuActive || CTimer::m_UserPause || CCutsceneMgr::ms_running) {
                return;
            }

            // Si estas adentro de una mision o un interior, restaurar para no romper nada
            if (CTheScripts::IsPlayerOnAMission() || CGame::currArea != 0) {
                if (gWeForcedActive) {
                    CGangWars::bGangWarsActive = false;
                    gWeForcedActive = false;
                }
                return;
            }

            // Stat 181 = Ciudades desbloqueadas (0: LS, 1: SF/Badlands, 2+: LV/Desierto)
            int citiesUnlocked = static_cast<int>(CStats::GetStatValue(181));
            int currentIsland = CGame::currLevel; // 0: Campo, 1: LS, 2: SF, 3: LV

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
                // En Los Santos respetamos la historia original
                if (gWeForcedActive) {
                    CGangWars::bGangWarsActive = false;
                    gWeForcedActive = false;
                }
            }
        };
    }
} gProgressiveGangWars;

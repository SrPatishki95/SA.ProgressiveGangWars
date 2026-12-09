#include "plugin.h"
#include "CGangWars.h"
#include "CGame.h"
#include "CStats.h"
#include "CTheScripts.h"
#include "CMenuManager.h"
#include "CTimer.h"
#include "CCutsceneMgr.h"
#include "CPools.h"
#include "CPedGroups.h"
#include "CZone.h"
#include <windows.h>

using namespace plugin;

static bool gWeForcedActive = false;
static bool gKeyGDown = false;

static bool IsGroveStreetHomie(CPed *ped) {
    if (!ped || !ped->IsAlive() || ped->IsPlayer())
        return false;

    // Banda Grove Street (PED_TYPE_GANG2) o skins clasicos de FAM1/FAM2/FAM3
    if (ped->m_nPedType == PED_TYPE_GANG2)
        return true;

    short m = ped->m_nModelIndex;
    return (m == 105 || m == 106 || m == 107);
}

static void HandleGangRecruitment() {
    CPlayerPed *player = FindPlayerPed();
    if (!player || !player->IsAlive() || !player->m_pPlayerData)
        return;

    bool isAiming = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    bool isGDown  = (GetAsyncKeyState('G') & 0x8000) != 0;

    // Mientras apuntas a un homie, aseguramos que sea reclutable (por si Beta Gang Wars lo spawneo por script)
    if (isAiming && CPools::ms_pPedPool) {
        CVector playerPos = player->GetPosition();
        for (int i = 0; i < CPools::ms_pPedPool->m_nSize; ++i) {
            CPed *ped = CPools::ms_pPedPool->GetAt(i);
            if (!IsGroveStreetHomie(ped)) continue;

            CVector pedPos = ped->GetPosition();
            float dx = pedPos.x - playerPos.x;
            float dy = pedPos.y - playerPos.y;
            if ((dx * dx + dy * dy) <= (10.0f * 10.0f)) {
                ped->m_nCreatedBy = 1; // PED_GAME
                ped->m_nPedType = PED_TYPE_GANG2;
            }
        }
    }

    // Si apretas G mientras apuntas, forzamos que entre a tu escuadron si el juego no lo metio solo
    if (isAiming && isGDown && !gKeyGDown) {
        gKeyGDown = true;

        int groupId = player->m_pPlayerData->m_nPlayerGroup;
        if (groupId >= 0 && groupId < 8 && CPools::ms_pPedPool) {
            CPedGroup &playerGroup = CPedGroups::ms_groups[groupId];
            if (playerGroup.m_groupMembership.CountMembers() < 7) {
                CVector playerPos = player->GetPosition();
                CPed *closestHomie = nullptr;
                float minDistSq = 100.0f; // Maximo 10 metros

                for (int i = 0; i < CPools::ms_pPedPool->m_nSize; ++i) {
                    CPed *ped = CPools::ms_pPedPool->GetAt(i);
                    if (!IsGroveStreetHomie(ped)) continue;
                    if (playerGroup.m_groupMembership.IsMember(ped)) continue;

                    CVector pedPos = ped->GetPosition();
                    float dx = pedPos.x - playerPos.x;
                    float dy = pedPos.y - playerPos.y;
                    float dSq = dx * dx + dy * dy;
                    if (dSq < minDistSq) {
                        minDistSq = dSq;
                        closestHomie = ped;
                    }
                }

                if (closestHomie) {
                    closestHomie->m_nCreatedBy = 1;
                    closestHomie->m_nPedType = PED_TYPE_GANG2;
                    playerGroup.m_groupMembership.AddFollower(closestHomie);
                }
            }
        }
    } else if (!isGDown) {
        gKeyGDown = false;
    }
}

static void FilterAttacksToCurrentIsland() {
    // State == 1 significa aviso de ataque defensivo ("Tu barrio esta siendo atacado")
    if (static_cast<int>(CGangWars::State) == 1 && CGangWars::pZoneToFightOver) {
        int attackedIsland = static_cast<int>(CGangWars::pZoneToFightOver->m_nLevel);
        int currentIsland = CGame::currLevel;

        // Si el barrio atacado pertenece a otra isla distinta a donde estas parado, cancelarlo
        if (attackedIsland != currentIsland) {
            CGangWars::EndGangWar(true);
        }
    }
}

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

            // 1. DESBLOQUEO DE GUERRAS POR ISLA
            int citiesUnlocked = static_cast<int>(CStats::GetStatValue(181));
            int currentIsland = CGame::currLevel; // 0: Campo, 1: LS, 2: SF, 3: LV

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

            // 2. DESBLOQUEO DE RECLUTAMIENTO DE HOMIES
            HandleGangRecruitment();

            // 3. CANCELAR ATAQUES DE OTRAS ISLAS
            FilterAttacksToCurrentIsland();
        };
    }
} gProgressiveGangWars;

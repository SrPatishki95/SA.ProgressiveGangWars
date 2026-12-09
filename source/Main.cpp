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
#include "CHud.h"
#include <windows.h>

using namespace plugin;

static bool gWeForcedActive = false;
static bool gKeyGDown = false;

static bool IsGroveStreetHomie(CPed *ped) {
    if (!ped || !ped->IsAlive() || ped->IsPlayer())
        return false;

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

    if (isAiming && CPools::ms_pPedPool) {
        CVector playerPos = player->GetPosition();
        for (int i = 0; i < CPools::ms_pPedPool->m_nSize; ++i) {
            CPed *ped = CPools::ms_pPedPool->GetAt(i);
            if (!IsGroveStreetHomie(ped)) continue;

            CVector pedPos = ped->GetPosition();
            float dx = pedPos.x - playerPos.x;
            float dy = pedPos.y - playerPos.y;
            if ((dx * dx + dy * dy) <= (12.0f * 12.0f)) {
                ped->m_nCreatedBy = 1; // PED_GAME
                ped->m_nPedType = PED_TYPE_GANG2;
            }
        }
    }

    if (isAiming && isGDown && !gKeyGDown) {
        gKeyGDown = true;

        int groupId = player->m_pPlayerData->m_nPlayerGroup;
        if (groupId < 0 || groupId >= 8)
            groupId = 0;

        if (CPools::ms_pPedPool) {
            // Activamos el grupo y nos aseguramos de que CJ sea el lider
            CPedGroups::ms_activeGroups[groupId] = true;
            CPedGroup &playerGroup = CPedGroups::ms_groups[groupId];
            playerGroup.m_groupMembership.SetLeader(player);

            if (playerGroup.m_groupMembership.CountMembers() < 7) {
                CVector playerPos = player->GetPosition();
                CPed *closestHomie = nullptr;
                float minDistSq = 144.0f; // 12 metros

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
                    CHud::SetHelpMessage("Homie sumado a tu banda.", true, false, false);
                } else {
                    CHud::SetHelpMessage("No se detecto ningun homie de Grove cerca.", true, false, false);
                }
            } else {
                CHud::SetHelpMessage("Tu banda ya esta llena.", true, false, false);
            }
        }
    } else if (!isGDown) {
        gKeyGDown = false;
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

            // 2. EVITAR ATAQUES ALEATORIOS DE OTRAS ISLAS (Patea el timer hacia adelante sin tocar territorios)
            if (static_cast<int>(CGangWars::State) == 0) {
                CGangWars::TimeTillNextAttack = CTimer::m_snTimeInMilliseconds + 60000;
            }

            // 3. RECLUTAMIENTO DE HOMIES
            HandleGangRecruitment();
        };
    }
} gProgressiveGangWars;

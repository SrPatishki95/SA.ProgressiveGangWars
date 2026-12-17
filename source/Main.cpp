#include "plugin.h"
#include "CGangWars.h"
#include "CGame.h"
#include "CStats.h"
#include "CTheScripts.h"
#include "CMenuManager.h"
#include "CTimer.h"
#include "CCutsceneMgr.h"
#include "CCheat.h"
#include "CTheZones.h"
#include "CZone.h"
#include "CPools.h"
#include "CPedGroups.h"
#include "CHud.h"
#include <cmath>
#include <windows.h>

using namespace plugin;

static bool gWeForcedActive = false;
static bool gWeEnabledRecruitCheat = false;
static bool gF11Down = false;

static bool IsGroveStreetHomie(CPed *ped) {
    if (!ped || !ped->IsAlive() || ped->IsPlayer())
        return false;

    if (ped->m_nPedType == PED_TYPE_GANG2)
        return true;

    short m = ped->m_nModelIndex;
    return (m == 105 || m == 106 || m == 107);
}

// Destraba reclutamiento nativo (9mm normal que nunca se traba) al apuntar a Grove
static void HandleNativeRecruitHelper() {
    CPlayerPed *player = FindPlayerPed();
    if (!player || !player->IsAlive()) {
        if (gWeEnabledRecruitCheat) {
            CCheat::m_aCheatsActive[CHEAT_WANNA_BE_IN_MY_GANG] = false;
            gWeEnabledRecruitCheat = false;
        }
        return;
    }

    bool isAiming = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    bool aimingAtGrove = false;

    if (isAiming && CPools::ms_pPedPool) {
        CVector playerPos = player->GetPosition();
        float rot = player->GetHeading();
        float fwdX = -sinf(rot);
        float fwdY = cosf(rot);

        CPed *bestPed = nullptr;
        float bestScore = -1.0f;

        for (int i = 0; i < CPools::ms_pPedPool->m_nSize; ++i) {
            CPed *ped = CPools::ms_pPedPool->GetAt(i);
            if (!ped || !ped->IsAlive() || ped->IsPlayer()) continue;

            CVector diff = ped->GetPosition() - playerPos;
            float dist = diff.Magnitude();
            if (dist > 14.0f || dist < 0.1f) continue;

            float dot = (diff.x * fwdX + diff.y * fwdY) / dist;
            if (dot > 0.5f && dot > bestScore) {
                bestScore = dot;
                bestPed = ped;
            }
        }

        if (bestPed && IsGroveStreetHomie(bestPed)) {
            aimingAtGrove = true;
            bestPed->m_nCreatedBy = 1;
            bestPed->m_nPedType = PED_TYPE_GANG2;
        }
    }

    if (aimingAtGrove) {
        if (!CCheat::m_aCheatsActive[CHEAT_WANNA_BE_IN_MY_GANG]) {
            CCheat::m_aCheatsActive[CHEAT_WANNA_BE_IN_MY_GANG] = true;
            gWeEnabledRecruitCheat = true;
        }
    } else {
        if (gWeEnabledRecruitCheat) {
            CCheat::m_aCheatsActive[CHEAT_WANNA_BE_IN_MY_GANG] = false;
            gWeEnabledRecruitCheat = false;
        }
    }
}

// Solo proteccion contra atropellos de autos locos para tu escuadron
static void HandleSquadCarImmunity() {
    CPlayerPed *player = FindPlayerPed();
    if (!player || !player->IsAlive() || !player->m_pPlayerData || !CPools::ms_pPedPool)
        return;

    int groupId = player->m_pPlayerData->m_nPlayerGroup;
    bool groupActive = (groupId >= 0 && groupId < 8 && CPedGroups::ms_activeGroups[groupId]);

    for (int i = 0; i < CPools::ms_pPedPool->m_nSize; ++i) {
        CPed *homie = CPools::ms_pPedPool->GetAt(i);
        if (!IsGroveStreetHomie(homie)) continue;

        bool inSquad = groupActive && CPedGroups::ms_groups[groupId].m_groupMembership.IsMember(homie);
        homie->bCollisionProof = inSquad;
    }
}

// Tecla rapida F11 para recuperar territorios perdidos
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
                    densities[11] = 25;
                    densities[12] = 175;
                    densities[13] = 25;
                    if (densities[14] < 100) densities[14] = 150;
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
                if (gWeEnabledRecruitCheat) {
                    CCheat::m_aCheatsActive[CHEAT_WANNA_BE_IN_MY_GANG] = false;
                    gWeEnabledRecruitCheat = false;
                }
                return;
            }

            if (CTheScripts::IsPlayerOnAMission() || CGame::currArea != 0) {
                if (gWeForcedActive) {
                    CGangWars::bGangWarsActive = false;
                    gWeForcedActive = false;
                }
                if (gWeEnabledRecruitCheat) {
                    CCheat::m_aCheatsActive[CHEAT_WANNA_BE_IN_MY_GANG] = false;
                    gWeEnabledRecruitCheat = false;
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

            // 2. RECLUTAMIENTO, ANTI-ATROPELLOS Y F11
            HandleNativeRecruitHelper();
            HandleSquadCarImmunity();
            HandleQuickClaimHotkey();
        };
    }
} gProgressiveGangWars;

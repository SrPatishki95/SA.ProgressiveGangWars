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
#include "CPickups.h"
#include "CPickup.h"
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

// Ranking de armas para que solo cambien por una estrictamente mejor
static int GetWeaponTier(int weaponId) {
    switch (weaponId) {
    case 0: // Puno
        return 0;
    case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: // Cuerpo a cuerpo
        return 1;
    case 22: // Pistola 9mm
        return 2;
    case 23: // Silenciada
        return 3;
    case 28: // Micro Uzi
    case 32: // Tec-9
        return 4;
    case 24: // Desert Eagle
    case 25: // Escopeta comun
    case 26: // Escopeta recortada
        return 5;
    case 29: // MP5
    case 27: // SPAS-12
    case 33: // Rifle de caza
        return 6;
    case 30: // AK-47
    case 31: // M4
        return 7;
    default:
        return -1; // Ignorar explosivos, lanzacohetes y armas raras
    }
}

// Activa temporalmente CHEAT_WANNA_BE_IN_MY_GANG (SJMAHPE) SOLO mientras apuntas a un homie de verde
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

// Looting tactico + Agachado en tiroteos para los homies de tu escuadron
static void HandleTacticalHomies() {
    CPlayerPed *player = FindPlayerPed();
    if (!player || !player->IsAlive() || !player->m_pPlayerData || !CPools::ms_pPedPool)
        return;

    int groupId = player->m_pPlayerData->m_nPlayerGroup;
    if (groupId < 0 || groupId >= 8 || !CPedGroups::ms_activeGroups[groupId])
        return;

    CPedGroup &playerGroup = CPedGroups::ms_groups[groupId];
    CVector playerPos = player->GetPosition();
    bool playerInCar = player->bInVehicle;

    for (int i = 0; i < CPools::ms_pPedPool->m_nSize; ++i) {
        CPed *homie = CPools::ms_pPedPool->GetAt(i);
        if (!homie || !homie->IsAlive() || homie->IsPlayer()) continue;
        if (!playerGroup.m_groupMembership.IsMember(homie)) continue;
        if (homie->bInVehicle) continue;

        CVector homiePos = homie->GetPosition();
        float dxP = homiePos.x - playerPos.x;
        float dyP = homiePos.y - playerPos.y;
        float distToPlayerSq = dxP * dxP + dyP * dyP;

        // 1. LOOTING TACTICO (Radio de 4 metros sobre armas tiradas por enemigos)
        CWeapon *curWep = homie->GetWeapon();
        int curWepId = curWep ? static_cast<int>(curWep->m_eWeaponType) : 0;
        int curTier = GetWeaponTier(curWepId);
        if (curTier < 0) curTier = 0;

        for (unsigned int p = 0; p < 620; ++p) {
            CPickup &pickup = CPickups::aPickUps[p];
            if (pickup.m_nPickupType != PICKUP_ONCE &&
                pickup.m_nPickupType != PICKUP_ONCE_TIMEOUT &&
                pickup.m_nPickupType != PICKUP_ONCE_TIMEOUT_SLOW) {
                continue;
            }
            if (pickup.m_nFlags.bDisabled) continue;

            int dropWepId = CPickups::WeaponForModel(pickup.m_nModelIndex);
            int dropTier = GetWeaponTier(dropWepId);
            if (dropTier <= curTier) continue;

            CVector pPos = pickup.GetPosn();
            float dx = homiePos.x - pPos.x;
            float dy = homiePos.y - pPos.y;
            float dz = homiePos.z - pPos.z;
            if ((dx * dx + dy * dy + dz * dz) <= (4.0f * 4.0f)) {
                eWeaponType newWep = static_cast<eWeaponType>(dropWepId);
                homie->GiveWeapon(newWep, 500, false);
                homie->SetCurrentWeapon(newWep);
                pickup.Remove();
                curTier = dropTier;
                break;
            }
        }

        // 2. AGACHARSE EN COMBATE (Tarea secundaria nativa)
        if (homie->m_pIntelligence) {
            homie->bNotAllowedToDuck = false;
            homie->bCrouchWhenShooting = true;

            bool isFightingWithGun = (homie->bFiringWeapon || homie->bIsAimingGun || homie->m_pIntelligence->GetTaskUseGun() != nullptr);
            bool shouldStandUp = playerInCar || distToPlayerSq > (18.0f * 18.0f);

            if (shouldStandUp) {
                if (homie->bIsDucking) {
                    homie->m_pIntelligence->ClearTaskDuckSecondary();
                }
            } else if (isFightingWithGun) {
                if (!homie->bIsDucking) {
                    homie->m_pIntelligence->SetTaskDuckSecondary(2500);
                }
            }
        }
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

            // 2. FRENAR ATAQUES ALEATORIOS LEJANOS
            if (static_cast<int>(CGangWars::State) == 0) {
                CGangWars::TimeTillNextAttack = 60000.0f;
            }

            // 3. RECLUTAMIENTO, TACTICA DE HOMIES Y F11
            HandleNativeRecruitHelper();
            HandleTacticalHomies();
            HandleQuickClaimHotkey();
        };
    }
} gProgressiveGangWars;

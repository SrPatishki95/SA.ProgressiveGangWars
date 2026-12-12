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
#include "CPools.h"
#include "CPedGroups.h"
#include "CStreaming.h"
#include "CAnimManager.h"
#include "CHud.h"
#include <cmath>
#include <windows.h>

using namespace plugin;

static bool gWeForcedActive = false;
static bool gF11Down = false;
static bool gKeyGDown = false;
static bool gAkAssetsLoaded = false;

static bool IsGroveStreetHomie(CPed *ped) {
    if (!ped || !ped->IsAlive() || ped->IsPlayer())
        return false;

    if (ped->m_nPedType == PED_TYPE_GANG2)
        return true;

    short m = ped->m_nModelIndex;
    return (m == 105 || m == 106 || m == 107);
}

// Reclutamiento nativo oficial usando CPlayerPed::MakeThisPedJoinOurGroup (cero trucos!)
static void HandleOfficialRecruitment() {
    CPlayerPed *player = FindPlayerPed();
    if (!player || !player->IsAlive() || !player->m_pPlayerData || !CPools::ms_pPedPool)
        return;

    bool isAiming = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    bool isGDown  = (GetAsyncKeyState('G') & 0x8000) != 0;

    if (isAiming && isGDown && !gKeyGDown) {
        gKeyGDown = true;

        CVector playerPos = player->GetPosition();
        float rot = player->GetHeading();
        float fwdX = -sinf(rot);
        float fwdY = cosf(rot);

        CPed *bestPed = nullptr;
        float bestScore = -1.0f;

        for (int i = 0; i < CPools::ms_pPedPool->m_nSize; ++i) {
            CPed *ped = CPools::ms_pPedPool->GetAt(i);
            if (!IsGroveStreetHomie(ped)) continue;

            CVector diff = ped->GetPosition() - playerPos;
            float dist = diff.Magnitude();
            if (dist > 14.0f || dist < 0.1f) continue;

            float dot = (diff.x * fwdX + diff.y * fwdY) / dist;
            if (dot > 0.5f && dot > bestScore) {
                bestScore = dot;
                bestPed = ped;
            }
        }

        if (bestPed) {
            int groupId = player->m_pPlayerData->m_nPlayerGroup;
            int inAnyGroup = 0;
            for (int g = 0; g < 8; ++g) {
                if (CPedGroups::ms_activeGroups[g] && CPedGroups::ms_groups[g].m_groupMembership.IsMember(bestPed)) {
                    inAnyGroup = g + 1;
                    break;
                }
            }

            char msg[128];
            int respect68 = static_cast<int>(CStats::GetStatValue(68));
            wsprintfA(msg, "Type:%d Grp:%d MyGrp:%d R68:%d",
                      (int)bestPed->m_nPedType,
                      inAnyGroup,
                      groupId,
                      respect68);
            CHud::SetHelpMessage(msg, true, false, false);

            // Si el homie ya estaba metido en otro grupo distinto al tuyo, lo liberamos
            if (inAnyGroup > 0 && (inAnyGroup - 1) != groupId) {
                CPedGroups::RemoveGroup(inAnyGroup - 1);
            }

            bool canJoin = true;
            if (groupId >= 0 && groupId < 8 && CPedGroups::ms_activeGroups[groupId]) {
                CPedGroup &playerGroup = CPedGroups::ms_groups[groupId];
                if (playerGroup.m_groupMembership.IsMember(bestPed) ||
                    playerGroup.m_groupMembership.CountMembers() >= 7) {
                    canJoin = false;
                }
            }

            if (canJoin) {
                bestPed->m_nCreatedBy = 1;
                bestPed->m_nPedType = PED_TYPE_GANG2;
                player->MakeThisPedJoinOurGroup(bestPed);
            }
        } else {
            CHud::SetHelpMessage("No detecto homie en la mira.", true, false, false);
        }
    } else if (!isGDown) {
        gKeyGDown = false;
    }
}

// Carga rifle.ifp + AK-47, equipa a Grove y activa agachado + anti-atropellos
static void HandleHomiesGearAndTactics() {
    CPlayerPed *player = FindPlayerPed();
    if (!player || !player->IsAlive() || !player->m_pPlayerData || !CPools::ms_pPedPool)
        return;

    // Cargar el modelo 3D de la AK-47 (355) y sus animaciones de dos manos (rifle.ifp)
    if (!gAkAssetsLoaded) {
        CStreaming::RequestModel(355, 2);
        int rifleAnimBlock = CAnimManager::GetAnimationBlockIndex("rifle");
        if (rifleAnimBlock >= 0) {
            CStreaming::RequestModel(rifleAnimBlock + 25575, 2);
        }
        CStreaming::LoadAllRequestedModels(false);
        gAkAssetsLoaded = true;
    }

    int groupId = player->m_pPlayerData->m_nPlayerGroup;
    bool groupActive = (groupId >= 0 && groupId < 8 && CPedGroups::ms_activeGroups[groupId]);
    CVector playerPos = player->GetPosition();
    bool playerInCar = player->bInVehicle;

    for (int i = 0; i < CPools::ms_pPedPool->m_nSize; ++i) {
        CPed *homie = CPools::ms_pPedPool->GetAt(i);
        if (!IsGroveStreetHomie(homie)) continue;

        // 1. FORZAR AK-47 (30) con limpieza total de armas viejas y tareas secundarias
        if (!homie->bInVehicle) {
            CWeapon *curWep = homie->GetWeapon();
            int curWepId = curWep ? static_cast<int>(curWep->m_eWeaponType) : 0;

            if (curWepId != 30) {
                homie->ClearWeapons();
                eWeaponType ak47 = static_cast<eWeaponType>(30);
                homie->GiveWeapon(ak47, 500, false);
                homie->SetCurrentWeapon(ak47);

                if (homie->m_pIntelligence) {
                    homie->m_pIntelligence->ClearTasks(true, true);
                }
            }
        }

        // 2. INMUNIDAD A ATROPELLOS + AGACHADO TACTICO (solo en tu escuadron)
        bool inSquad = groupActive && CPedGroups::ms_groups[groupId].m_groupMembership.IsMember(homie);
        homie->bCollisionProof = inSquad;

        if (inSquad && !homie->bInVehicle && homie->m_pIntelligence) {
            CVector homiePos = homie->GetPosition();
            float dxP = homiePos.x - playerPos.x;
            float dyP = homiePos.y - playerPos.y;
            float distToPlayerSq = dxP * dxP + dyP * dyP;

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
        Events::initGameEvent += [] {
            gAkAssetsLoaded = false;
        };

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

            // 3. RECLUTAMIENTO OFICIAL, AK-47 + ANIMACIONES + ANTI-ATROPELLOS + AGACHADO + F11
            HandleOfficialRecruitment();
            HandleHomiesGearAndTactics();
            HandleQuickClaimHotkey();
        };
    }
} gProgressiveGangWars;

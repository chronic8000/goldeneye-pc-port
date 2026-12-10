/*
 * D1301–D1303: Game.FullMpArsenal / Game.MpDualWield — SP weapons in MP pools,
 * themed weapon-set packs, dual-wield when player count > 1. Weapon-set pick
 * is the in-game MP Weapons menu only (Game.FullMpArsenal unlocks the packs).
 * Port ini only; default off.
 */
#include <ultra64.h>
#include <bondconstants.h>

#include "config.h"
#include "mparsenal.h"
#include "system.h"
#include "mp_weapon.h"
#include "bondinv.h"
#include "bondview.h"

extern s32 portCutContent;
extern s32 num_chars_selectable_mp;
extern void portExtendedMpRosterApply(void);
extern struct player *g_CurrentPlayer;
extern struct player *g_playerPointers[];

s32 portFullMpArsenal = 0;
s32 portMpDualWield = 0;
s32 portDevGiveAll = 0;
s32 portMpRosterExtras = 0; /* appended outfit variants live when FullMpArsenal or CutContent */

/* Extra selectable count beyond the vanilla 0x40 table when extras are on.
 * D1302: +Natalya jungle + unused blue dress (Xenia portrait). */
#define MP_ROSTER_EXTRA_COUNT 7

#define MPARSENAL_VANILLA_SETS 14
#define MPARSENAL_EXTRA_SETS   13 /* Full Arsenal + 12 themed packs */

/*
 * Labels must match mp_weapon_set_text_table order in mp_weapon.c.
 * Indices 14+ are English-only (PAL LmpweaponsP ROM bank has no slots for them).
 */
static const char *const kWeaponSetNames[] = {
    "Slappers only",
    "Pistols",
    "Throwing knives",
    "Automatics",
    "Power weapons",
    "Sniper rifles",
    "Grenades",
    "Remote mines",
    "Grenade launchers",
    "Timed mines",
    "Proximity mines",
    "Rockets",
    "Lasers",
    "Golden Gun",
    "Full Arsenal",
    "PP7s",
    "SMGs",
    "Assault rifles",
    "Shotguns",
    "Close combat",
    "Silenced",
    "Handguns",
    "Heavy weapons",
    "Explosives",
    "Special agents",
    "Military mix",
    "Spy gadgets",
    "Variety pack",
};

void mparsenalRegisterConfig(void)
{
    /* Keys also registered from video.c / devmenu so they appear before configLoad. */
    (void)0;
}

void mparsenalApply(void)
{
    portExtendedMpRosterApply();
    /* Outfit-variant extras sit after the 64-entry Rare table. */
    portMpRosterExtras = (portFullMpArsenal || portCutContent) ? 1 : 0;
    if (portMpRosterExtras && num_chars_selectable_mp >= 0x40)
        num_chars_selectable_mp = 0x40 + MP_ROSTER_EXTRA_COUNT;
    sysLogPrintf(LOG_INFO,
                 "mparsenal: FullMpArsenal=%d MpDualWield=%d DevGiveAll=%d roster=%d sets=%d",
                 (int)portFullMpArsenal, (int)portMpDualWield, (int)portDevGiveAll,
                 (int)num_chars_selectable_mp, mparsenalWeaponSetCount());
}

int mparsenalFullArsenal(void)
{
    return portFullMpArsenal != 0;
}

void mparsenalSetFullArsenal(int on)
{
    portFullMpArsenal = on ? 1 : 0;
    if (!portFullMpArsenal && getMPWeaponSet() >= MPARSENAL_VANILLA_SETS)
        setMPWeaponSet(0);
    mparsenalApply();
}

int mparsenalMpDualWield(void)
{
    return portMpDualWield != 0;
}

int mparsenalDevGiveAll(void)
{
    return portDevGiveAll != 0;
}

int mparsenalWeaponSetCount(void)
{
    return portFullMpArsenal ? (MPARSENAL_VANILLA_SETS + MPARSENAL_EXTRA_SETS)
                             : MPARSENAL_VANILLA_SETS;
}

const char *mparsenalWeaponSetName(int index)
{
    int n = (int)(sizeof(kWeaponSetNames) / sizeof(kWeaponSetNames[0]));

    if (index < 0 || index >= n)
        return NULL;
    return kWeaponSetNames[index];
}

void mparsenalSetDevGiveAll(int on)
{
    int i;

    portDevGiveAll = on ? 1 : 0;
    /* Live seats: same flag the All Guns cheat uses. Title has no players. */
    if (g_CurrentPlayer)
        bondinvSetAllGunsFlag(portDevGiveAll);
    for (i = 0; i < MAX_PLAYER_COUNT; i++) {
        if (g_playerPointers[i])
            g_playerPointers[i]->equipallguns = portDevGiveAll;
    }
}

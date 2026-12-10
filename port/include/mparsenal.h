#ifndef PORT_MPARSENAL_H
#define PORT_MPARSENAL_H

/*
 * D1301–D1303: Full MP arsenal + dual-wield + themed weapon-set packs
 * (Game.FullMpArsenal / Game.MpDualWield). Default off; Original N64 preset
 * forces off. Vanilla weapon-set tables unchanged when the flag is 0.
 */

#ifdef __cplusplus
extern "C" {
#endif

void mparsenalRegisterConfig(void);
void mparsenalApply(void);

int mparsenalFullArsenal(void);
int mparsenalMpDualWield(void);
int mparsenalDevGiveAll(void);

/* Weapon-set count: 14 vanilla, +13 themed packs when FullMpArsenal is on. */
int mparsenalWeaponSetCount(void);

/* English label for port-only set indices (in-game MP Weapons menu). */
const char *mparsenalWeaponSetName(int index);

/* Toggle from the multiplayer setup screen (same Game.FullMpArsenal ini key). */
void mparsenalSetFullArsenal(int on);

/* Optional ini sandbox (Debug.DevGiveAll): All Guns on next seat init / live. */
void mparsenalSetDevGiveAll(int on);

#ifdef __cplusplus
}
#endif

#endif /* PORT_MPARSENAL_H */

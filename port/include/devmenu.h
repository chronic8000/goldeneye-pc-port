#ifndef PORT_DEVMENU_H
#define PORT_DEVMENU_H

/*
 * Developer F10 page and texture-audit helpers (D1279 / D1280).
 * Inert unless --devmenu, GE_DEVMENU=1, or Debug.DevMenu=1 in ge007.ini.
 * (Not "-d": that is Rare's leftover Indy debug token, separate from this page.)
 */

#ifdef __cplusplus
extern "C" {
#endif

/* Register Debug.* keys before configLoad so ge007.ini values apply. */
void devmenuRegisterConfig(void);
void devmenuInit(void);
int  devmenuEnabled(void);

int  devmenuLevelCount(void);
int  devmenuLevelId(int index);
void devmenuLevelLabel(int index, char *out, int n);

int  devmenuSelectedIndex(void);
void devmenuCycleLevel(int dir);
int  devmenuDifficulty(void);
void devmenuCycleDifficulty(int dir);
int  devmenuForce2p(void);
void devmenuSetForce2p(int on);

void devmenuLaunchSelected(void);
void devmenuStartTexAudit(unsigned frames);
void devmenuFrameTick(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_DEVMENU_H */
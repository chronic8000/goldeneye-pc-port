#ifndef PORT_NET_NETMENU_H
#define PORT_NET_NETMENU_H

/*
 * D1067 / D1305: the in-game co-op + MP host UI model -- the "Online" page of
 * the F10 options overlay / front-end PC Options (port/src/optionsoverlay.c
 * draws and routes; this file owns the persisted fields, the text editor and
 * the Host / Join / Leave / Start actions). GE_ONLINE only.
 *
 * Persisted in ge007.ini: Net.Name, Net.HostPort, Net.JoinAddress,
 * Net.CoopMission, Net.CoopDifficulty, Net.MpStage, Net.MpCharHost,
 * Net.MpCharGuest. Game.FullMpArsenal / mp_weapon_set are the shared MP keys.
 */

#include <SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { NETMENU_NAME = 0, NETMENU_PORT, NETMENU_ADDR, NETMENU_FIELDS };

void netmenuFieldText(int field, char *out, int n);

void netmenuEditBegin(int field);
int  netmenuEditActive(void);
int  netmenuEditKeyDown(const SDL_KeyboardEvent *ev);
void netmenuEditText(const char *utf8);

void netmenuHost(void);
void netmenuJoin(void);
void netmenuLeave(void);

/* Co-op mission picker + MP host match options (weapon set, chars, stage). */
enum {
    NETMENU_COOP_MISSION = 0,
    NETMENU_COOP_DIFF,
    NETMENU_COOP_START,
    NETMENU_MP_FULLARSENAL,
    NETMENU_MP_WEAPONSET,
    NETMENU_MP_STAGE,
    NETMENU_MP_CHAR_HOST,
    NETMENU_MP_CHAR_GUEST
};
void netmenuCoopCycle(int what, int dir);
void netmenuCoopText(int what, char *out, int n);
int  netmenuCoopStart(void);

/* Apply Online-page host/guest character picks to player_char[]. */
void netmenuApplySeatedChars(void);
/* Snapshot in-game MP picks into the Online-page fields (so F10 matches). */
void netmenuCaptureFromGameMp(void);

int  netmenuStatus(char *out, int n);

const char *netmenuName(void);
const char *netmenuJoinAddress(void);
int  netmenuHostPort(void);

void netmenuHarnessTick(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_NET_NETMENU_H */

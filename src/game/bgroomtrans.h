#ifndef _UNK_0BC530_H_
#define _UNK_0BC530_H_
#include <ultra64.h>

void setPlayerRoomField(s32 param_1);
void updateRoomStatusFlags(void);
void getRoomPositionScaledByIndex(s32 index, struct coord3d *param_2);
Gfx * applyRoomMatrixToDisplayList(Gfx *DL, s32 index);
#ifdef PORT
/* D1248: room matrix + HD vtx-scale undo for N64-unit room-space verts
 * (explosions / smoke / scorches / impacts / glass). HD room draws keep
 * applyRoomMatrixToDisplayList. */
Gfx * applyRoomMatrixToDisplayListN64Verts(Gfx *DL, s32 index);
#endif
struct coord3d* getRoomPositionByIndex(s32 roomID);

#endif

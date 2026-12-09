/*
 * XBLA front-end HD: gun-barrel intro backdrop + blood drip, and menu icons
 * (folder X/check, MP stage thumbnails) from files/texture/ CAFF .rba files.
 *
 * Barrel/blood have no IMAGE_* texnums (RLE / in-exe streams), so they are
 * drawn through hooks. Icons are written into mods/xbla/textures/<texnum>.png
 * for Video.TexturePack=xbla.
 */
#ifndef PORT_XBLAFRONT_H
#define PORT_XBLAFRONT_H

#include <ultra64.h>

struct FolderSelectColour;

#ifdef __cplusplus
extern "C" {
#endif

/* Decode barrel + titleblood into host images; when writeIcons, also emit
 * menu/MP icon PNGs under mods/xbla/textures/. Safe to call every boot. */
void xblaFrontBoot(const char *files, int writeIcons);

/* Returns non-NULL gdl when the HD barrel backdrop was drawn; NULL = use N64. */
Gfx *xblaFrontFolderBg(Gfx *gdl, s32 xOffset, struct FolderSelectColour *topColour,
                       struct FolderSelectColour *bottomColour);
/* Intro blood: 1 when HD frames are active (caller should skip N64 path). */
int xblaFrontBloodStart(void);
int xblaFrontBloodAdvance(void); /* returns 1 when finished */
Gfx *xblaFrontBloodOverlay(Gfx *gdl); /* NULL = use N64 overlay */

/* Shared with xbla.c's importer. */
int xblaWritePng(const char *path, const uint8_t *rgba, int w, int h);

#ifdef __cplusplus
}
#endif

#endif

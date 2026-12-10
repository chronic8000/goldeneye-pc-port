#ifndef INTROCAPTION_H
#define INTROCAPTION_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* D1297/D1299: Michroma (or GE_INTROFONT) replaces N64 bitmap fonts for
 * on-screen text when data/fonts/Michroma-Regular.ttf is present.
 * Falls back to Zurich / Bank Gothic otherwise. */

/* --- Intro title card (CAMERAMODE_INTRO location labels) --- */
void introCaptionSetIntroPass(int on);
void introCaptionDismiss(void);
int introCaptionReplaceN64(const char *text);

/* --- Attract cast name labels (Also Featuring / character names) --- */
int hudTtfAvailable(void);
int hudTtfMeasure(int32_t *textheight, int32_t *textwidth,
                  const char *text, int32_t lineheight);
/* Positioned label; colour is RGBA8888. Returns 1 if N64 textRender should skip. */
int hudTtfDraw(const char *text, int32_t *x, int32_t *y,
               uint32_t colour, uint32_t outline, int32_t lineheight, int outlined);

/* After HUD/overlay DLs each present. */
void introCaptionPresent(void);

#ifdef __cplusplus
}
#endif

#endif

/*
 * XBLA front-end HD (intro gun-barrel + menus). See port/include/xblafront.h.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ultra64.h>

#include "bondtypes.h"
#include "system.h"
#include "texpack.h"
#include "xblafront.h"
#include "xblacaff.h"
#include "xblaprops.h"
#include "xbla.h"

extern void *malloc(size_t);
extern void free(void *);
extern int snprintf(char *, size_t, const char *, ...);
extern unsigned long strtoul(const char *s, char **end, int base);
extern Gfx *sub_GAME_7F01C1A4(Gfx *gdl);
extern s16 viGetX(void);
extern s16 viGetY(void);
/* Rareware intro logo textures (assets/rarewarelogo.c) — no IMAGE_* texnum. */
extern u32 D_02004FE8[];
extern u32 D_02005FF0[];

#define XB_BLOOD_FRAMES 41
#define XB_FRONT_STAMP_VER "xbla-front 2"

/* Pack PNG dir beside the exe (same as the importer). */
static const char *frontOut(void)
{
    const char *d = xblaTexturesDir();
    return (d && d[0]) ? d : "mods/xbla/textures";
}

struct FrontPic {
    uint8_t *rgba;
    uint16_t *stand;
    int w, h, tn;
};

static struct FrontPic s_barrel;
static struct FrontPic s_blood[XB_BLOOD_FRAMES];
static int s_nblood;
static int s_bloodFrame;
static int s_bloodDone;
static int s_ready;

/* oddtextures.c comments map these IMAGE_* → texture/<path>. */
static const struct {
    int texnum;
    const char *rel; /* under files/texture/ */
} s_icons[] = {
    { 1, "attract/cross" },          /* IMAGE_X */
    { 4, "attract/tick" },           /* IMAGE_CHECK */
    { 2592, "level/sevbicon" },      /* IMAGE_MP_BUNKER2 */
    { 2582, "level/caveicon" },      /* IMAGE_MP_CAVERNS */
    { 2578, "level/archicon" },      /* IMAGE_MP_ARCHIVES */
    { 2585, "level/damicon" },       /* IMAGE_MP_DAM */
    { 2580, "level/arkicon" },       /* IMAGE_MP_FACILITY */
    { 2590, "level/runicon" },       /* IMAGE_MP_RUNWAY */
    { 2587, "level/desticon" },      /* IMAGE_MP_FRIGATE */
    { 2596, "level/staticon" },      /* IMAGE_MP_STATUE */
    { 2583, "level/cradicon" },      /* IMAGE_MP_CRADLE */
    { 2581, "level/azticon" },       /* IMAGE_MP_AZTEC */
    { 2584, "level/crypicon" },      /* IMAGE_MP_EGYPT */
    { 2586, "level/depoicon" },      /* IMAGE_MP_DEPOT */
    { 2686, "level/smptempleicon" }, /* IMAGE_MP_TEMPLE */
    { 2687, "level/smplibicon" },    /* IMAGE_MP_BASEMENT */
    { 2688, "level/smpcomplexicon" },/* IMAGE_MP_COMPLEX */
    { 2689, "level/smpcaveicon" },   /* IMAGE_MP_CAVES */
    { 2695, "bg/where" },            /* IMAGE_MP_RANDOM */
};

/* XBLA attract/barrel paints the outside of the swirl as solid chroma green
 * (~#01FF00, ~57% of the tex). The 360 path keyed that out. N64 SELECT FILE
 * is not solid black behind the swirl — title2.c modulates an I8 barrel over
 * a vertical grey gradient (front.c: 0x14→0x32). Key chroma to alpha=0 so the
 * HD swirl can XLU over that same gradient. */
static void keyAttractChroma(uint8_t *rgba, int w, int h)
{
    int i, n = w * h;

    for (i = 0; i < n; i++) {
        uint8_t *p = rgba + i * 4;
        /* Slightly soft threshold catches the green fringe at the swirl edge. */
        if (p[1] > 160 && p[0] < 100 && p[2] < 100 && p[1] > p[0] + 60 && p[1] > p[2] + 60) {
            p[0] = 0;
            p[1] = 0;
            p[2] = 0;
            p[3] = 0;
        }
    }
}

static int loadFirstTex(const char *path, struct FrontPic *out, int keyChroma)
{
    struct XbCaff c;
    struct XbTex t;
    uint32_t cur = 0;
    uint8_t *rgba;
    uint16_t *stand;
    int k, tn;

    memset(out, 0, sizeof(*out));
    if (!xbcaffOpen(&c, path))
        return 0;
    if (!xbtexNext(&c, &cur, &t) || !t.gpu) {
        xbcaffFree(&c);
        return 0;
    }
    rgba = xbtexDecode(t.gpu, t.gpulen, t.fmt, t.w, t.h, t.swap, t.mips);
    xbcaffFree(&c);
    if (!rgba)
        return 0;
    if (keyChroma)
        keyAttractChroma(rgba, t.w, t.h);
    tn = texpackHostAdd(rgba, t.w, t.h);
    stand = tn >= 0 ? (uint16_t *)malloc(32 * 32 * 2) : NULL;
    if (!stand) {
        free(rgba);
        return 0;
    }
    for (k = 0; k < 32 * 32; k++)
        stand[k] = 0xFFFF;
    texpackRegister(stand, tn);
    out->rgba = rgba;
    out->stand = stand;
    out->w = t.w;
    out->h = t.h;
    out->tn = tn;
    return 1;
}

static uint8_t *decodeFirstRgba(const char *path, int *ow, int *oh)
{
    struct XbCaff c;
    struct XbTex t;
    uint32_t cur = 0;
    uint8_t *rgba;

    if (!xbcaffOpen(&c, path))
        return NULL;
    if (!xbtexNext(&c, &cur, &t) || !t.gpu) {
        xbcaffFree(&c);
        return NULL;
    }
    rgba = xbtexDecode(t.gpu, t.gpulen, t.fmt, t.w, t.h, t.swap, t.mips);
    *ow = t.w;
    *oh = t.h;
    xbcaffFree(&c);
    return rgba;
}

static void freePic(struct FrontPic *p)
{
    free(p->rgba);
    free(p->stand);
    memset(p, 0, sizeof(*p));
}

#include "xblafront_walletmap.inc"

/* Export walletbond textures whose CAFF name hash is in s_walletMap. */
static int exportWalletbond(const char *files)
{
    char path[900], out[400];
    struct XbCaff c;
    struct XbTex t;
    uint32_t cur = 0;
    int n = 0, i;

    snprintf(path, sizeof(path), "%s/new/prop/walletbond/default.bin", files);
    if (!xbcaffOpen(&c, path)) {
        sysLogPrintf(LOG_WARNING, "xblafront: walletbond CAFF missing at '%s'", path);
        return 0;
    }
    while (xbtexNext(&c, &cur, &t)) {
        const char *us;
        unsigned int hash;
        uint8_t *rgba;
        if (!t.gpu)
            continue;
        us = strstr(t.name, "_0x");
        if (!us)
            continue;
        hash = (unsigned int)strtoul(us + 3, NULL, 16);
        for (i = 0; i < (int)(sizeof(s_walletMap) / sizeof(s_walletMap[0])); i++) {
            if (s_walletMap[i].hash != hash)
                continue;
            rgba = xbtexDecode(t.gpu, t.gpulen, t.fmt, t.w, t.h, t.swap, t.mips);
            if (rgba) {
                snprintf(out, sizeof(out), "%s/%04d.png", frontOut(), s_walletMap[i].texnum);
                if (xblaWritePng(out, rgba, t.w, t.h))
                    n++;
                free(rgba);
            }
            break;
        }
    }
    xbcaffFree(&c);
    return n;
}

static void bindRarewareHd(const char *files)
{
    char path[900];
    struct XbCaff c;
    struct XbTex t;
    uint32_t cur = 0;
    int which = 0;
    void *targets[2] = { D_02004FE8, D_02005FF0 };

    snprintf(path, sizeof(path), "%s/new/prop/rarewarelogo/default.bin", files);
    if (!xbcaffOpen(&c, path)) {
        sysLogPrintf(LOG_WARNING, "xblafront: rarewarelogo CAFF missing");
        return;
    }
    while (xbtexNext(&c, &cur, &t) && which < 2) {
        uint8_t *rgba;
        int tn, k;
        uint16_t *stand;
        if (!t.gpu)
            continue;
        rgba = xbtexDecode(t.gpu, t.gpulen, t.fmt, t.w, t.h, t.swap, t.mips);
        if (!rgba)
            continue;
        tn = texpackHostAdd(rgba, t.w, t.h);
        stand = tn >= 0 ? (uint16_t *)malloc(32 * 32 * 2) : NULL;
        if (!stand) {
            free(rgba);
            continue;
        }
        for (k = 0; k < 32 * 32; k++)
            stand[k] = 0xFFFF;
        /* Stand-in is unused for rareware — register the real N64 tile address
         * so gDPLoadTextureBlock(&D_02004FE8/…) picks up the HD host image. */
        free(stand);
        texpackRegister(targets[which], tn);
        sysLogPrintf(LOG_INFO, "xblafront: rareware tex%d %dx%d -> host %d", which, t.w, t.h, tn);
        which++;
        /* rgba owned by texpackHostAdd */
    }
    xbcaffFree(&c);
    if (which < 2)
        sysLogPrintf(LOG_WARNING, "xblafront: rarewarelogo expected 2 textures, got %d", which);
}

static void exportIcons(const char *files)
{
    char stamp[120], have[120], path[900], out[400];
    FILE *f;
    int i, n = 0, nw = 0, w, h;
    uint8_t *rgba;

    snprintf(stamp, sizeof(stamp), XB_FRONT_STAMP_VER " icons=%d wallet=%d",
             (int)(sizeof(s_icons) / sizeof(s_icons[0])),
             (int)(sizeof(s_walletMap) / sizeof(s_walletMap[0])));
    have[0] = 0;
    {
        char stampPath[800];
        snprintf(stampPath, sizeof(stampPath), "%s/.xbla-front-stamp", frontOut());
        f = fopen(stampPath, "rb");
        if (f) {
            size_t len = fread(have, 1, sizeof(have) - 1, f);
            have[len] = 0;
            fclose(f);
            while (len && (have[len - 1] == '\n' || have[len - 1] == '\r'))
                have[--len] = 0;
        }
        if (!strcmp(have, stamp))
            return;

        for (i = 0; i < (int)(sizeof(s_icons) / sizeof(s_icons[0])); i++) {
            snprintf(path, sizeof(path), "%s/texture/%s/default.rba", files, s_icons[i].rel);
            rgba = decodeFirstRgba(path, &w, &h);
            if (!rgba) {
                sysLogPrintf(LOG_WARNING, "xblafront: icon %s missing", s_icons[i].rel);
                continue;
            }
            snprintf(out, sizeof(out), "%s/%04d.png", frontOut(), s_icons[i].texnum);
            if (xblaWritePng(out, rgba, w, h))
                n++;
            free(rgba);
        }
        nw = exportWalletbond(files);
        f = fopen(stampPath, "wb");
        if (f) {
            fprintf(f, "%s\n", stamp);
            fclose(f);
        }
    }
    sysLogPrintf(LOG_INFO, "xblafront: wrote %d/%d menu/MP icons + %d walletbond PNGs -> %s", n,
                 (int)(sizeof(s_icons) / sizeof(s_icons[0])), nw, frontOut());
}

void xblaFrontBoot(const char *files, int writeIcons)
{
    char path[900];
    int i;

    if (!files || !files[0])
        return;

    freePic(&s_barrel);
    for (i = 0; i < s_nblood; i++)
        freePic(&s_blood[i]);
    s_nblood = 0;
    s_bloodFrame = 0;
    s_bloodDone = 0;
    s_ready = 0;

    snprintf(path, sizeof(path), "%s/texture/attract/barrel/default.rba", files);
    if (!loadFirstTex(path, &s_barrel, 1))
        sysLogPrintf(LOG_WARNING, "xblafront: attract/barrel not loaded from '%s'", path);
    else
        sysLogPrintf(LOG_INFO, "xblafront: gun-barrel backdrop %dx%d (chroma->alpha, gradient under)",
                     s_barrel.w, s_barrel.h);

    for (i = 0; i < XB_BLOOD_FRAMES; i++) {
        snprintf(path, sizeof(path), "%s/texture/titleblood/frame%02d/default.rba", files, i);
        if (!loadFirstTex(path, &s_blood[s_nblood], 0))
            break;
        s_nblood++;
    }
    if (s_nblood > 0)
        sysLogPrintf(LOG_INFO, "xblafront: titleblood %d frames (%dx%d)", s_nblood, s_blood[0].w, s_blood[0].h);
    else
        sysLogPrintf(LOG_WARNING, "xblafront: titleblood frames not found under '%s/texture/titleblood'", files);

    bindRarewareHd(files);

    s_ready = (s_barrel.stand != NULL) || (s_nblood > 0);

    if (writeIcons)
        exportIcons(files);
}

static Gfx *drawHostRect(Gfx *gdl, struct FrontPic *pic, int x0, int y0, int x1, int y1, int s0, int t0)
{
    /* Stand-in is 32x32 RGBA16; texpack substitutes the HD host image. */
    gDPLoadTextureBlock(gdl++, pic->stand, G_IM_FMT_RGBA, G_IM_SIZ_16b, 32, 32, 0,
                        G_TX_NOMIRROR | G_TX_CLAMP, G_TX_NOMIRROR | G_TX_CLAMP,
                        G_TX_NOMASK, G_TX_NOMASK, G_TX_NOLOD, G_TX_NOLOD);
    gSPTextureRectangle(gdl++, x0 << 2, y0 << 2, (x1 << 2) - 1, (y1 << 2) - 1, G_TX_RENDERTILE,
                        s0 << 5, t0 << 5,
                        (32 << 10) / (x1 > x0 ? x1 - x0 : 1),
                        (32 << 10) / (y1 > y0 ? y1 - y0 : 1));
    return gdl;
}

Gfx *xblaFrontFolderBg(Gfx *gdl, s32 xOffset, struct FolderSelectColour *topColour,
                       struct FolderSelectColour *bottomColour)
{
    int x0, x1, i;
    int tr, tg, tb, br, bg, bb;

    if (!s_barrel.stand)
        return NULL;

    /* Same screen band as title2.c: 440 wide, 299 tall, starting at y=16.
     * First paint the N64 vertical gradient (file select: dark grey→lighter
     * grey; intro eye: black→white), then XLU the chroma-keyed HD swirl. */
    tr = topColour ? topColour->red : 0;
    tg = topColour ? topColour->green : 0;
    tb = topColour ? topColour->blue : 0;
    br = bottomColour ? bottomColour->red : 255;
    bg = bottomColour ? bottomColour->green : 255;
    bb = bottomColour ? bottomColour->blue : 255;

    gDPSetCycleType(gdl++, G_CYC_1CYCLE);
    gDPSetTexturePersp(gdl++, G_TP_NONE);
    gDPSetRenderMode(gdl++, G_RM_OPA_SURF, G_RM_OPA_SURF2);
    gDPSetCombineMode(gdl++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPPipeSync(gdl++);
    /* ~20 strips is enough; N64 did 299 1-px rows for the I8 path. */
    for (i = 0; i < 20; i++) {
        int y0 = 16 + (i * 299) / 20;
        int y1 = 16 + ((i + 1) * 299) / 20;
        int r = tr + ((br - tr) * i) / 19;
        int g = tg + ((bg - tg) * i) / 19;
        int b = tb + ((bb - tb) * i) / 19;
        gDPSetPrimColor(gdl++, 0, 0, r, g, b, 255);
        gDPFillRectangle(gdl++, 0, y0, 440, y1);
    }

    gDPSetRenderMode(gdl++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetTextureFilter(gdl++, G_TF_BILERP);
    gDPSetCombineMode(gdl++, G_CC_DECALRGBA, G_CC_DECALRGBA);
    gDPPipeSync(gdl++);
    gDPSetPrimColor(gdl++, 0, 0, 255, 255, 255, 255);
    gSPTexture(gdl++, 0x8000, 0x8000, 0, G_TX_RENDERTILE, G_ON);

    if (xOffset < 0) {
        x0 = 0;
        x1 = 440;
        gdl = drawHostRect(gdl, &s_barrel, x0, 16, x1, 16 + 299,
                           (-xOffset * 32) / 440, 0);
    } else {
        x0 = xOffset;
        x1 = 440;
        if (x1 > x0)
            gdl = drawHostRect(gdl, &s_barrel, x0, 16, x1, 16 + 299, 0, 0);
    }
    return gdl;
}

int xblaFrontBloodStart(void)
{
    if (s_nblood <= 0)
        return 0;
    /* -1 so the first Advance lands on frame 0 before the first draw. */
    s_bloodFrame = -1;
    s_bloodDone = 0;
    return 1;
}

int xblaFrontBloodAdvance(void)
{
    if (s_nblood <= 0)
        return 1;
    if (s_bloodFrame + 1 < s_nblood)
        s_bloodFrame++;
    else
        s_bloodDone = 1;
    return s_bloodDone;
}

Gfx *xblaFrontBloodOverlay(Gfx *gdl)
{
    struct FrontPic *pic;
    int fi;

    if (s_nblood <= 0 || !s_blood[0].stand)
        return NULL;

    fi = s_bloodFrame < 0 ? 0 : (s_bloodFrame < s_nblood ? s_bloodFrame : s_nblood - 1);
    pic = &s_blood[fi];

    gDPSetTextureLUT(gdl++, G_TT_NONE);
    gDPSetTextureFilter(gdl++, G_TF_BILERP);
    gdl = sub_GAME_7F01C1A4(gdl);
    gSPTexture(gdl++, 0x8000, 0x8000, 0, G_TX_RENDERTILE, G_ON);
    gDPSetRenderMode(gdl++, G_RM_CLD_SURF, G_RM_CLD_SURF2);
    gDPSetCombineMode(gdl++, G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPSetColorDither(gdl++, G_CD_MAGICSQ);
    gDPSetPrimColor(gdl++, 0, 0, 0x96, 0x00, 0x00, 0xB4);
    gDPSetTexturePersp(gdl++, G_TP_NONE);
    gdl = drawHostRect(gdl, pic, 0, 0, viGetX(), viGetY(), 0, 0);
    return gdl;
}

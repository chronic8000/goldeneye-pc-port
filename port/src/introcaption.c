/*
 * D1297/D1299: widescreen HUD text via TrueType (Michroma by default).
 *
 * Font search (first hit wins): GE_INTROFONT, then $S/fonts/Michroma-*.ttf,
 * then legacy GoldenEye faces. GE_N64FONT=1 forces the bitmap fonts.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>

#include "platform.h"
#include "system.h"
#include "port_math.h"
#include "introcaption.h"

extern void *malloc(size_t n);
extern void *calloc(size_t n, size_t size);
extern void free(void *p);
extern char *getenv(const char *name);
extern uint32_t videoGetFrameCount(void);
extern int16_t viGetX(void);
extern int16_t viGetY(void);

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_malloc(x,u)  ((void)(u), malloc(x))
#define STBTT_free(x,u)    ((void)(u), free(x))
#include "../external/stb/stb_truetype.h"

struct GfxDimensions {
    float internal_mul;
    uint32_t width, height;
    float aspect_ratio;
};
extern struct GfxDimensions gfx_current_dimensions;
extern void gfx_overlay_blit_rgba(const uint8_t *rgba, int tw, int th,
                                  int x, int y, int dw, int dh);

#define HUDTTF_MAX   64
#define HUDTTF_TEXT  192

struct HudTtfItem {
    char text[HUDTTF_TEXT];
    uint8_t *rgba;
    int tw, th;
    int x, y;       /* canvas top-left */
    int intro;      /* bottom-centred title card */
};

static int s_introPass;
static int s_fontOk = -1;
static stbtt_fontinfo s_font;
static unsigned char *s_ttf;
static size_t s_ttfLen;

/* Per-frame HUD queue (attract labels etc.). Cleared each video frame. */
static struct HudTtfItem s_items[HUDTTF_MAX];
static int s_nitems;
static uint32_t s_queueFrame = 0xffffffffu;

/* Sticky intro title card: once shown, stays solid until cinema ends
 * (Dismiss). N64 queues two bottom-messages with a gap between them; dropping
 * on that gap made the TTF card flash on/off. */
static struct HudTtfItem s_introCard;
static int s_introCardLive;

static void dropIntroCard(void)
{
    if (s_introCard.rgba) {
        free(s_introCard.rgba);
        s_introCard.rgba = NULL;
    }
    memset(&s_introCard, 0, sizeof(s_introCard));
    s_introCardLive = 0;
}

static int tryLoadPath(const char *path)
{
    FILE *f;
    long n;

    if (!path || !path[0])
        return 0;
    f = fopen(path, "rb");
    if (!f)
        return 0;
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) <= 0) {
        fclose(f);
        return 0;
    }
    rewind(f);
    s_ttf = (unsigned char *)malloc((size_t)n);
    if (!s_ttf) {
        fclose(f);
        return 0;
    }
    if (fread(s_ttf, 1, (size_t)n, f) != (size_t)n) {
        free(s_ttf);
        s_ttf = NULL;
        fclose(f);
        return 0;
    }
    fclose(f);
    s_ttfLen = (size_t)n;
    if (!stbtt_InitFont(&s_font, s_ttf, stbtt_GetFontOffsetForIndex(s_ttf, 0))) {
        free(s_ttf);
        s_ttf = NULL;
        s_ttfLen = 0;
        return 0;
    }
    sysLogPrintf(LOG_NOTE, "hudttf: loaded TTF '%s' (%u bytes)", path, (unsigned)s_ttfLen);
    return 1;
}

static int tryLoadResolved(const char *relUnderData)
{
    char path[1024];
    char tmp[1100];
    size_t n;

    snprintf(tmp, sizeof(tmp), "$S/fonts/%s", relUnderData);
    snprintf(path, sizeof(path), "%s", sysResolvePath(tmp));
    if (tryLoadPath(path))
        return 1;
    sysPathBesideExe(path, sizeof(path), "data/fonts/");
    n = strlen(path);
    snprintf(path + n, sizeof(path) - n, "%s", relUnderData);
    if (tryLoadPath(path))
        return 1;
    snprintf(path, sizeof(path), "data/fonts/%s", relUnderData);
    return tryLoadPath(path);
}

static int ensureFont(void)
{
    const char *env;

    if (s_fontOk >= 0)
        return s_fontOk;
    s_fontOk = 0;
    env = getenv("GE_N64FONT");
    if (env && env[0] && env[0] != '0') {
        sysLogPrintf(LOG_NOTE, "hudttf: GE_N64FONT set — N64 bitmap fonts kept");
        return 0;
    }
    env = getenv("GE_INTROFONT");
    if (env && tryLoadPath(env)) {
        s_fontOk = 1;
        return 1;
    }
    if (tryLoadResolved("Michroma-Regular.ttf")
        || tryLoadResolved("Michroma.ttf")
        || tryLoadResolved("michroma-regular.ttf")
        || tryLoadResolved("007 GoldenEye.ttf")
        || tryLoadResolved("007_GoldenEye.ttf")
        || tryLoadResolved("GoldenEye.ttf")) {
        s_fontOk = 1;
        return 1;
    }
    sysLogPrintf(LOG_NOTE, "hudttf: no TTF (drop data/fonts/Michroma-Regular.ttf or set GE_INTROFONT)");
    return 0;
}

int hudTtfAvailable(void)
{
    return ensureFont();
}

void introCaptionSetIntroPass(int on)
{
    s_introPass = on ? 1 : 0;
    /* Do not drop the card here — N64 message slots go empty between the
     * t≈120 and t≈300 intro lines; the card must stay up until Dismiss. */
}

void introCaptionDismiss(void)
{
    if (s_introCardLive)
        sysLogPrintf(LOG_NOTE, "hudttf: intro card dismissed");
    dropIntroCard();
}

static int isWatermarkPunct(int ch)
{
    int adv, lsb, spaceAdv, spaceLsb;
    float scale;

    if (!(ch == ',' || ch == '.' || ch == '-' || ch == '\'' || ch == '`'
          || ch == ';' || ch == ':' || ch == '!' || ch == '?'))
        return 0;
    if (s_fontOk != 1)
        return 0;
    scale = stbtt_ScaleForPixelHeight(&s_font, 64.0f);
    stbtt_GetCodepointHMetrics(&s_font, ch, &adv, &lsb);
    stbtt_GetCodepointHMetrics(&s_font, ' ', &spaceAdv, &spaceLsb);
    if (spaceAdv <= 0)
        spaceAdv = 1;
    return (adv * scale) > (spaceAdv * scale * 3.0f);
}

static void beautifyIntroText(char *dst, size_t dstsz, const char *src)
{
    char tmp[160];
    int i, o = 0, letters = 0, singles = 0, spaces = 0, n;
    int spaced;

    if (!dst || dstsz == 0)
        return;
    dst[0] = 0;
    if (!src)
        return;
    for (i = 0; src[i] && o < (int)sizeof(tmp) - 1; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\r')
            continue;
        if (isWatermarkPunct(c)) {
            if (o > 0 && tmp[o - 1] != ' ' && tmp[o - 1] != '\n')
                tmp[o++] = ' ';
            continue;
        }
        if (c == '\n') {
            while (o > 0 && tmp[o - 1] == ' ')
                o--;
            if (o > 0 && tmp[o - 1] != '\n')
                tmp[o++] = '\n';
            continue;
        }
        if (c >= 'a' && c <= 'z')
            c = (unsigned char)(c - 'a' + 'A');
        tmp[o++] = (char)c;
    }
    while (o > 0 && (tmp[o - 1] == ' ' || tmp[o - 1] == '\n'))
        o--;
    tmp[o] = 0;

    for (i = 0; tmp[i]; i++) {
        if (tmp[i] == ' ')
            spaces++;
        else if (tmp[i] != '\n') {
            letters++;
            if ((i == 0 || tmp[i - 1] == ' ' || tmp[i - 1] == '\n')
                && (tmp[i + 1] == ' ' || tmp[i + 1] == '\n' || tmp[i + 1] == 0))
                singles++;
        }
    }
    spaced = (letters >= 4 && singles * 2 >= letters && spaces * 2 >= letters);

    o = 0;
    for (i = 0; tmp[i] && o < (int)dstsz - 1; ) {
        if (tmp[i] == '\n') {
            dst[o++] = '\n';
            i++;
            continue;
        }
        if (tmp[i] == ' ') {
            n = 0;
            while (tmp[i] == ' ') {
                n++;
                i++;
            }
            if (o > 0 && dst[o - 1] != ' ' && dst[o - 1] != '\n') {
                if (spaced) {
                    if (n >= 2)
                        dst[o++] = ' ';
                } else {
                    dst[o++] = ' ';
                }
            }
            continue;
        }
        dst[o++] = tmp[i++];
    }
    dst[o] = 0;
}

static int asciiOnly(const char *text)
{
    int i;
    if (!text)
        return 0;
    for (i = 0; text[i]; i++) {
        if ((unsigned char)text[i] >= 0x80)
            return 0;
    }
    return 1;
}

static int measureLineWidth(const char *line, int len, float scale)
{
    int i, width = 0;
    for (i = 0; i < len; i++) {
        int adv, lsb;
        int ch = (unsigned char)line[i];
        if (ch < 32)
            continue;
        stbtt_GetCodepointHMetrics(&s_font, ch, &adv, &lsb);
        width += (int)(adv * scale);
        if (i + 1 < len)
            width += (int)(stbtt_GetCodepointKernAdvance(&s_font, ch, (unsigned char)line[i + 1]) * scale);
    }
    return width;
}

static void blitGlyphTint(uint8_t *rgba, int width, int height,
                          int x, int y, int ch, float scale,
                          uint8_t cr, uint8_t cg, uint8_t cb, uint8_t alpha_mul)
{
    int x0, y0, x1, y1, gw, gh, r, c;
    unsigned char *glyph;

    stbtt_GetCodepointBitmapBox(&s_font, ch, scale, scale, &x0, &y0, &x1, &y1);
    gw = x1 - x0;
    gh = y1 - y0;
    if (gw <= 0 || gh <= 0)
        return;
    glyph = (unsigned char *)malloc((size_t)gw * (size_t)gh);
    if (!glyph)
        return;
    stbtt_MakeCodepointBitmap(&s_font, glyph, gw, gh, gw, scale, scale, ch);
    for (r = 0; r < gh; r++) {
        for (c = 0; c < gw; c++) {
            int a = glyph[r * gw + c];
            int dx, dy, di;
            uint8_t *p;
            if (!a)
                continue;
            a = (a * (int)alpha_mul) / 255;
            if (!a)
                continue;
            dx = x + x0 + c;
            dy = y + y0 + r;
            if (dx < 0 || dy < 0 || dx >= width || dy >= height)
                continue;
            di = (dy * width + dx) * 4;
            p = rgba + di;
            if (a >= p[3]) {
                p[0] = cr;
                p[1] = cg;
                p[2] = cb;
                p[3] = (uint8_t)a;
            }
        }
    }
    free(glyph);
}

static void expandOutlineBuf(uint8_t *rgba, int width, int height, int radius)
{
    uint8_t *src;
    int x, y, ox, oy;

    if (radius <= 0 || !rgba)
        return;
    src = (uint8_t *)malloc((size_t)width * (size_t)height * 4);
    if (!src)
        return;
    memcpy(src, rgba, (size_t)width * (size_t)height * 4);
    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            const uint8_t *sp = src + (y * width + x) * 4;
            if (!sp[3] || sp[0] + sp[1] + sp[2] < 40)
                continue;
            for (oy = -radius; oy <= radius; oy++) {
                for (ox = -radius; ox <= radius; ox++) {
                    int dx = x + ox, dy = y + oy, di;
                    uint8_t *p;
                    if (ox == 0 && oy == 0)
                        continue;
                    if (dx < 0 || dy < 0 || dx >= width || dy >= height)
                        continue;
                    di = (dy * width + dx) * 4;
                    p = rgba + di;
                    if (p[3] >= sp[3])
                        continue;
                    p[0] = 12;
                    p[1] = 12;
                    p[2] = 12;
                    if (sp[3] > p[3])
                        p[3] = sp[3];
                }
            }
        }
    }
    free(src);
}

/* Rasterize into a fresh buffer. out_w/out_h set; returns rgba or NULL.
 * alpha_mul 0..255 scales glyph coverage (attract fade). */
static uint8_t *rasterizeText(const char *text, float px, uint8_t cr, uint8_t cg, uint8_t cb,
                              uint8_t alpha_mul, int outline, int *out_w, int *out_h, int max_w)
{
    float scale;
    int ascent, descent, lineGap, baseline, pad = 4;
    const char *lines[8];
    int lens[8];
    int nlines = 0, i, maxw, width, height;
    uint8_t *rgba;
    const char *p;

    *out_w = *out_h = 0;
    if (!text || !text[0] || !ensureFont())
        return NULL;

    p = text;
    while (*p && nlines < 8) {
        const char *e = p;
        while (*e && *e != '\n')
            e++;
        lines[nlines] = p;
        lens[nlines] = (int)(e - p);
        nlines++;
        if (!*e)
            break;
        p = e + 1;
    }
    if (nlines == 0)
        return NULL;

    if (px < 10.0f)
        px = 10.0f;
    if (px > 120.0f)
        px = 120.0f;
    if (max_w < 64)
        max_w = 64;

    for (;;) {
        scale = stbtt_ScaleForPixelHeight(&s_font, px);
        maxw = 0;
        for (i = 0; i < nlines; i++) {
            int w = measureLineWidth(lines[i], lens[i], scale);
            if (w > maxw)
                maxw = w;
        }
        if (maxw + pad * 2 <= max_w || px <= 10.0f)
            break;
        px -= 2.0f;
    }
    stbtt_GetFontVMetrics(&s_font, &ascent, &descent, &lineGap);
    baseline = (int)(ascent * scale);
    width = maxw + pad * 2 + (outline ? 4 : 0);
    height = nlines * (int)((ascent - descent + lineGap) * scale) + pad * 2 + (outline ? 4 : 0);
    if (width < 4 || height < 4)
        return NULL;

    rgba = (uint8_t *)calloc((size_t)width * (size_t)height, 4);
    if (!rgba)
        return NULL;

    for (i = 0; i < nlines; i++) {
        int lw = measureLineWidth(lines[i], lens[i], scale);
        int x = pad + (maxw - lw) / 2;
        int y = pad + baseline + i * (int)((ascent - descent + lineGap) * scale);
        int k;
        for (k = 0; k < lens[i]; k++) {
            int adv, lsb;
            int ch = (unsigned char)lines[i][k];
            if (ch < 32)
                continue;
            blitGlyphTint(rgba, width, height, x, y, ch, scale, cr, cg, cb,
                          alpha_mul ? alpha_mul : 255);
            stbtt_GetCodepointHMetrics(&s_font, ch, &adv, &lsb);
            x += (int)(adv * scale);
            if (k + 1 < lens[i])
                x += (int)(stbtt_GetCodepointKernAdvance(&s_font, ch,
                                                         (unsigned char)lines[i][k + 1]) * scale);
        }
    }
    /* Thin outline — thick dilation looked like a ghosted double string. */
    if (outline)
        expandOutlineBuf(rgba, width, height, 1);
    *out_w = width;
    *out_h = height;
    return rgba;
}

static void clearQueue(void)
{
    int i;
    for (i = 0; i < s_nitems; i++) {
        free(s_items[i].rgba);
        s_items[i].rgba = NULL;
    }
    s_nitems = 0;
}

static void ensureQueueFrame(void)
{
    uint32_t f = videoGetFrameCount();
    if (f != s_queueFrame) {
        clearQueue();
        s_queueFrame = f;
    }
}

int introCaptionReplaceN64(const char *text)
{
    char clean[HUDTTF_TEXT];
    int canvas_w, canvas_h;
    float px;
    uint8_t *rgba;
    int tw, th;

    if (!s_introPass || !text || !text[0] || !ensureFont())
        return s_introCardLive; /* still suppress N64 while sticky card is up */
    beautifyIntroText(clean, sizeof(clean), text);
    if (!clean[0])
        return s_introCardLive;

    /* Same string already live — keep the bitmap, skip N64 Zurich. */
    if (s_introCardLive && s_introCard.rgba && strcmp(s_introCard.text, clean) == 0)
        return 1;

    canvas_w = (int)gfx_current_dimensions.width;
    canvas_h = (int)gfx_current_dimensions.height;
    if (canvas_w < 320)
        canvas_w = 320;
    if (canvas_h < 240)
        canvas_h = 240;
    px = canvas_h / 14.0f;
    if (px < 40.0f)
        px = 40.0f;
    if (px > 120.0f)
        px = 120.0f;

    rgba = rasterizeText(clean, px, 255, 255, 255, 255, 1, &tw, &th,
                         (int)(canvas_w * 0.90f));
    if (!rgba)
        return s_introCardLive;

    dropIntroCard();
    memset(&s_introCard, 0, sizeof(s_introCard));
    snprintf(s_introCard.text, sizeof(s_introCard.text), "%s", clean);
    s_introCard.rgba = rgba;
    s_introCard.tw = tw;
    s_introCard.th = th;
    s_introCard.intro = 1;
    s_introCardLive = 1;
    sysLogPrintf(LOG_NOTE, "hudttf: intro card '%s' (%dx%d)", clean, tw, th);
    return 1;
}

int hudTtfDraw(const char *text, int32_t *x, int32_t *y,
               uint32_t colour, uint32_t outline, int32_t lineheight, int outlined)
{
    int vi_w, vi_h, canvas_w, canvas_h, cx, cy, tw, th;
    float sx, sy, px;
    char clean[HUDTTF_TEXT];
    int i, o = 0;
    uint8_t *rgba;

    (void)outline;
    if (!text || !text[0] || !x || !y || !ensureFont() || !asciiOnly(text))
        return 0;

    /* Strip CR; keep newlines. */
    for (i = 0; text[i] && o < (int)sizeof(clean) - 1; i++) {
        if (text[i] == '\r')
            continue;
        if (isWatermarkPunct((unsigned char)text[i])) {
            if (o > 0 && clean[o - 1] != ' ')
                clean[o++] = ' ';
            continue;
        }
        clean[o++] = text[i];
    }
    clean[o] = 0;
    if (!clean[0])
        return 0;

    vi_w = (int)viGetX();
    vi_h = (int)viGetY();
    if (vi_w < 1)
        vi_w = 320;
    if (vi_h < 1)
        vi_h = 240;
    canvas_w = (int)gfx_current_dimensions.width;
    canvas_h = (int)gfx_current_dimensions.height;
    if (canvas_w < 1)
        canvas_w = vi_w;
    if (canvas_h < 1)
        canvas_h = vi_h;
    sx = (float)canvas_w / (float)vi_w;
    sy = (float)canvas_h / (float)vi_h;

    if (lineheight <= 0)
        lineheight = 12;
    px = (float)lineheight * sy;
    if (px < 12.0f)
        px = 12.0f;
    if (px > 56.0f)
        px = 56.0f;

    ensureQueueFrame();
    if (s_nitems >= HUDTTF_MAX)
        return 0;
    {
        struct HudTtfItem *it = &s_items[s_nitems];
        uint8_t cr = (uint8_t)(colour >> 24);
        uint8_t cg = (uint8_t)(colour >> 16);
        uint8_t cb = (uint8_t)(colour >> 8);
        if (colour == (uint32_t)-1) {
            cr = cg = cb = 255;
        }
        memset(it, 0, sizeof(*it));
        snprintf(it->text, sizeof(it->text), "%s", clean);
        it->rgba = rasterizeText(clean, px, cr, cg, cb, (uint8_t)(colour & 0xff),
                                 outlined ? 1 : 0, &it->tw, &it->th, canvas_w);
        if (!it->rgba)
            return 0;
        cx = (int)((float)(*x) * sx);
        cy = (int)((float)(*y) * sy);
        it->x = cx;
        it->y = cy;
        it->intro = 0;
        s_nitems++;
        tw = it->tw;
        th = it->th;
        *x += (int32_t)((float)tw / sx);
        (void)th;
        return 1;
    }
}

int hudTtfMeasure(int32_t *textheight, int32_t *textwidth,
                  const char *text, int32_t lineheight)
{
    int canvas_h, vi_h, tw, th;
    float sy, px;
    uint8_t *rgba;
    char clean[HUDTTF_TEXT];
    int i, o = 0;

    if (!textheight || !textwidth || !text || !ensureFont() || !asciiOnly(text))
        return 0;
    for (i = 0; text[i] && o < (int)sizeof(clean) - 1; i++) {
        if (text[i] == '\r')
            continue;
        if (isWatermarkPunct((unsigned char)text[i])) {
            if (o > 0 && clean[o - 1] != ' ')
                clean[o++] = ' ';
            continue;
        }
        clean[o++] = text[i];
    }
    clean[o] = 0;
    vi_h = (int)viGetY();
    if (vi_h < 1)
        vi_h = 240;
    canvas_h = (int)gfx_current_dimensions.height;
    if (canvas_h < 1)
        canvas_h = vi_h;
    sy = (float)canvas_h / (float)vi_h;
    if (lineheight <= 0)
        lineheight = 12;
    px = (float)lineheight * sy;
    if (px < 12.0f)
        px = 12.0f;
    if (px > 56.0f)
        px = 56.0f;
    rgba = rasterizeText(clean, px, 255, 255, 255, 255, 0, &tw, &th, 4096);
    if (!rgba)
        return 0;
    free(rgba);
    /* Report sizes in N64/view pixels so layout math stays consistent. */
    *textwidth = (int32_t)((float)tw / sy);
    *textheight = (int32_t)((float)th / sy);
    if (*textwidth < 1)
        *textwidth = 1;
    if (*textheight < 1)
        *textheight = 1;
    return 1;
}

static void blitItem(struct HudTtfItem *it, int win_w, int win_h)
{
    int x, y, dw, dh, margin;

    if (!it || !it->rgba || it->tw <= 0 || it->th <= 0)
        return;
    dw = it->tw;
    dh = it->th;
    if (it->intro) {
        if (dw > win_w - 16) {
            dh = dh * (win_w - 16) / dw;
            dw = win_w - 16;
        }
        margin = win_h / 12;
        if (margin < 36)
            margin = 36;
        x = (win_w - dw) / 2;
        y = win_h - margin - dh;
    } else {
        x = it->x;
        y = it->y;
        if (dw > win_w - x)
            dw = win_w - x;
        if (dh > win_h - y)
            dh = win_h - y;
    }
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    if (dw > 0 && dh > 0)
        gfx_overlay_blit_rgba(it->rgba, it->tw, it->th, x, y, dw, dh);
}

void introCaptionPresent(void)
{
    int i, win_w, win_h;

    win_w = (int)gfx_current_dimensions.width;
    win_h = (int)gfx_current_dimensions.height;
    if (win_w <= 0 || win_h <= 0)
        return;

    if (s_introCardLive)
        blitItem(&s_introCard, win_w, win_h);

    for (i = 0; i < s_nitems; i++)
        blitItem(&s_items[i], win_w, win_h);
}

/*
 * XBLA level, runtime route (plan step 6a): dealing the HD level's triangles
 * into GoldenEye's rooms.  Faithful port of perfect-dark-dabs-mod's
 * port/src/gebeanstage.c build() (MIT, Dab): takeBackdrop() :2184, the deal +
 * far-triangle move :3115-3190, the lists :3192-3203, the hidden-room test
 * :3197-3225 (fileTriNearBean :549).  Oracle: tools_pc/xbla/xblevelcheck.py.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "xblamat.h"
#include "xblalevel.h"

/* The N64 include/stdlib.h and math.h shadow the host ones here (see xblatexfix.c). */
extern void *malloc(size_t size);
extern void *calloc(size_t n, size_t size);
extern void *realloc(void *ptr, size_t size);
extern void free(void *ptr);
extern float roundf(float);
extern float fabsf(float);
extern int atoi(const char *s);
extern char *getenv(const char *name);

/* D1293: materials culled/moved as sky cards last takeBackdrop (game logs). */
int xblvSkyCardCullCount;

/* gebean.h:240 GEBEAN_MAXMATS: Dab's picture-index arrays are this big */
#define XBLV_MAXMATS 256

/* XBLV_DBG (xblevelcheck.c): decision inputs for the backdrop flag */
extern char *getenv(const char *name);
extern int printf(const char *format, ...);

/* == gebeanstage.c:1015 clampS16 (roundf: C's away-from-zero rounding) */
static int32_t xblv_clamp_s16(float f, int16_t *out)
{
    const float r = roundf(f);

    if (r < -32768.0f || r > 32767.0f)
        return 0;

    *out = (int16_t)r;
    return 1;
}

#define XBLV_VS_MAX 256.0f

/* D1263/D1265: same shared vtx scale the room writer uses (xblalevelgame.c). */
static float xblv_stage_vs(const struct XbmTri *tris, int32_t num, const struct XblvFile *f,
                           const int32_t *listlen)
{
    float stageVs = 0.0f;
    int stageVsSet = 0;
    const char *cap = getenv("GE_XBVSMAX");
    const float vsmax = cap ? (float)atoi(cap) : XBLV_VS_MAX;

    if (getenv("GE_XBNOVSCALE"))
        return 1.0f;
    for (int32_t r = 1; r < f->nrooms; r++) {
        float maxabs = 1.0f, vs = 1.0f;

        if (!listlen || listlen[r] == 0)
            continue;
        for (int32_t t = 0; t < num; t++) {
            if (tris[t].room != (uint16_t)r)
                continue;
            for (int32_t v3 = 0; v3 < 3; v3++)
                for (int32_t k3 = 0; k3 < 3; k3++) {
                    const float a = fabsf(tris[t].pos[v3][k3] - f->pos[r][k3]) + 3.0f;

                    if (a > maxabs)
                        maxabs = a;
                }
        }
        while (vs < XBLV_VS_MAX && vs * 2.0f <= vsmax && maxabs * vs * 2.0f < 32000.0f)
            vs *= 2.0f;
        if (!stageVsSet) {
            stageVs = vs;
            stageVsSet = 1;
        } else if (vs < stageVs)
            stageVs = vs;
    }
    return stageVsSet ? stageVs : 1.0f;
}

/* == gebeanstage.c:1029 triFitsRoom: every corner within a Vtx's reach
 * (s16 offset) of the room's position. D1270: scale matches xblLeafWrite (vs). */
static int32_t xblv_tri_fits_room(const struct XbmTri *tri, int32_t r, const float roompos[3], float vs)
{
    for (int32_t k = 0; k < 3; k++) {
        for (int32_t j = 0; j < 3; j++) {
            int16_t v;

            if (!xblv_clamp_s16((tri->pos[k][j] - roompos[j]) * vs, &v))
                return 0;
        }
    }

    return 1;
}

/* == gebeanstage.c:823 nearestRoomBox: the room whose box the point is
 * nearest (squared distance); ties keep the earlier room, so room 1 wins
 * an all-tie.  Dab's g_Rooms[r].bbmin/bbmax are the room's box; here f's. */
static int32_t xblv_nearest_room_box(const float *p, const struct XblvFile *f)
{
    int32_t best = 0;
    float bestd = 0;

    for (int32_t r = 1; r < f->nrooms; r++) {
        float d = 0;

        for (int32_t k = 0; k < 3; k++) {
            float e = 0;

            if (p[k] < f->bbmin[r][k])
                e = f->bbmin[r][k] - p[k];
            else if (p[k] > f->bbmax[r][k])
                e = p[k] - f->bbmax[r][k];

            d += e * e;
        }

        if (best == 0 || d < bestd) {
            best = r;
            bestd = d;
        }
    }

    return best;
}

int xblvFileInit(struct XblvFile *f, int32_t nrooms)
{
    memset(f, 0, sizeof(*f));
    f->nrooms = nrooms;
    f->pos = calloc(nrooms, sizeof(*f->pos));
    f->bbmin = calloc(nrooms, sizeof(*f->bbmin));
    f->bbmax = calloc(nrooms, sizeof(*f->bbmax));
    f->ntris = calloc(nrooms, sizeof(*f->ntris));
    if (!f->pos || !f->bbmin || !f->bbmax || !f->ntris) {
        xblvFileFree(f);
        return 0;
    }

    for (int32_t r = 0; r < nrooms; r++)
        for (int32_t k = 0; k < 3; k++) {
            f->bbmin[r][k] = 1e30f;
            f->bbmax[r][k] = -1e30f;
        }

    if (!xbmGridInit(&f->grid, XBLV_ASSIGN_CELL)) {
        xblvFileFree(f);
        return 0;
    }

    return 1;
}

void xblvFileFree(struct XblvFile *f)
{
    free(f->pos);
    free(f->bbmin);
    free(f->bbmax);
    free(f->ntris);
    xbmGridFree(&f->grid);
    memset(f, 0, sizeof(*f));
}

void xblvFileAddTri(struct XblvFile *f, int32_t r, const float v[3][3])
{
    f->ntris[r]++;

    /* The room's box is the room file's own bounding box (Dab's
     * g_Rooms[r].bbmin/bbmax), so it is accumulated over every file
     * triangle: xbmGridAdd skips a triangle that spans more than 4096
     * cells, and the grid would keep those out of the box (gebeanstage.c:
     * takeBackdrop's mn/mx at :2209 drive the backdrop's `past`). */
    for (int32_t k = 0; k < 9; k++) {
        if (v[k / 3][k % 3] < f->bbmin[r][k % 3])
            f->bbmin[r][k % 3] = v[k / 3][k % 3];
        if (v[k / 3][k % 3] > f->bbmax[r][k % 3])
            f->bbmax[r][k % 3] = v[k / 3][k % 3];
    }

    /* Dab's fileRoomTriangles() files each file triangle under its room and
     * the deal reads it back (gebeanstage.c:3130).  Unlike his, no nofog
     * high bit: his tgrid's room slot is s32 and fileRoomTrianglesEach()
     * ors nofog << 16 in; here the grid holds the room only (step 6b). */
    xbmGridAdd(&f->grid, v, r);
}

void xblvFileFinish(struct XblvFile *f)
{
    /* The boxes are accumulated in xblvFileAddTri; a room with nothing
     * keeps min > max (1e30/-1e30) and takeBackdrop's per-room min/max
     * (gebeanstage.c:2199-2204) then leaves it out of the level's bounds. */
}

void xblvBackdropFree(struct XblvBackdrop *b)
{
    free(b->tris);
    memset(b, 0, sizeof(*b));
}

/* == gebeanstage.c:2184 takeBackdrop: a picture is the backdrop when no
 * vertex of any of its triangles lies over the level's rooms in plan, or
 * at least half its triangles are outside and it reaches out past the
 * level by more than a third of the level's size.  Its triangles move to
 * b (tris[] compacted in place, order kept).  Dab's g_Rooms[r].bbmin/bbmax
 * are the room's box; here f->bbmin/bbmax (the room's file-triangle
 * extent, xblvFileFinish).  Returns the new tris[] count. */
int32_t xblvTakeBackdrop(struct XbmTri *tris, int32_t num, const struct XblvFile *f, struct XblvBackdrop *b)
{
    float mn[2] = { 1e30f, 1e30f };
    float mx[2] = { -1e30f, -1e30f };
    int32_t *total = calloc(XBLV_MAXMATS, sizeof(int32_t));
    int32_t *outside = calloc(XBLV_MAXMATS, sizeof(int32_t));
    int32_t *tallAll = calloc(XBLV_MAXMATS, sizeof(int32_t));
    float (*reach)[4] = calloc(XBLV_MAXMATS, sizeof(*reach));
    float *ymin = calloc(XBLV_MAXMATS, sizeof(float));
    float *ymax = calloc(XBLV_MAXMATS, sizeof(float));
    float *xzmin = calloc(XBLV_MAXMATS, sizeof(float));
    float *area = calloc((size_t)f->nrooms, sizeof(float));
    float *sorted = calloc((size_t)f->nrooms, sizeof(float));
    uint8_t *useRoom = calloc((size_t)f->nrooms, 1);
    uint8_t *isbackdrop = calloc(XBLV_MAXMATS, 1);
    int32_t kept = 0, nSkyCard = 0, nA = 0, r, i, j;
    float size, median = 0.0f, terrainY = -1e30f;

    if (!total || !outside || !tallAll || !reach || !ymin || !ymax || !xzmin || !isbackdrop) {
        free(total);
        free(outside);
        free(tallAll);
        free(reach);
        free(ymin);
        free(ymax);
        free(xzmin);
        free(area);
        free(sorted);
        free(useRoom);
        free(isbackdrop);
        return num;   /* Dab's early return: c unchanged */
    }

    for (i = 0; i < XBLV_MAXMATS; i++) {
        reach[i][0] = reach[i][1] = 1e30f;
        reach[i][2] = reach[i][3] = -1e30f;
        ymin[i] = 1e30f;
        ymax[i] = -1e30f;
        xzmin[i] = 1e30f;
    }

    /* Dab plan envelope = every room (including mega parcels). Changing that
     * moves legitimate outdoor mesh to the backdrop. D1296 sky-plate drop
     * instead uses terrainY from non-mega rooms so floaters above ordinary
     * roofs are recognized even when a mega room owns the whole XZ plan. */
    for (r = 1; r < f->nrooms; r++) {
        if (f->bbmin[r][0] < mn[0])
            mn[0] = f->bbmin[r][0];
        if (f->bbmin[r][2] < mn[1])
            mn[1] = f->bbmin[r][2];
        if (f->bbmax[r][0] > mx[0])
            mx[0] = f->bbmax[r][0];
        if (f->bbmax[r][2] > mx[1])
            mx[1] = f->bbmax[r][2];
    }
    if (area && sorted && useRoom) {
        for (r = 1; r < f->nrooms; r++) {
            const float w = f->bbmax[r][0] - f->bbmin[r][0];
            const float d = f->bbmax[r][2] - f->bbmin[r][2];

            if (w > 0.0f && d > 0.0f) {
                area[r] = w * d;
                sorted[nA++] = area[r];
            }
        }
        for (i = 1; i < nA; i++) {
            const float v = sorted[i];

            for (j = i; j > 0 && sorted[j - 1] > v; j--)
                sorted[j] = sorted[j - 1];
            sorted[j] = v;
        }
        if (nA > 0)
            median = sorted[nA / 2];
        for (r = 1; r < f->nrooms; r++) {
            useRoom[r] = area[r] > 0.0f && !(median > 0.0f && area[r] > median * 8.0f);
            if (useRoom[r] && f->bbmax[r][1] > terrainY)
                terrainY = f->bbmax[r][1];
        }
    }
    if (!(terrainY > -1e29f)) {
        for (r = 1; r < f->nrooms; r++) {
            if (f->bbmax[r][1] > terrainY)
                terrainY = f->bbmax[r][1];
        }
    }

    for (i = 0; i < num; i++) {
        const struct XbmTri *tri = &tris[i];
        int32_t over = 0;
        float triYmin = 1e30f, triYmax = -1e30f;
        float triXmin = 1e30f, triXmax = -1e30f, triZmin = 1e30f, triZmax = -1e30f;

        if (tri->tex < 0 || tri->tex >= XBLV_MAXMATS)
            continue;

        for (j = 0; j < 3; j++) {
            over |= tri->pos[j][0] >= mn[0] && tri->pos[j][0] <= mx[0]
                && tri->pos[j][2] >= mn[1] && tri->pos[j][2] <= mx[1];
            if (tri->pos[j][1] < triYmin)
                triYmin = tri->pos[j][1];
            if (tri->pos[j][1] > triYmax)
                triYmax = tri->pos[j][1];
            if (tri->pos[j][0] < triXmin)
                triXmin = tri->pos[j][0];
            if (tri->pos[j][0] > triXmax)
                triXmax = tri->pos[j][0];
            if (tri->pos[j][2] < triZmin)
                triZmin = tri->pos[j][2];
            if (tri->pos[j][2] > triZmax)
                triZmax = tri->pos[j][2];
            if (tri->pos[j][1] < ymin[tri->tex])
                ymin[tri->tex] = tri->pos[j][1];
            if (tri->pos[j][1] > ymax[tri->tex])
                ymax[tri->tex] = tri->pos[j][1];
        }

        total[tri->tex]++;
        outside[tri->tex] += !over;
        {
            const float ySpan = triYmax - triYmin;
            const float xz = (triXmax - triXmin) > (triZmax - triZmin)
                ? (triXmax - triXmin) : (triZmax - triZmin);

            if (ySpan > 150.0f && xz < 25.0f && ySpan > xz * 8.0f)
                tallAll[tri->tex]++;
            if (xz < xzmin[tri->tex])
                xzmin[tri->tex] = xz;
        }

        for (j = 0; j < 3; j++) {
            if (tri->pos[j][0] < reach[tri->tex][0])
                reach[tri->tex][0] = tri->pos[j][0];
            if (tri->pos[j][2] < reach[tri->tex][1])
                reach[tri->tex][1] = tri->pos[j][2];
            if (tri->pos[j][0] > reach[tri->tex][2])
                reach[tri->tex][2] = tri->pos[j][0];
            if (tri->pos[j][2] > reach[tri->tex][3])
                reach[tri->tex][3] = tri->pos[j][2];
        }
    }

    size = (mx[0] - mn[0]) > (mx[1] - mn[1]) ? mx[0] - mn[0] : mx[1] - mn[1];

    for (i = 0; i < XBLV_MAXMATS; i++) {
        const float low = (mn[0] - reach[i][0]) > (mn[1] - reach[i][1]) ? mn[0] - reach[i][0] : mn[1] - reach[i][1];
        const float high = (reach[i][2] - mx[0]) > (reach[i][3] - mx[1]) ? reach[i][2] - mx[0] : reach[i][3] - mx[1];
        const float past = low > high ? low : high;
        const float ySpan = ymax[i] - ymin[i];
        const float xSpan = reach[i][2] - reach[i][0];
        const float zSpan = reach[i][3] - reach[i][1];
        const float xzSpan = xSpan > zSpan ? xSpan : zSpan;
        const float thick = ySpan < (xSpan < zSpan ? xSpan : zSpan)
            ? ySpan : (xSpan < zSpan ? xSpan : zSpan);
        const float face = ySpan > xzSpan ? ySpan : xzSpan;
        const int32_t dabOut = total[i] > 0 && (outside[i] == total[i]
                || (outside[i] * 2 >= total[i] && past > size / 3.0f));
        /* D1298: drop sky / fog / walk-through sheets globally (do not move to
         * backdrop — they still draw as black slabs). Material AABB only; Dab
         * plan-outside never fires inside mega-room outdoor stages. Caps raised
         * vs D1296 so residual curtains/plates across all HD stages are hit. */
        {
            const float thinHoriz = xSpan < zSpan ? xSpan : zSpan;
            const float wideHoriz = xSpan > zSpan ? xSpan : zSpan;
            const int32_t skyPillar = total[i] > 0 && total[i] <= 128
                && ySpan > 160.0f && xzSpan < 50.0f && ySpan > xzSpan * 5.0f;
            const int32_t skyFlat = total[i] > 0 && total[i] <= 128
                && ySpan < 50.0f && xzSpan > 50.0f && xzSpan < 8000.0f
                && ymin[i] > 80.0f;   /* elevated flats; ground planes excluded by ymin */
            const int32_t skyPlate = total[i] > 0 && total[i] <= 192
                && thick < 60.0f && face > 100.0f
                && terrainY > -1e29f && ymin[i] > terrainY - 120.0f;
            /* Vertical fog/sky curtain: thin on one horiz axis, tall, floating
             * near/above ordinary room roofs (real walls sit on the floor). */
            const int32_t skyCurtain = total[i] > 0 && total[i] <= 96
                && thinHoriz < 35.0f && wideHoriz > 80.0f && ySpan > 120.0f
                && terrainY > -1e29f && ymin[i] > terrainY - 40.0f;
            /* Sparse billboard sheet: huge face, paper-thin, few tris. */
            const int32_t skyBillboard = total[i] > 0 && total[i] <= 32
                && thick < 40.0f && face > 180.0f
                && (ymin[i] > 60.0f || (terrainY > -1e29f && ymin[i] > terrainY - 100.0f));

            isbackdrop[i] = dabOut ? 1 : 0;
            if (skyPillar || skyFlat || skyPlate || skyCurtain || skyBillboard) {
                isbackdrop[i] = 2;
                nSkyCard++;
            }

            if ((skyPillar || skyFlat || skyPlate || skyCurtain || skyBillboard)
                && (getenv("XBLV_DBG") || getenv("GE_XBROOMLOG")))
                printf("xblvTakeBackdrop: DROP mat %d tot=%d ySpan=%.1f xz=%.1f ymin=%.1f "
                       "(pillar=%d flat=%d plate=%d curtain=%d billboard=%d)\n",
                    i, total[i], ySpan, xzSpan, ymin[i],
                    skyPillar, skyFlat, skyPlate, skyCurtain, skyBillboard);
        }
    }

    for (i = 0; i < num; i++) {
        const struct XbmTri *tri = &tris[i];

        if (tri->tex >= 0 && tri->tex < XBLV_MAXMATS && isbackdrop[tri->tex]) {
            if (isbackdrop[tri->tex] == 2)
                continue;   /* drop-only sky card/pillar */
            {
                struct XbmTri *n2 = realloc(b->tris, sizeof(*n2) * (b->num + 1));

                if (n2) {
                    b->tris = n2;
                    b->cap = b->num + 1;
                    b->tris[b->num++] = *tri;
                    continue;
                }
            }
        }

        tris[kept++] = *tri;
    }

    xblvSkyCardCullCount = nSkyCard;
    num = kept;

    b->mid[0] = (mn[0] + mx[0]) * 0.5f;
    b->mid[1] = 0;
    b->mid[2] = (mn[1] + mx[1]) * 0.5f;

    free(total);
    free(outside);
    free(tallAll);
    free(reach);
    free(ymin);
    free(ymax);
    free(xzmin);
    free(area);
    free(sorted);
    free(useRoom);
    free(isbackdrop);

    return num;
}

/* == gebeanstage.c:3115-3190 the deal + the far-triangle move,
 * :3192-3203 the lists.  Dab's c.tris/c.num are tris/num (after his
 * takeBackdrop; the ones his move step could not fit join the same b). */
int xblvDeal(struct XbmTri *tris, int32_t num, const struct XblvFile *f, struct XblvBackdrop *b, struct XblvDeal *d)
{
    int32_t **lists = calloc(f->nrooms, sizeof(*lists));
    int32_t *listlen = calloc(f->nrooms, sizeof(*listlen));
    uint16_t *pre = malloc(num > 0 ? 2 * num : 2);
    int32_t moved = 0, farOff = 0;

    if (!lists || !listlen || !pre) {
        free(lists);
        free(listlen);
        free(pre);
        return 0;
    }

    /* gebeanstage.c:3115-3140.  Deal each triangle to the room whose own
     * triangle its middle lies on.  Rooms share the vertices along their
     * borders, so the nearest vertex named the room next door for a big
     * floor triangle about as often as not, and that room's portal
     * scissored it away. */
    for (int32_t t = 0; t < num; t++) {
        struct XbmTri *tri = &tris[t];
        float mid[3];

        for (int32_t j = 0; j < 3; j++)
            mid[j] = (tri->pos[0][j] + tri->pos[1][j] + tri->pos[2][j]) / 3.0f;

        {
            float dd;
            const int32_t near = xbmGridNearest(&f->grid, mid, XBLV_ASSIGN_RINGS, &dd);
            const int32_t file = near >= 0 ? f->grid.room[near] : xblv_nearest_room_box(mid, f);

            tri->room = (uint16_t)(file & 0xffff);
            /* Dab's file >> 16 is the nofog bit (fileRoomTrianglesEach);
             * the grid holds the room only, so it stays 0 (step 6b). */
            tri->nofog = 0;
        }

        pre[t] = tri->room;

        if (tri->room > 0)
            listlen[tri->room]++;
    }

    {
        const float stageVs = xblv_stage_vs(tris, num, f, listlen);

        /* gebeanstage.c:3142-3190.  A triangle too far from its room's position
     * for a Vtx to hold (Dam's far mountains, dealt to the rooms of
     * GoldenEye's backdrop 35000 nearer) goes to the nearest room of
     * Bean's it fits.  Every room is drawn, so where it is dealt changes
     * nothing on the screen; left out, it was a hole onto the sky in the
     * mountainside, hidden only while the fog there was whole. */
    for (int32_t t = 0; t < num; t++) {
        struct XbmTri *tri = &tris[t];
        int32_t best = -1;
        float bestd = 0.0f;

        if (tri->room <= 0 || xblv_tri_fits_room(tri, tri->room, f->pos[tri->room], stageVs))
            continue;

        for (int32_t r = 1; r < f->nrooms; r++) {
            if (r != tri->room && listlen[r] > 0 && xblv_tri_fits_room(tri, r, f->pos[r], stageVs)) {
                const float dx = tri->pos[0][0] - f->pos[r][0];
                const float dy = tri->pos[0][1] - f->pos[r][1];
                const float dz = tri->pos[0][2] - f->pos[r][2];
                const float dd = dx * dx + dy * dy + dz * dz;

                if (best < 0 || dd < bestd) {
                    best = r;
                    bestd = dd;
                }
            }
        }

        if (best > 0) {
            listlen[tri->room]--;
            listlen[best]++;
            tri->room = (uint16_t)best;
            moved++;
        } else {
            /* Out of every room's reach: drawn with the backdrop, which is
             * drawn where it stands, furthest first behind the rooms.  As
             * takeBackdrop, a realloc failure leaves the triangle dealt. */
            struct XbmTri *n2 = realloc(b->tris, sizeof(*n2) * (b->num + 1));

            if (n2) {
                b->tris = n2;
                b->cap = b->num + 1;
                b->tris[b->num++] = *tri;
                listlen[tri->room]--;
                tri->room = 0;
                farOff++;
            }
        }
    }
    }

    /* gebeanstage.c:3192-3203.  A failed malloc leaves lists[r] NULL and
     * the triangles of r are dropped, as in Dab (the :3200 test). */
    for (int32_t r = 1; r < f->nrooms; r++) {
        lists[r] = listlen[r] ? malloc(sizeof(int32_t) * listlen[r]) : NULL;
        listlen[r] = 0;
    }

    for (int32_t t = 0; t < num; t++) {
        const int32_t r = tris[t].room;

        if (r > 0 && lists[r])
            lists[r][listlen[r]++] = t;
    }

    d->listlen = listlen;
    d->lists = lists;
    d->pre = pre;
    d->moved = moved;
    d->farOff = farOff;
    d->nofogs = 0;

    return 1;
}

void xblvDealFree(struct XblvDeal *d, int32_t nrooms)
{
    for (int32_t r = 1; r < nrooms; r++)
        free(d->lists[r]);

    free(d->lists);
    free(d->listlen);
    free(d->pre);
    memset(d, 0, sizeof(*d));
}

/* == gebeanstage.c:549-566 fileTriNearBean: a room's file triangle counts,
 * and whether its middle lies within one BEAN_CELL of Bean's mesh.  Dab's
 * static hiddenTris/hiddenNear become the ctx the fileTris() callback
 * hands to fn. */
struct xblv_hidden_ctx {
    int32_t tris, near;
    const struct XbmGrid *bean;
};

static void xblv_file_tri_near_bean(void *arg, const float v[3][3])
{
    struct xblv_hidden_ctx *h = arg;
    float mid[3], d;

    h->tris++;

    for (int32_t j = 0; j < 3; j++)
        mid[j] = (v[0][j] + v[1][j] + v[2][j]) / 3.0f;

    if (xbmGridNearest(h->bean, mid, 1, &d) >= 0 && d < XBM_BEAN_CELL * XBM_BEAN_CELL)
        h->near++;
}

/* == gebeanstage.c:3207-3225.  Every room Bean's mesh reaches is Bean's;
 * a kept room (file triangles, nothing dealt) whose file triangles mostly
 * lie away from the HD mesh is GoldenEye's own backdrop, hidden.  Dab
 * gates the walk on filerooms[r] (rooms with file content); here fileTris()
 * just calls nothing for an empty room, and the hiddenTris > 0 test does
 * the same. */
int32_t xblvHidden(const struct XblvFile *f, const struct XblvDeal *d, const struct XbmGrid *bean,
                   void (*fileTris)(void *ctx, int32_t r, void (*fn)(void *arg, const float v[3][3]), void *arg),
                   void *ctx, uint8_t *hidden)
{
    int32_t numHidden = 0;

    for (int32_t r = 1; r < f->nrooms; r++) {
        if (d->listlen[r] != 0)
            continue;

        {
            struct xblv_hidden_ctx h;

            h.tris = h.near = 0;
            h.bean = bean;
            fileTris(ctx, r, xblv_file_tri_near_bean, &h);

            if (h.tris > 0 && h.near * 4 < h.tris) {
                hidden[r] = 1;
                numHidden++;
            }
        }
    }

    return numHidden;
}

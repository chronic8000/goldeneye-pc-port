/*
 * Developer menu (F10) and automated XBLA texture audit helpers (D1279/D1280).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <bondconstants.h>
#include "config.h"
#include "devmenu.h"
#include "mparsenal.h"
#include "platform.h"
#include "system.h"
#include "video.h"
#include "envflag.h"
#include "game/bg.h"
#include "boss.h"
#include "xblaleaf.h"

extern s32 portDevGiveAll;

#if defined(PLATFORM_WINDOWS)
extern int _putenv(const char *s);
#else
extern int setenv(const char *name, const char *value, int overwrite);
#endif

extern struct memallocstring memallocstringtable[];
extern struct levelentry levelinfotable[];

int rommodManifestLevelCount(void);
int rommodManifestLevelId(int i);

static int portDevMenuFlag = 0;
static int portDevDiff = 0;
static int portDevForce2p = 0;
static int s_sel = 0;
static int s_levelIds[160];
static int s_levelN = 0;
static int s_listBuilt = 0;
static unsigned s_auditFramesLeft = 0;
static int s_auditQuitAtEnd = 0; /* 1 only when GE_TEXAUDIT env drives automation */

static const struct { const char *name; int id; } kShortNames[] = {
    {"Dam", LEVELID_DAM}, {"Facility", LEVELID_FACILITY}, {"Runway", LEVELID_RUNWAY},
    {"Surface1", LEVELID_SURFACE}, {"Bunker1", LEVELID_BUNKER1}, {"Silo", LEVELID_SILO},
    {"Frigate", LEVELID_FRIGATE}, {"Surface2", LEVELID_SURFACE2}, {"Bunker2", LEVELID_BUNKER2},
    {"Statue", LEVELID_STATUE}, {"Archives", LEVELID_ARCHIVES}, {"Streets", LEVELID_STREETS},
    {"Depot", LEVELID_DEPOT}, {"Train", LEVELID_TRAIN}, {"Jungle", LEVELID_JUNGLE},
    {"Control", LEVELID_CONTROL}, {"Caverns", LEVELID_CAVERNS}, {"Cradle", LEVELID_CRADLE},
    {"Aztec", LEVELID_AZTEC}, {"Egypt", LEVELID_EGYPT}, {"Cuba", LEVELID_CUBA},
    {"Complex", LEVELID_COMPLEX}, {"Temple", LEVELID_TEMPLE}, {"Citadel", LEVELID_CITADEL},
    {"Basement", LEVELID_BASEMENT}, {"Stack", LEVELID_STACK}, {"Library", LEVELID_LIBRARY},
    {"Caves", LEVELID_CAVES}, {"Facility MP", LEVELID_FACILITY_MP},
    {"Bunker2 MP", LEVELID_BUNKER2_MP}, {"Archives MP", LEVELID_ARCHIVES_MP},
    {"Caverns MP", LEVELID_CAVERNS_MP}, {"Egypt MP", LEVELID_EGYPT_MP},
};

static int devmenuHasId(int id)
{
    int j;
    for (j = 0; j < s_levelN; j++)
        if (s_levelIds[j] == id)
            return 1;
    return 0;
}

static void devmenuPushId(int id)
{
    if (id == LEVELID_NONE || id == LEVELID_DEFAULT || id == LEVELID_TITLE)
        return;
    if (s_levelN >= (int)(sizeof(s_levelIds) / sizeof(s_levelIds[0])))
        return;
    if (!devmenuHasId(id))
        s_levelIds[s_levelN++] = id;
}

static void devmenuBuildList(void)
{
    int k, i, n;

    if (s_listBuilt)
        return;
    s_levelN = 0;
    for (k = 0; memallocstringtable[k].id != 0; k++)
        devmenuPushId(memallocstringtable[k].id);
    for (i = 0; levelinfotable[i].levelID != LEVELID_MAX; i++)
        devmenuPushId(levelinfotable[i].levelID);
    n = rommodManifestLevelCount();
    for (i = 0; i < n; i++)
        devmenuPushId(rommodManifestLevelId(i));
    if (s_sel >= s_levelN)
        s_sel = 0;
    s_listBuilt = 1;
}

void devmenuRegisterConfig(void)
{
    configRegisterInt("Debug.DevMenu", &portDevMenuFlag, 0, 1);
    configRegisterInt("Debug.DevDiff", &portDevDiff, 0, 3);
    configRegisterInt("Debug.DevForce2p", &portDevForce2p, 0, 1);
    configRegisterInt("Debug.DevGiveAll", &portDevGiveAll, 0, 1); /* D1302 sandbox */
}

void devmenuInit(void)
{
    /* Call after configLoad. CLI / env override the ini value. */
    /* Port-only. Do not use "-d" / "-devmenu": tokenFind is a prefix match, so
     * those collide with Rare's Indy "-d" debug switch. */
    if (sysArgCheck("--devmenu") || getenv("GE_DEVMENU"))
        portDevMenuFlag = 1;
    if (GE_ENVFLAG("GE_TEXAUDIT")) {
        /* GE_TEXAUDIT=<frames> (or bare "1") soaks that many frames then quits.
         * Fall back to GE_QUITFRAME, then 420. tools_pc/texaudit.ps1 sets both. */
        unsigned frames = 420;
        const char *ta = getenv("GE_TEXAUDIT");
        const char *qf;
        int n;
        if (ta && (n = atoi(ta)) > 1)
            frames = (unsigned)n;
        else if ((qf = getenv("GE_QUITFRAME")) != NULL && (n = atoi(qf)) > 0)
            frames = (unsigned)n;
        devmenuStartTexAudit(frames);
    }
}

int devmenuEnabled(void)
{
    return portDevMenuFlag != 0;
}

int devmenuLevelCount(void)
{
    if (!devmenuEnabled())
        return 0;
    devmenuBuildList();
    return s_levelN;
}

int devmenuLevelId(int index)
{
    devmenuBuildList();
    if (index < 0 || index >= s_levelN)
        return LEVELID_NONE;
    return s_levelIds[index];
}

void devmenuLevelLabel(int index, char *out, int n)
{
    int id, j;
    const char *bg;

    if (!out || n <= 0)
        return;
    out[0] = 0;
    id = devmenuLevelId(index);
    if (id == LEVELID_NONE)
        return;
    for (j = 0; j < (int)(sizeof(kShortNames) / sizeof(kShortNames[0])); j++) {
        if (kShortNames[j].id == id) {
            snprintf(out, (size_t)n, "%s (%d)", kShortNames[j].name, id);
            return;
        }
    }
    bg = "";
    for (j = 0; levelinfotable[j].levelID != LEVELID_MAX; j++) {
        if (levelinfotable[j].levelID == id) {
            bg = (const char *)levelinfotable[j].bg_seg_filename;
            break;
        }
    }
    snprintf(out, (size_t)n, "stage %d  %s", id, bg);
}

int devmenuSelectedIndex(void)
{
    devmenuBuildList();
    return s_sel;
}

void devmenuCycleLevel(int dir)
{
    int n = devmenuLevelCount();
    if (n <= 0)
        return;
    if (dir >= 0)
        s_sel = (s_sel + 1) % n;
    else
        s_sel = (s_sel + n - 1) % n;
}

int devmenuDifficulty(void)
{
    return portDevDiff;
}

void devmenuCycleDifficulty(int dir)
{
    if (dir >= 0)
        portDevDiff = (portDevDiff + 1) % 4;
    else
        portDevDiff = (portDevDiff + 3) % 4;
}

int devmenuForce2p(void)
{
    return portDevForce2p;
}

void devmenuSetForce2p(int on)
{
    portDevForce2p = on ? 1 : 0;
}

void portXblaTexAuditSnapshot(int *dropped, int *nserved, int *ntris, int *built);
void portXblaBackdropAuditSnapshot(int *kept, int *drawn, int *skipUv, int *skipS16);
void portXblaPropAuditSnapshot(int32_t *dropped);
extern s32 g_StageNum;

static void devmenuWriteAuditLine(FILE *f, const char *tag)
{
    int dropped = -1, nserved = -1, ntris = -1, built = 0;
    int bdKept = -1, bdDrawn = -1, bdSkipUv = -1, bdSkipS16 = -1;
    int32_t propDropped = -1;
    int uvRetry = -1;

    portXblaTexAuditSnapshot(&dropped, &nserved, &ntris, &built);
    portXblaBackdropAuditSnapshot(&bdKept, &bdDrawn, &bdSkipUv, &bdSkipS16);
    portXblaPropAuditSnapshot(&propDropped);
    uvRetry = (int)xblLeafUvRetryCount();
    fprintf(f, "%s stage=%d xbla_built=%d served=%d tris=%d dropped=%d "
                "bd_kept=%d bd_drawn=%d bd_skip_uv=%d bd_skip_s16=%d "
                "prop_dropped=%d uv_retry=%d\n",
            tag, (int)g_StageNum, built, nserved, ntris, dropped,
            bdKept, bdDrawn, bdSkipUv, bdSkipS16, (int)propDropped, uvRetry);
    fflush(f);
}

static void devmenuAppendAuditReport(const char *tag)
{
    FILE *f;
    char path[512];
    time_t now;
    struct tm tm;
    int dropped = -1, nserved = -1, ntris = -1, built = 0;

    /* Always under the data dir ($S) — cwd may be deps/ with no scratch/. */
    snprintf(path, sizeof(path), "%s", sysResolvePath("$S/texaudit-report.txt"));
    f = fopen(path, "a");
    if (!f) {
        sysLogPrintf(LOG_ERROR, "devmenu: cannot write %s", path);
        return;
    }
    now = time(NULL);
    tm = *localtime(&now);
    fprintf(f, "# %04d-%02d-%02d %02d:%02d:%02d %s\n",
            tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
            tm.tm_hour, tm.tm_min, tm.tm_sec, tag ? tag : "");
    devmenuWriteAuditLine(f, "AUDIT");
    fclose(f);
    {
        int bdKept = -1, bdDrawn = -1, bdSkipUv = -1, bdSkipS16 = -1;
        int32_t propDropped = -1;
        portXblaTexAuditSnapshot(&dropped, &nserved, &ntris, &built);
        portXblaBackdropAuditSnapshot(&bdKept, &bdDrawn, &bdSkipUv, &bdSkipS16);
        portXblaPropAuditSnapshot(&propDropped);
        sysLogPrintf(LOG_INFO,
                     "AUDIT stage=%d xbla_built=%d served=%d tris=%d dropped=%d "
                     "bd_kept=%d bd_drawn=%d bd_skip_uv=%d bd_skip_s16=%d "
                     "prop_dropped=%d uv_retry=%d tag=%s -> %s",
                     (int)g_StageNum, built, nserved, ntris, dropped,
                     bdKept, bdDrawn, bdSkipUv, bdSkipS16, (int)propDropped,
                     (int)xblLeafUvRetryCount(), tag ? tag : "", path);
    }
}

void devmenuLaunchSelected(void)
{
    char args[320];
    int id;
    int pos;

    if (!devmenuEnabled())
        return;
    devmenuBuildList();
    if (s_levelN <= 0)
        return;
    id = s_levelIds[s_sel];
    pos = snprintf(args, sizeof(args), "--devmenu");
    if (id >= 0 && id <= 99)
        pos += snprintf(args + pos, sizeof(args) - (size_t)pos, " -level_%02d", id);
    else
        pos += snprintf(args + pos, sizeof(args) - (size_t)pos, " -devstage %d", id);
    pos += snprintf(args + pos, sizeof(args) - (size_t)pos, " -hard%d", portDevDiff);
    if (portDevForce2p) {
#if defined(PLATFORM_WINDOWS)
        _putenv("GE_FORCE2P=1");
#else
        setenv("GE_FORCE2P", "1", 1);
#endif
    }
    sysLogPrintf(LOG_INFO, "devmenu: relaunch \"%s\"", args);
    configSave();
    if (sysRelaunchWithArgs(args) == 0)
        videoRequestRestart("devmenu level");
    else
        sysLogPrintf(LOG_ERROR, "devmenu: relaunch failed");
}

void devmenuStartTexAudit(unsigned frames)
{
    /* Env-driven automation (tools_pc/texaudit.ps1): soak N frames then quit.
     * F10 row: immediate snapshot only — mid-session putenv of GE_XBROOMLOG is
     * useless (GE_ENVFLAG is cached; rooms already built) and a silent 420-frame
     * wait looked like "nothing happened". */
    s_auditQuitAtEnd = GE_ENVFLAG("GE_TEXAUDIT") ? 1 : 0;
#if defined(PLATFORM_WINDOWS)
    _putenv("GE_XBROOMLOG=1");
#else
    setenv("GE_XBROOMLOG", "1", 1);
#endif
    if (s_auditQuitAtEnd) {
        s_auditFramesLeft = frames > 0 ? frames : 420;
        sysLogPrintf(LOG_INFO, "devmenu: texture audit soak %u frames (quit when done)",
                     s_auditFramesLeft);
        devmenuAppendAuditReport("START");
    } else {
        s_auditFramesLeft = 0;
        devmenuAppendAuditReport("SNAPSHOT");
    }
}

void devmenuFrameTick(void)
{
    if (!GE_ENVFLAG("GE_TEXAUDIT") && s_auditFramesLeft == 0)
        return;
    if (s_auditFramesLeft == 0)
        return;
    if (--s_auditFramesLeft == 0) {
        devmenuAppendAuditReport("END");
        if (s_auditQuitAtEnd)
            videoRequestQuit("GE_TEXAUDIT");
        else
            sysLogPrintf(LOG_INFO, "devmenu: texture audit finished (still running)");
    }
}
/*
 * D1307: Game.QoLSmarterAllies — see port/include/qolallies.h.
 */
#include "qolallies.h"

#include <stddef.h>

#include "bondconstants.h"
#include "bondtypes.h"
#include "chraction.h"
#include "lv.h"
#include "random.h"

s32 portQoLSmarterAllies = 0;

/* Effective toughness: 2x max HP + damage scales below. */
#define QOL_ALLY_HP_SCALE       2.0f
#define QOL_ALLY_FF_SCALE       0.35f  /* Bond's shots — still hurt, rarely delete */
#define QOL_ALLY_OTHER_SCALE    0.55f  /* enemy / explosion fire */
#define QOL_DODGE_COOLDOWN60    90     /* ~1.5 s at 60 */
#define QOL_GUARD_NEARMISS_PCT  140    /* ~55% of 255 */

#define QOL_ALLY_TRACK 48

struct qolAllySlot {
    const ChrRecord *chr;
    u8  wantDodge;
    u16 cool60;
};

static struct qolAllySlot s_slots[QOL_ALLY_TRACK];
static int s_nslots;

void qolAlliesStageReset(void)
{
    s_nslots = 0;
}

int qolAlliesIsStoryAlly(const struct ChrRecord *chr)
{
    s32 body;

    if (chr == NULL || chr->prop == NULL)
        return 0;
    if (chr->prop->type == PROP_TYPE_VIEWER)
        return 0;

    body = (s32)(s8)chr->bodynum;
    switch (body) {
    case BODY_Natalya_Skirt:
    case BODY_Natalya_Jungle_Fatigues:
    case BODY_Boris:
    case BODY_Valentin_:
    case BODY_Scientist_1_Male:
    case BODY_Scientist_2_Female:
    case BODY_Rosika:
    case BODY_Male_Mishkin:
    case BODY_Siberian_Guard_1_Mishkin:
    case BODY_Male_Dave_Dr_Doak:
        return 1;
    default:
        return 0;
    }
}

static struct qolAllySlot *qolAllyFind(const ChrRecord *chr, int create)
{
    int i;
    for (i = 0; i < s_nslots; i++) {
        if (s_slots[i].chr == chr)
            return &s_slots[i];
    }
    if (!create || s_nslots >= QOL_ALLY_TRACK)
        return NULL;
    s_slots[s_nslots].chr = chr;
    s_slots[s_nslots].wantDodge = 0;
    s_slots[s_nslots].cool60 = 0;
    return &s_slots[s_nslots++];
}

void qolAlliesBoostMaxDamage(ChrRecord *chr)
{
    if (!portQoLSmarterAllies || !qolAlliesIsStoryAlly(chr))
        return;
    chr->maxdamage *= QOL_ALLY_HP_SCALE;
}

void qolAlliesOnBodyReady(ChrRecord *chr)
{
    if (!portQoLSmarterAllies || chr == NULL)
        return;
    /* Default spawn HP (no AI SetMyHealthTotal yet). chrSetMaxDamage also
     * boosts when a script later authors health. */
    if (qolAlliesIsStoryAlly(chr))
        qolAlliesBoostMaxDamage(chr);
}

f32 qolAlliesScaleDamage(ChrRecord *chr, f32 damage, int fromPlayer)
{
    if (!portQoLSmarterAllies || damage <= 0.0f || !qolAlliesIsStoryAlly(chr))
        return damage;
    return damage * (fromPlayer ? QOL_ALLY_FF_SCALE : QOL_ALLY_OTHER_SCALE);
}

void qolAlliesRequestDodge(ChrRecord *chr)
{
    struct qolAllySlot *s;

    if (!portQoLSmarterAllies || !qolAlliesIsStoryAlly(chr))
        return;
    s = qolAllyFind(chr, 1);
    if (s != NULL)
        s->wantDodge = 1;
}

static int qolAllyCanStealAction(const ChrRecord *chr)
{
    switch (chr->actiontype) {
    case ACT_STAND:
    case ACT_ANIM:
    case ACT_PATROL:
    case ACT_GOPOS:
    case ACT_SURPRISED:
        return 1;
    default:
        return 0;
    }
}

static int qolTryDodgeAnim(ChrRecord *chr)
{
    if (actor_steps_sideways(chr))
        return 1;
    if (actor_hops_sideways(chr))
        return 1;
    return check_if_able_to_then_kneel(chr);
}

void qolAlliesTick(ChrRecord *chr)
{
    struct qolAllySlot *s;
    int nearMiss;

    if (!portQoLSmarterAllies || chr == NULL || chr->prop == NULL)
        return;
    if (chr->prop->type == PROP_TYPE_VIEWER)
        return;
    if (chr->actiontype == ACT_DIE || chr->actiontype == ACT_DEAD)
        return;

    nearMiss = (chr->chrflags & CHRFLAG_NEAR_MISS) != 0;

    if (qolAlliesIsStoryAlly(chr)) {
        s = qolAllyFind(chr, nearMiss ? 1 : 0);
        if (s == NULL)
            return;
        if (s->cool60 > 0) {
            if (s->cool60 > (u16)g_ClockTimer)
                s->cool60 -= (u16)g_ClockTimer;
            else
                s->cool60 = 0;
        }
        if (nearMiss)
            s->wantDodge = 1;
        if (!s->wantDodge || s->cool60 > 0)
            return;
        if (!qolAllyCanStealAction(chr))
            return;
        if (qolTryDodgeAnim(chr)) {
            s->wantDodge = 0;
            s->cool60 = QOL_DODGE_COOLDOWN60;
        }
        return;
    }

    /* Non-ally NPCs: occasional near-miss sidestep only (no HP / FF change). */
    if (!nearMiss || !qolAllyCanStealAction(chr))
        return;
    if ((randomGetNext() & 0xff) > QOL_GUARD_NEARMISS_PCT)
        return;
    (void)qolTryDodgeAnim(chr);
}

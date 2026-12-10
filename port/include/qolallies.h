/*
 * D1307: Game.QoLSmarterAllies — opt-in ally toughness + light combat reactions.
 *
 * Off by default; Original N64 preset forces it off. When on:
 *  - Story allies (Natalya, Boris, Valentin, Mishkin, scientists, …) take less
 *    damage (especially from Bond) but still flinch / argh as usual.
 *  - Their max health is raised when set.
 *  - Allies sidestep or kneel after a hit or near-miss once the hurt anim ends.
 *  - Other NPCs get a lighter near-miss sidestep chance (same command the
 *    global guard lists already use).
 *
 * Port sidecar only: no ChrRecord fields. Faithful path is byte-identical when
 * the flag is off.
 */
#ifndef PORT_QOLALLIES_H
#define PORT_QOLALLIES_H

#include <PR/ultratypes.h>

struct ChrRecord;

extern s32 portQoLSmarterAllies;

int  qolAlliesIsStoryAlly(const struct ChrRecord *chr);
void qolAlliesOnBodyReady(struct ChrRecord *chr);
void qolAlliesBoostMaxDamage(struct ChrRecord *chr);
f32  qolAlliesScaleDamage(struct ChrRecord *chr, f32 damage, int fromPlayer);
void qolAlliesRequestDodge(struct ChrRecord *chr);
void qolAlliesTick(struct ChrRecord *chr);
void qolAlliesStageReset(void);

#endif

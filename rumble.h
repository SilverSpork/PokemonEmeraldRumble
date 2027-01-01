#ifndef GUARD_RUMBLE_H
#define GUARD_RUMBLE_H

#include "global.h"

struct Pokemon;

#define RUMBLE_GPIO_BIT   (1 << 3)

// PWM motor strength levels (60Hz VBlank duty cycle)
#define RUMBLE_PWR_OFF    0  //   0%
#define RUMBLE_PWR_LIGHT  1  // ~33% duty (1 frame ON, 2 frames OFF)
#define RUMBLE_PWR_HALF   2  //  50% duty (1 frame ON, 1 frame OFF)
#define RUMBLE_PWR_HIGH   3  //  80% duty (4 frames ON, 1 frame OFF)
#define RUMBLE_PWR_FULL   4  // 100% duty (continuous MAX motor strength)

// Rumble duration presets (in frames at ~60fps)
#define RUMBLE_NONE       0
#define RUMBLE_TINY       2
#define RUMBLE_ESCAPE     3
#define RUMBLE_LIGHT      4
#define RUMBLE_SWITCH     6
#define RUMBLE_NORMAL     6
#define RUMBLE_LEVELUP    8
#define RUMBLE_LEDGE      10
#define RUMBLE_MEDIUM     10
#define RUMBLE_CUT        12
#define RUMBLE_EVO_FLASH  12
#define RUMBLE_BOULDER    14
#define RUMBLE_SHINY      14
#define RUMBLE_STRONG     16
#define RUMBLE_FAINT      20
#define RUMBLE_PLAYER_KO  26
#define RUMBLE_CATCH      24

extern volatile u8 gRumbleGpioBit;
extern volatile u8 gGpioRtcBusy;

void RumbleInit(void);
void RumbleStart(u8 duration);
void RumbleStartPower(u8 duration, u8 power);
void RumbleStop(void);
void RumbleFrame(void);
void RumbleResetBattleState(void);
void RumbleNotifyPlayerMonEntered(void);
void RumbleOnWildMonAppear(struct Pokemon *mon);
void RumbleStartMoveAnim(u16 move, s32 damage, u16 targetMaxHp, u16 flags, u8 critMultiplier, u8 attacker, u8 target);
void RumbleStartStatusAnim(u8 statusAnimId, u8 battler);
void RumbleStartBattleTableAnim(u8 tableId);
void RumbleSetAnimPower(u8 power);
void RumbleAnimImpactSpike(u8 frames, u8 power);
void RumbleStopMoveAnim(void);
void RumbleStartOhkoDrain(void);
void RumbleOnAttack(u16 move, s32 damage, u16 targetMaxHp, u16 flags, u8 critMultiplier);
void RumbleOnSelfDamage(s32 damage, u16 maxHp);
void RumblePulseLowHP(void);

#endif // GUARD_RUMBLE_H

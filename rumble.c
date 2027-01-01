#include "global.h"
#include "battle.h"
#include "battle_anim.h"
#include "battle_controllers.h"
#include "battle_interface.h"
#include "m4a.h"
#include "main.h"
#include "pokemon.h"
#include "constants/battle_anim.h"
#include "constants/battle_move_effects.h"
#include "constants/moves.h"
#include "rumble.h"

#define GPIO_PORT_DATA        (*(vu16 *)0x080000C4)
#define GPIO_PORT_DIRECTION   (*(vu16 *)0x080000C6)
#define GPIO_PORT_READ_ENABLE (*(vu16 *)0x080000C8)

#define ANIM_RUMBLE_MAX_FRAMES 600
#define OHKO_DRAIN_MAX_FRAMES  180

// Song headers from sound/songs/midi/
extern struct SongHeader se_low_health;
extern struct SongHeader mus_heal;

enum
{
    ANIM_MODE_FLAT,          // Constant strength for entire move animation
    ANIM_MODE_RAMP_LOW_MAX,  // Long storm/flurry: LOW -> HALF -> HIGH -> MAX
    ANIM_MODE_RAMP_MED_MAX,  // Beam/energy moves: HALF -> HIGH -> MAX
    ANIM_MODE_SCRIPTED,      // Driven frame-by-frame via animrumble script commands
    ANIM_MODE_POISON_PULSE,  // Synced to Status_Poison 13-frame SE_M_TOXIC bubble cadence
    ANIM_MODE_BURN_CRACKLE,  // Synced to Status_Burn flickering flame cadence
    ANIM_MODE_PARALYZE_ZAP,  // Synced to Status_Paralysis rapid electric zap
    ANIM_MODE_FREEZE_SHIVER, // Synced to Status_Freeze ice cube lock
    ANIM_MODE_SLEEP_BREATHE, // Synced to Status_Sleep 2 gentle floating Z breaths
    ANIM_MODE_CONFUSE_DIZZY, // Synced to Status_Confusion 13-frame dizzy cadence
    ANIM_MODE_INFAT_HEART,   // Synced to Status_Infatuation 3 rising hearts
    ANIM_MODE_SANDSTORM,     // Synced to Sandstorm blowing sand gusts
    ANIM_MODE_HAIL_PELT,     // Synced to Hail 8-frame SE_M_HAIL pelt cadence
    ANIM_MODE_RAIN_PATTER,   // Subtle light patter for Rain Dance / Rain continues
};

volatile u8 gRumbleGpioBit;
volatile u8 gGpioRtcBusy;

static u8 sRumbleTimer;
static u8 sRumblePower;
static bool8 sRumbleIsLowHp;

static bool8 sAnimRumbleActive;
static u8 sAnimRumbleMode;
static u8 sAnimRumblePower;
static u16 sAnimRumbleElapsed;
static u16 sAnimRumbleSafetyTimer;
static u8 sAnimImpactSpikeTimer;
static u8 sAnimImpactSpikePower;

static bool8 sOhkoDrainActive;
static u8 sOhkoDrainGrace;
static u8 sOhkoDrainSafetyTimer;

static bool8 sBattlePlayerEntered;
static u8 sLowHpPulseTimer;
static u8 sPwmPhase;
static u8 sLastWrittenGpioBit;

static void RumbleWriteHardware(void)
{
    // If SII RTC is actively bit-banging bits 0-2, it will OR gRumbleGpioBit
    // into its own writes so we never corrupt an in-progress RTC transaction.
    if (gGpioRtcBusy)
        return;

    if (gRumbleGpioBit == sLastWrittenGpioBit)
        return;

    GPIO_PORT_DIRECTION = RUMBLE_GPIO_BIT;
    GPIO_PORT_DATA = gRumbleGpioBit;
    sLastWrittenGpioBit = gRumbleGpioBit;
}

static u8 ComputePwmBit(u8 power, u8 phase)
{
    switch (power)
    {
    case RUMBLE_PWR_FULL:
        // 100% MAX continuous
        return RUMBLE_GPIO_BIT;
    case RUMBLE_PWR_HIGH:
        // 80% duty cycle: 4 frames ON, 1 frame OFF
        return ((phase % 5) != 4) ? RUMBLE_GPIO_BIT : 0;
    case RUMBLE_PWR_HALF:
        // 50% duty cycle: 1 frame ON, 1 frame OFF
        return ((phase & 1) == 0) ? RUMBLE_GPIO_BIT : 0;
    case RUMBLE_PWR_LIGHT:
        // ~33% duty cycle: 1 frame ON, 2 frames OFF
        return ((phase % 3) == 0) ? RUMBLE_GPIO_BIT : 0;
    default:
        return 0;
    }
}

static bool8 IsLowHpBeepPlayingNow(void)
{
    if (!gMain.inBattle || gBattleOutcome != 0 || !sBattlePlayerEntered)
        return FALSE;

    if (gMPlayInfo_SE3.songHeader != &se_low_health)
        return FALSE;
    if ((gMPlayInfo_SE3.status & MUSICPLAYER_STATUS_TRACK) == 0)
        return FALSE;
    if ((gMPlayInfo_SE3.status & MUSICPLAYER_STATUS_PAUSE) != 0)
        return FALSE;

    // se_low_health runs at 150 BPM (1 tick = 1 GBA frame):
    // ticks 0..11 = High beep (Dn4), ticks 12..23 = Low beep (An3), ticks 24..35 = Silence
    return ((gMPlayInfo_SE3.clock % 36) < 24);
}

static bool8 IsLowHpSongActive(void)
{
    return (gMPlayInfo_SE3.songHeader == &se_low_health
         && (gMPlayInfo_SE3.status & MUSICPLAYER_STATUS_TRACK) != 0
         && (gMPlayInfo_SE3.status & MUSICPLAYER_STATUS_PAUSE) == 0);
}

static u8 GetHealChimePower(void)
{
    struct MusicPlayerInfo *healPlayer = gMPlayTable[2].info;
    u32 tick;

    if (healPlayer == NULL || healPlayer->songHeader != &mus_heal)
        return RUMBLE_PWR_OFF;
    if ((healPlayer->status & MUSICPLAYER_STATUS_TRACK) == 0)
        return RUMBLE_PWR_OFF;
    if ((healPlayer->status & MUSICPLAYER_STATUS_PAUSE) != 0)
        return RUMBLE_PWR_OFF;

    // mus_heal Track 1 iconic 5-chime melody ("ding... ding... ding-ding-DIIING!"):
    // Chime 1 (Bn4): ticks 0..11  (v112)
    // Chime 2 (Bn4): ticks 24..35 (v112)
    // Chime 3 (Bn4): ticks 48..59 (v112)
    // Chime 4 (Gs4): ticks 60..71 (v112)
    // Chime 5 (En5): ticks 72..83 (v112 final high chime)
    tick = healPlayer->clock;
    if (tick < 9)
        return RUMBLE_PWR_HALF;
    if (tick >= 24 && tick < 33)
        return RUMBLE_PWR_HALF;
    if (tick >= 48 && tick < 57)
        return RUMBLE_PWR_HIGH;
    if (tick >= 60 && tick < 69)
        return RUMBLE_PWR_HIGH;
    if (tick >= 72 && tick < 86)
        return RUMBLE_PWR_FULL;

    return RUMBLE_PWR_OFF;
}

static u8 ClassifyMoveAnimMode(u16 move)
{
    switch (move)
    {
    // Frame-by-frame hit-choreographed in data/battle_anim_scripts.s
    case MOVE_THUNDER:
    case MOVE_THUNDERBOLT:
    case MOVE_BLIZZARD:
    case MOVE_HYPER_BEAM:
    case MOVE_ICE_BEAM:
    case MOVE_FIRE_BLAST:
    case MOVE_FLAMETHROWER:
    case MOVE_HYDRO_PUMP:
    case MOVE_PSYCHIC:
    case MOVE_ROCK_TOMB:
    case MOVE_SELF_DESTRUCT:
    case MOVE_EXPLOSION:
    case MOVE_GUILLOTINE:
    case MOVE_ROCK_SLIDE:
    case MOVE_HORN_DRILL:
    case MOVE_ERUPTION:
    case MOVE_LUSTER_PURGE:
    case MOVE_MIST_BALL:
    case MOVE_WATER_SPOUT:
    case MOVE_VOLT_TACKLE:
    case MOVE_LEAF_BLADE:
    case MOVE_SACRED_FIRE:
    case MOVE_SOLAR_BEAM:
    case MOVE_SLUDGE_BOMB:
    case MOVE_MEGAHORN:
    case MOVE_AEROBLAST:
    case MOVE_DYNAMIC_PUNCH:
    case MOVE_ZAP_CANNON:
    case MOVE_SHADOW_BALL:
    case MOVE_BLAZE_KICK:
    case MOVE_HYPER_VOICE:
    case MOVE_SHEER_COLD:
    case MOVE_DRAGON_CLAW:
    case MOVE_METEOR_MASH:
    case MOVE_FRENZY_PLANT:
    case MOVE_BLAST_BURN:
    case MOVE_OVERHEAT:
    case MOVE_HYDRO_CANNON:
    case MOVE_PSYCHO_BOOST:
    case MOVE_SKY_UPPERCUT:
        return ANIM_MODE_SCRIPTED;

    // Earthquake & ground quakes stay full MAX strength throughout
    case MOVE_EARTHQUAKE:
    case MOVE_FISSURE:
    case MOVE_MAGNITUDE:
        return ANIM_MODE_FLAT;

    // Long storms / flurries: start LOW (33%) and build up to MAX (100%)
    case MOVE_SURF:
    case MOVE_WHIRLPOOL:
    case MOVE_TWISTER:
    case MOVE_HEAT_WAVE:
    case MOVE_PETAL_DANCE:
    case MOVE_OUTRAGE:
    case MOVE_SKY_ATTACK:
    case MOVE_RAZOR_WIND:
    case MOVE_MUDDY_WATER:
        return ANIM_MODE_RAMP_LOW_MAX;

    // Beam & energy attacks: start MEDIUM (50%) and ramp to MAX (100%) by end
    case MOVE_PSYBEAM:
    case MOVE_AURORA_BEAM:
    case MOVE_BUBBLE_BEAM:
    case MOVE_SIGNAL_BEAM:
    case MOVE_DRAGON_BREATH:
    case MOVE_WATER_PULSE:
    case MOVE_OCTAZOOKA:
    case MOVE_DOOM_DESIRE:
        return ANIM_MODE_RAMP_MED_MAX;

    default:
        return ANIM_MODE_FLAT;
    }
}

static u8 ComputeCurrentAnimPower(void)
{
    u8 power = sAnimRumblePower;

    if (sAnimRumbleMode == ANIM_MODE_RAMP_LOW_MAX)
    {
        if (sAnimRumbleElapsed >= 68)
            power = RUMBLE_PWR_FULL;
        else if (sAnimRumbleElapsed >= 46)
            power = RUMBLE_PWR_HIGH;
        else if (sAnimRumbleElapsed >= 24)
            power = RUMBLE_PWR_HALF;
        else
            power = RUMBLE_PWR_LIGHT;
    }
    else if (sAnimRumbleMode == ANIM_MODE_RAMP_MED_MAX)
    {
        if (sAnimRumbleElapsed >= 42)
            power = RUMBLE_PWR_FULL;
        else if (sAnimRumbleElapsed >= 20)
            power = RUMBLE_PWR_HIGH;
        else
            power = RUMBLE_PWR_HALF;
    }
    else if (sAnimRumbleMode == ANIM_MODE_POISON_PULSE)
    {
        // Status_Poison loops SE_M_TOXIC every 13 frames (6 pulses over ~1.3s)
        power = ((sAnimRumbleElapsed % 13) < 8) ? sAnimRumblePower : RUMBLE_PWR_OFF;
    }
    else if (sAnimRumbleMode == ANIM_MODE_BURN_CRACKLE)
    {
        // Status_Burn flickering flame crackle
        power = ((sAnimRumbleElapsed % 7) < 5) ? sAnimRumblePower : RUMBLE_PWR_OFF;
    }
    else if (sAnimRumbleMode == ANIM_MODE_PARALYZE_ZAP)
    {
        // Status_Paralysis rapid electric zap bursts
        power = ((sAnimRumbleElapsed % 5) < 3) ? sAnimRumblePower : RUMBLE_PWR_OFF;
    }
    else if (sAnimRumbleMode == ANIM_MODE_FREEZE_SHIVER)
    {
        // Status_Freeze ice cube lock & double shimmer (first 66 frames)
        if (sAnimRumbleElapsed < 66 && (sAnimRumbleElapsed % 20) < 8)
            power = sAnimRumblePower;
        else
            power = RUMBLE_PWR_OFF;
    }
    else if (sAnimRumbleMode == ANIM_MODE_SLEEP_BREATHE)
    {
        // Status_Sleep 2 gentle floating Z breaths spaced 30 frames apart
        if (sAnimRumbleElapsed < 12 || (sAnimRumbleElapsed >= 30 && sAnimRumbleElapsed < 42))
            power = sAnimRumblePower;
        else
            power = RUMBLE_PWR_OFF;
    }
    else if (sAnimRumbleMode == ANIM_MODE_CONFUSE_DIZZY)
    {
        // Status_Confusion loops SE_M_DIZZY_PUNCH every 13 frames
        power = ((sAnimRumbleElapsed % 13) < 6) ? sAnimRumblePower : RUMBLE_PWR_OFF;
    }
    else if (sAnimRumbleMode == ANIM_MODE_INFAT_HEART)
    {
        // Status_Infatuation 3 rising hearts at frames 0, 16, 32
        if (sAnimRumbleElapsed < 44 && (sAnimRumbleElapsed % 16) < 6)
            power = sAnimRumblePower;
        else
            power = RUMBLE_PWR_OFF;
    }
    else if (sAnimRumbleMode == ANIM_MODE_SANDSTORM)
    {
        // Sandstorm gust surges across the 7 blowing sand crescents
        if (sAnimRumbleElapsed >= 14 && sAnimRumbleElapsed < 96 && ((sAnimRumbleElapsed - 14) % 12) < 6)
            power = (sAnimRumbleElapsed >= 38 && sAnimRumbleElapsed < 74) ? RUMBLE_PWR_HALF : RUMBLE_PWR_LIGHT;
        else
            power = RUMBLE_PWR_OFF;
    }
    else if (sAnimRumbleMode == ANIM_MODE_HAIL_PELT)
    {
        // Hailstone taps synced to loopsewithpan SE_M_HAIL every 8 frames
        if (sAnimRumbleElapsed >= 12 && sAnimRumbleElapsed < 96 && ((sAnimRumbleElapsed - 12) % 8) < 3)
            power = RUMBLE_PWR_HALF;
        else
            power = RUMBLE_PWR_OFF;
    }
    else if (sAnimRumbleMode == ANIM_MODE_RAIN_PATTER)
    {
        // Gentle, unobtrusive raindrop patter
        if (sAnimRumbleElapsed >= 14 && sAnimRumbleElapsed < 110 && ((sAnimRumbleElapsed - 14) % 16) < 3)
            power = RUMBLE_PWR_LIGHT;
        else
            power = RUMBLE_PWR_OFF;
    }

    if (sAnimImpactSpikeTimer > 0 && sAnimImpactSpikePower > power)
        power = sAnimImpactSpikePower;

    return power;
}

void RumbleInit(void)
{
    sRumbleTimer = 0;
    sRumblePower = RUMBLE_PWR_OFF;
    sRumbleIsLowHp = FALSE;
    sAnimRumbleActive = FALSE;
    sAnimRumbleMode = ANIM_MODE_FLAT;
    sAnimRumblePower = RUMBLE_PWR_OFF;
    sAnimRumbleElapsed = 0;
    sAnimRumbleSafetyTimer = 0;
    sAnimImpactSpikeTimer = 0;
    sAnimImpactSpikePower = RUMBLE_PWR_OFF;
    sOhkoDrainActive = FALSE;
    sOhkoDrainGrace = 0;
    sOhkoDrainSafetyTimer = 0;
    sBattlePlayerEntered = FALSE;
    sLowHpPulseTimer = 0;
    sPwmPhase = 0;
    gRumbleGpioBit = 0;
    gGpioRtcBusy = 0;
    sLastWrittenGpioBit = 0xFF;
    GPIO_PORT_READ_ENABLE = 1;
    RumbleWriteHardware();
}

void RumbleResetBattleState(void)
{
    sBattlePlayerEntered = FALSE;
    sLowHpPulseTimer = 0;
    sAnimRumbleActive = FALSE;
    sAnimRumbleMode = ANIM_MODE_FLAT;
    sAnimRumblePower = RUMBLE_PWR_OFF;
    sAnimRumbleElapsed = 0;
    sAnimRumbleSafetyTimer = 0;
    sAnimImpactSpikeTimer = 0;
    sAnimImpactSpikePower = RUMBLE_PWR_OFF;
    sOhkoDrainActive = FALSE;
    sOhkoDrainGrace = 0;
    sOhkoDrainSafetyTimer = 0;
}

void RumbleNotifyPlayerMonEntered(void)
{
    sBattlePlayerEntered = TRUE;
    // Brief grace pause so HP bar pulsing starts cleanly after the send-out rumble
    sLowHpPulseTimer = 24;
}

void RumbleOnWildMonAppear(struct Pokemon *mon)
{
    u16 species = GetMonData(mon, MON_DATA_SPECIES);
    u8 level = GetMonData(mon, MON_DATA_LEVEL);
    u16 bst = gSpeciesInfo[species].baseHP
            + gSpeciesInfo[species].baseAttack
            + gSpeciesInfo[species].baseDefense
            + gSpeciesInfo[species].baseSpeed
            + gSpeciesInfo[species].baseSpAttack
            + gSpeciesInfo[species].baseSpDefense;

    if (bst >= 520 || level >= 45)
        RumbleStartPower(22, RUMBLE_PWR_FULL);   // Legendary / high-level strong wild mon
    else if (bst >= 420 || level >= 28)
        RumbleStartPower(15, RUMBLE_PWR_HIGH);   // Strong / evolved wild mon
    else if (bst >= 320 || level >= 14)
        RumbleStartPower(10, RUMBLE_PWR_HALF);   // Mid-level wild mon
    else
        RumbleStartPower(7, RUMBLE_PWR_LIGHT);   // Weak / early-route wild mon
}

static void RumbleStartInternal(u8 duration, u8 power, bool8 isLowHp)
{
    if (duration == 0 || power == RUMBLE_PWR_OFF)
        return;

    // Non-HP gameplay events always override an in-progress yellow HP pulse
    if (sRumbleTimer > 0 && !(sRumbleIsLowHp && !isLowHp))
    {
        if (power < sRumblePower)
            return;
        if (power == sRumblePower && duration <= sRumbleTimer)
            return;
    }

    sRumbleTimer = duration;
    sRumblePower = power;
    sRumbleIsLowHp = isLowHp;
    sPwmPhase = 0;
}

void RumbleStartPower(u8 duration, u8 power)
{
    RumbleStartInternal(duration, power, FALSE);
}

void RumbleStart(u8 duration)
{
    RumbleStartInternal(duration, RUMBLE_PWR_FULL, FALSE);
}

void RumbleStop(void)
{
    sRumbleTimer = 0;
    sRumblePower = RUMBLE_PWR_OFF;
    sRumbleIsLowHp = FALSE;
    sAnimRumbleActive = FALSE;
    sAnimRumblePower = RUMBLE_PWR_OFF;
    sAnimRumbleSafetyTimer = 0;
    sAnimImpactSpikeTimer = 0;
    sOhkoDrainActive = FALSE;
    sOhkoDrainSafetyTimer = 0;
    sLowHpPulseTimer = 0;
    gRumbleGpioBit = 0;
    sLastWrittenGpioBit = 0xFF;
    RumbleWriteHardware();
}

void RumbleStartMoveAnim(u16 move, s32 damage, u16 targetMaxHp, u16 flags, u8 critMultiplier, u8 attacker, u8 target)
{
    u8 movePower = gBattleMoves[move].power;
    u8 mode;
    u8 motorPower;

    // Status / stat-changing moves (power == 0):
    // Consistently give a light rumble for moves targeting another battler (Sand-Attack, Growl, Leer, etc.)
    // so they never depend on stale gBattleMoveDamage values from AI scoring.
    if (movePower == 0)
    {
        if (move == MOVE_SANDSTORM)
        {
            RumbleStartBattleTableAnim(B_ANIM_SANDSTORM_CONTINUES);
            return;
        }
        if (move == MOVE_HAIL)
        {
            RumbleStartBattleTableAnim(B_ANIM_HAIL_CONTINUES);
            return;
        }
        if (move == MOVE_RAIN_DANCE)
        {
            RumbleStartBattleTableAnim(B_ANIM_RAIN_CONTINUES);
            return;
        }
        if (attacker == target)
            return;

        if (sRumbleIsLowHp)
        {
            sRumbleTimer = 0;
            sRumblePower = RUMBLE_PWR_OFF;
            sRumbleIsLowHp = FALSE;
        }

        sAnimRumbleActive = TRUE;
        sAnimRumbleMode = ANIM_MODE_FLAT;
        sAnimRumblePower = RUMBLE_PWR_LIGHT;
        sAnimRumbleElapsed = 0;
        sAnimRumbleSafetyTimer = ANIM_RUMBLE_MAX_FRAMES;
        sAnimImpactSpikeTimer = 0;
        sAnimImpactSpikePower = RUMBLE_PWR_OFF;
        sPwmPhase = 0;
        return;
    }

    // Two-turn charging moves (e.g. SolarBeam turn 1, Fly/Dig turn 1) have power > 0 but damage == 0
    if (damage <= 0)
        return;

    mode = ClassifyMoveAnimMode(move);

    if (mode == ANIM_MODE_SCRIPTED)
    {
        // Scripted moves control exact hit/pause frames via animrumble commands
        motorPower = RUMBLE_PWR_OFF;
    }
    else if (critMultiplier > 1)
    {
        // Critical hits always rumble strong when attacking!
        mode = ANIM_MODE_FLAT;
        motorPower = RUMBLE_PWR_FULL;
    }
    else if (mode == ANIM_MODE_RAMP_LOW_MAX)
    {
        motorPower = RUMBLE_PWR_LIGHT;
    }
    else if (mode == ANIM_MODE_RAMP_MED_MAX)
    {
        motorPower = RUMBLE_PWR_HALF;
    }
    else if (movePower > 1)
    {
        u8 effect = gBattleMoves[move].effect;

        if (movePower > 80 || (flags & MOVE_RESULT_ONE_HIT_KO))
            motorPower = RUMBLE_PWR_FULL;
        else if (effect == EFFECT_MULTI_HIT || effect == EFFECT_DOUBLE_HIT
              || effect == EFFECT_TWINEEDLE || effect == EFFECT_TRIPLE_KICK)
            motorPower = RUMBLE_PWR_HALF;
        else if (movePower >= 45)
            motorPower = RUMBLE_PWR_HALF;
        else
            motorPower = RUMBLE_PWR_LIGHT;
    }
    else
    {
        // Fixed/variable-damage moves (power == 1: Seismic Toss, Dragon Rage, Counter, OHKO, etc.)
        if ((flags & MOVE_RESULT_ONE_HIT_KO) || (targetMaxHp > 0 && damage * 5 >= targetMaxHp * 3))
            motorPower = RUMBLE_PWR_FULL;
        else if (targetMaxHp > 0 && damage * 4 >= targetMaxHp)
            motorPower = RUMBLE_PWR_HALF;
        else
            motorPower = RUMBLE_PWR_LIGHT;
    }

    // Cancel any active yellow HP pulse immediately when an attack animation begins
    if (sRumbleIsLowHp)
    {
        sRumbleTimer = 0;
        sRumblePower = RUMBLE_PWR_OFF;
        sRumbleIsLowHp = FALSE;
    }

    sAnimRumbleActive = TRUE;
    sAnimRumbleMode = mode;
    sAnimRumblePower = motorPower;
    sAnimRumbleElapsed = 0;
    sAnimRumbleSafetyTimer = ANIM_RUMBLE_MAX_FRAMES;
    sAnimImpactSpikeTimer = 0;
    sAnimImpactSpikePower = RUMBLE_PWR_OFF;
    sPwmPhase = 0;
}

void RumbleStartStatusAnim(u8 statusAnimId, u8 battler)
{
    u8 mode;
    u8 power;

    if (!gMain.inBattle || GetBattlerSide(battler) != B_SIDE_PLAYER)
        return;

    switch (statusAnimId)
    {
    case B_ANIM_STATUS_PSN:
        mode = ANIM_MODE_POISON_PULSE;
        power = RUMBLE_PWR_HIGH;
        break;
    case B_ANIM_STATUS_BRN:
        mode = ANIM_MODE_BURN_CRACKLE;
        power = RUMBLE_PWR_HALF;
        break;
    case B_ANIM_STATUS_PRZ:
        mode = ANIM_MODE_PARALYZE_ZAP;
        power = RUMBLE_PWR_HIGH;
        break;
    case B_ANIM_STATUS_FRZ:
        mode = ANIM_MODE_FREEZE_SHIVER;
        power = RUMBLE_PWR_HALF;
        break;
    case B_ANIM_STATUS_SLP:
        mode = ANIM_MODE_SLEEP_BREATHE;
        power = RUMBLE_PWR_LIGHT;
        break;
    case B_ANIM_STATUS_CONFUSION:
        mode = ANIM_MODE_CONFUSE_DIZZY;
        power = RUMBLE_PWR_LIGHT;
        break;
    case B_ANIM_STATUS_INFATUATION:
        mode = ANIM_MODE_INFAT_HEART;
        power = RUMBLE_PWR_LIGHT;
        break;
    default:
        // Keep B_ANIM_STATUS_CURSED and other statuses silent
        return;
    }

    if (sRumbleIsLowHp)
    {
        sRumbleTimer = 0;
        sRumblePower = RUMBLE_PWR_OFF;
        sRumbleIsLowHp = FALSE;
    }

    sAnimRumbleActive = TRUE;
    sAnimRumbleMode = mode;
    sAnimRumblePower = power;
    sAnimRumbleElapsed = 0;
    sAnimRumbleSafetyTimer = ANIM_RUMBLE_MAX_FRAMES;
    sAnimImpactSpikeTimer = 0;
    sAnimImpactSpikePower = RUMBLE_PWR_OFF;
    sPwmPhase = 0;
}

void RumbleStartBattleTableAnim(u8 tableId)
{
    u8 mode;
    u8 power;

    if (!gMain.inBattle)
        return;

    switch (tableId)
    {
    case B_ANIM_SANDSTORM_CONTINUES:
        mode = ANIM_MODE_SANDSTORM;
        power = RUMBLE_PWR_LIGHT;
        break;
    case B_ANIM_HAIL_CONTINUES:
        mode = ANIM_MODE_HAIL_PELT;
        power = RUMBLE_PWR_HALF;
        break;
    case B_ANIM_RAIN_CONTINUES:
        mode = ANIM_MODE_RAIN_PATTER;
        power = RUMBLE_PWR_LIGHT;
        break;
    default:
        return;
    }

    if (sRumbleIsLowHp)
    {
        sRumbleTimer = 0;
        sRumblePower = RUMBLE_PWR_OFF;
        sRumbleIsLowHp = FALSE;
    }

    sAnimRumbleActive = TRUE;
    sAnimRumbleMode = mode;
    sAnimRumblePower = power;
    sAnimRumbleElapsed = 0;
    sAnimRumbleSafetyTimer = ANIM_RUMBLE_MAX_FRAMES;
    sAnimImpactSpikeTimer = 0;
    sAnimImpactSpikePower = RUMBLE_PWR_OFF;
    sPwmPhase = 0;
}

void RumbleSetAnimPower(u8 power)
{
    if (!sAnimRumbleActive)
        return;

    if (power > RUMBLE_PWR_FULL)
        power = RUMBLE_PWR_FULL;

    // On critical hits, elevate any active hitting beat to FULL strength (while keeping 0/OFF pauses silent!)
    if (power > RUMBLE_PWR_OFF && gCritMultiplier > 1)
        power = RUMBLE_PWR_FULL;

    sAnimRumbleMode = ANIM_MODE_SCRIPTED;
    sAnimRumblePower = power;
    sAnimImpactSpikeTimer = 0;
    sAnimImpactSpikePower = RUMBLE_PWR_OFF;
}

void RumbleAnimImpactSpike(u8 frames, u8 power)
{
    if (!sAnimRumbleActive || frames == 0)
        return;

    // Scripted moves explicitly choreograph their exact hit/pause windows
    if (sAnimRumbleMode == ANIM_MODE_SCRIPTED)
        return;

    if (power > sAnimImpactSpikePower || frames > sAnimImpactSpikeTimer)
    {
        sAnimImpactSpikeTimer = frames;
        sAnimImpactSpikePower = power;
    }
}

void RumbleStopMoveAnim(void)
{
    sAnimRumbleActive = FALSE;
    sAnimRumblePower = RUMBLE_PWR_OFF;
    sAnimRumbleElapsed = 0;
    sAnimRumbleSafetyTimer = 0;
    sAnimImpactSpikeTimer = 0;
    sAnimImpactSpikePower = RUMBLE_PWR_OFF;
}

void RumbleStartOhkoDrain(void)
{
    if (sRumbleIsLowHp)
    {
        sRumbleTimer = 0;
        sRumblePower = RUMBLE_PWR_OFF;
        sRumbleIsLowHp = FALSE;
    }

    sOhkoDrainActive = TRUE;
    sOhkoDrainGrace = 3; // allow controller exec flags to latch before monitoring completion
    sOhkoDrainSafetyTimer = OHKO_DRAIN_MAX_FRAMES;
}

void RumbleFrame(void)
{
    u8 activePower = RUMBLE_PWR_OFF;

    // Auto-clear battle state once battle ends
    if (!gMain.inBattle)
    {
        sBattlePlayerEntered = FALSE;
        sLowHpPulseTimer = 0;
        sOhkoDrainActive = FALSE;
    }

    // Monitor continuous OHKO HP-bar drain rumble (stays MAX until HP bar finishes draining)
    if (sOhkoDrainActive)
    {
        if (sOhkoDrainGrace > 0)
            sOhkoDrainGrace--;

        if (!gMain.inBattle || sOhkoDrainSafetyTimer == 0
         || (sOhkoDrainGrace == 0 && gBattleControllerExecFlags == 0))
        {
            sOhkoDrainActive = FALSE;
            sOhkoDrainSafetyTimer = 0;
        }
        else
        {
            sOhkoDrainSafetyTimer--;
            activePower = RUMBLE_PWR_FULL;
        }
    }

    // Monitor continuous move animation rumble (with scripted beats, ramp-up, & impact spikes)
    if (sAnimRumbleActive)
    {
        if (!gMain.inBattle || !gAnimScriptActive || sAnimRumbleSafetyTimer == 0)
        {
            sAnimRumbleActive = FALSE;
            sAnimRumblePower = RUMBLE_PWR_OFF;
            sAnimRumbleElapsed = 0;
            sAnimRumbleSafetyTimer = 0;
            sAnimImpactSpikeTimer = 0;
            sAnimImpactSpikePower = RUMBLE_PWR_OFF;
        }
        else
        {
            u8 animPwr = ComputeCurrentAnimPower();
            if (animPwr > activePower)
                activePower = animPwr;

            sAnimRumbleElapsed++;
            sAnimRumbleSafetyTimer--;
            if (sAnimImpactSpikeTimer > 0)
            {
                sAnimImpactSpikeTimer--;
                if (sAnimImpactSpikeTimer == 0)
                    sAnimImpactSpikePower = RUMBLE_PWR_OFF;
            }
        }
    }

    // Advance timed one-shot rumble
    if (sRumbleTimer > 0)
    {
        if (sRumblePower > activePower)
            activePower = sRumblePower;
        sRumbleTimer--;
        if (sRumbleTimer == 0)
        {
            sRumblePower = RUMBLE_PWR_OFF;
            sRumbleIsLowHp = FALSE;
        }
    }

    // Pokemon Center healing chime sync (overworld)
    if (activePower == RUMBLE_PWR_OFF)
    {
        u8 healPwr = GetHealChimePower();
        if (healPwr > activePower)
            activePower = healPwr;
    }

    // Red HP beep-locked rumble (battle: only when no move animation / OHKO / event is active)
    if (activePower == RUMBLE_PWR_OFF && !sAnimRumbleActive && IsLowHpBeepPlayingNow())
    {
        activePower = RUMBLE_PWR_FULL;
    }

    if (activePower != RUMBLE_PWR_OFF)
    {
        gRumbleGpioBit = ComputePwmBit(activePower, sPwmPhase);
        sPwmPhase++;
        RumbleWriteHardware();
    }
    else
    {
        gRumbleGpioBit = 0;
        sPwmPhase = 0;
        RumbleWriteHardware();
    }
}

void RumbleOnAttack(u16 move, s32 damage, u16 targetMaxHp, u16 flags, u8 critMultiplier)
{
    s32 duration;
    u8 motorPower = RUMBLE_PWR_FULL;
    u8 power = gBattleMoves[move].power;

    if (power > 1)
    {
        if (power > 80)
        {
            duration = 14;
            motorPower = RUMBLE_PWR_FULL;
        }
        else if (power >= 45)
        {
            duration = 9;
            motorPower = RUMBLE_PWR_HALF;
        }
        else
        {
            duration = 5;
            motorPower = RUMBLE_PWR_LIGHT;
        }

        if ((flags & MOVE_RESULT_ONE_HIT_KO) || (targetMaxHp > 0 && damage * 5 >= targetMaxHp * 4))
        {
            duration += 4;
            motorPower = RUMBLE_PWR_FULL;
        }
    }
    else
    {
        if ((flags & MOVE_RESULT_ONE_HIT_KO) || (targetMaxHp > 0 && damage * 5 >= targetMaxHp * 3))
        {
            duration = 14;
            motorPower = RUMBLE_PWR_FULL;
        }
        else if (targetMaxHp > 0 && damage * 4 >= targetMaxHp)
        {
            duration = 9;
            motorPower = RUMBLE_PWR_HALF;
        }
        else
        {
            duration = 5;
            motorPower = RUMBLE_PWR_LIGHT;
        }
    }

    if (critMultiplier > 1)
    {
        duration += 6;
        motorPower = RUMBLE_PWR_FULL;
    }
    if (flags & MOVE_RESULT_SUPER_EFFECTIVE)
    {
        duration += 4;
        motorPower = RUMBLE_PWR_FULL;
    }
    else if (flags & MOVE_RESULT_NOT_VERY_EFFECTIVE)
    {
        duration -= 2;
    }

    if (duration < 3)
        duration = 3;
    else if (duration > 24)
        duration = 24;

    RumbleStartPower((u8)duration, motorPower);
}

void RumbleOnSelfDamage(s32 damage, u16 maxHp)
{
    if (damage <= 0)
        return;

    if (maxHp > 0 && damage * 2 >= maxHp)          // >= 50% HP lost
        RumbleStartPower(16, RUMBLE_PWR_FULL);
    else if (maxHp > 0 && damage * 4 >= maxHp)     // 25% - 49% HP lost
        RumbleStartPower(11, RUMBLE_PWR_FULL);
    else if (maxHp > 0 && damage * 8 >= maxHp)     // 12.5% - 24% HP lost
        RumbleStartPower(8, RUMBLE_PWR_HALF);
    else                                           // < 12.5% HP lost
        RumbleStartPower(6, RUMBLE_PWR_HALF);
}

void RumblePulseLowHP(void)
{
    bool8 hasYellow = FALSE;
    bool8 hasRed = FALSE;
    s32 i;

    // Wait until battle is active AND player's Pokemon has actually left its Poke Ball
    if (!gMain.inBattle || gBattleOutcome != 0 || gBattlersCount == 0 || !sBattlePlayerEntered)
    {
        sLowHpPulseTimer = 0;
        return;
    }

    // If Red HP beep sound is playing, RumbleFrame() handles it directly in lockstep with audio
    if (IsLowHpSongActive())
    {
        sLowHpPulseTimer = 0;
        return;
    }

    // While an attack animation, OHKO drain, or non-HP gameplay rumble is running,
    // pause yellow HP pulsing and wait cleanly until after the attack rumble finishes.
    if (sAnimRumbleActive || sOhkoDrainActive || (sRumbleTimer > 0 && !sRumbleIsLowHp))
    {
        sLowHpPulseTimer = 36;
        return;
    }

    // Strictly check ONLY player's active battlers, matching the exact HP bar color
    for (i = 0; i < gBattlersCount; i++)
    {
        u16 hp, maxHP;
        u8 barLevel;

        if (GetBattlerSide(i) != B_SIDE_PLAYER)
            continue;
        if (gAbsentBattlerFlags & (1 << i))
            continue;

        hp = gBattleMons[i].hp;
        maxHP = gBattleMons[i].maxHP;

        if (hp == 0 || maxHP == 0)
            continue;

        barLevel = GetHPBarLevel(hp, maxHP);
        if (barLevel == HP_BAR_RED)
            hasRed = TRUE;
        else if (barLevel == HP_BAR_YELLOW)
            hasYellow = TRUE;
    }

    // Yellow HP bar pulsing (Red HP is already handled by IsLowHpBeepPlayingNow in RumbleFrame)
    if (hasYellow && !hasRed)
    {
        if (sLowHpPulseTimer == 0)
        {
            if (sRumbleTimer == 0)
            {
                // 14 frames ON at 50% half strength + 42 frames pause (56-frame loop)
                RumbleStartInternal(14, RUMBLE_PWR_HALF, TRUE);
                sLowHpPulseTimer = 56;
            }
        }
        else
        {
            sLowHpPulseTimer--;
        }
    }
    else
    {
        sLowHpPulseTimer = 0;
    }
}

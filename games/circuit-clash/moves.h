#ifndef CIRCUIT_MOVES_H
#define CIRCUIT_MOVES_H
/* Input slots are shared rules. Each character supplies the move in each slot:
   availability, drawings, contact properties and explicit outcome responses.
   No character identity or move-specific behaviour belongs in the simulation. */
enum move_slot { MOVE_PUNCH, MOVE_KICK, MOVE_CROUCH_PUNCH, MOVE_CROUCH_KICK,
                 MOVE_AIR_PUNCH, MOVE_AIR_KICK, MOVE_COUNT };
enum move_outcome { OUTCOME_NONE, OUTCOME_HIT, OUTCOME_BLOCK, OUTCOME_MISS, OUTCOME_INTERRUPTED };
struct move_response { int self_damage,rebound,stagger,landing,extra_recovery; };
struct attack_tuning {
    int startup,active,recovery,damage,reach,bottom,top,hitstun,blockstun,knockback,followthrough,hitstop,blockstop,recoil;
    int enabled,startup_frame,strike_frame,recovery_frame;
    struct move_response hit_response,block_response,miss_response;
};
#define CC_MOVE(prefix) ((struct attack_tuning){ \
    .startup=c->prefix##_startup_ticks,.active=c->prefix##_active_ticks,.recovery=c->prefix##_recovery_ticks, \
    .damage=c->prefix##_damage,.reach=c->prefix##_reach_px,.bottom=c->prefix##_bottom_px,.top=c->prefix##_top_px, \
    .hitstun=c->prefix##_hitstun_ticks,.blockstun=c->prefix##_blockstun_ticks,.knockback=c->prefix##_knockback_px, \
    .followthrough=c->prefix##_followthrough_ticks,.hitstop=c->prefix##_hitstop_ticks, \
    .blockstop=c->prefix##_blockstop_ticks,.recoil=c->prefix##_recoil_ticks,.enabled=c->prefix##_enabled, \
    .startup_frame=c->prefix##_startup_frame,.strike_frame=c->prefix##_strike_frame,.recovery_frame=c->prefix##_recovery_frame, \
    .hit_response={.landing=c->prefix##_hit_landing_ticks}, \
    .block_response={.self_damage=c->prefix##_block_self_damage,.rebound=c->prefix##_block_rebound_px, \
        .stagger=c->prefix##_block_stagger_ticks,.landing=c->prefix##_block_landing_ticks}, \
    .miss_response={.landing=c->prefix##_miss_landing_ticks,.extra_recovery=c->prefix##_miss_extra_recovery_ticks}})
static struct attack_tuning character_move(const struct character_tuning *c,int slot)
{
    switch(slot) {
    case MOVE_KICK:return CC_MOVE(kick);
    case MOVE_CROUCH_PUNCH:return CC_MOVE(crouch_punch);
    case MOVE_CROUCH_KICK:return CC_MOVE(crouch_kick);
    case MOVE_AIR_PUNCH:return CC_MOVE(air_punch);
    case MOVE_AIR_KICK:return CC_MOVE(air_kick);
    default:return CC_MOVE(punch);
    }
}
#undef CC_MOVE
#endif

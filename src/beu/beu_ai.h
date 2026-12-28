#ifndef MUGEN_BEU_AI_H
#define MUGEN_BEU_AI_H
/*
 * Beat 'em up mode: the enemy brain. It only decides which keys the enemy holds this tick; the engine turns that into the same
 * key presses a player would make, so the character's own .cmd and states do the rest (the author decides what a punch is).
 *
 *   approach the nearest hero -> in range: ask for an attack token -> attack -> back off a little -> approach again
 *   without a token it keeps a bit further away and strafes in depth
 *
 * Only N enemies attack at once (attack tokens); the others circle. Pure C, integers only, deterministic: it draws its
 * randomness from a generator that lives in the pool, and everything it remembers is in BeuAiBrain (plain integers,
 * ready to be saved by the rollback code later).
 */

#define BEU_TOKEN_MAX 4
#define BEU_AI_MAX_HEROES 4

/* Keys the brain asks for. Directions are absolute (screen): right is +x, up walks away from the camera (-z). */
enum { BEU_K_RIGHT = 1, BEU_K_LEFT = 2, BEU_K_UP = 4, BEU_K_DOWN = 8, BEU_K_ATTACK = 16, BEU_K_GRAB = 32 };

enum { BEU_AI_APPROACH = 0, BEU_AI_CIRCLE, BEU_AI_ATTACK, BEU_AI_RECOVER };

typedef struct BeuAiBrain {
    int mode;
    int timer;                      /* ticks in the current mode */
    int cooldown;                   /* ticks before it may attack again */
    int target;                     /* index of the hero it follows */
    int retarget;                   /* ticks until it looks for the nearest hero again */
    int strafe_dir;                 /* -1, 0, +1 in z */
    int strafe_left;                /* ticks left on the current strafe decision */
    int has_token;
    int grab;                       /* the attack being made is a grab */
} BeuAiBrain;

typedef struct BeuTokens {
    int max;                        /* 0..BEU_TOKEN_MAX attackers at once */
    int holder[BEU_TOKEN_MAX];      /* slot that holds each token, -1 free */
} BeuTokens;

typedef struct BeuAiView {
    int x, z;                       /* the enemy */
    int can_act;                    /* idle and in control (not hit, not mid-attack) */
    int hero_count;
    int hx[BEU_AI_MAX_HEROES], hz[BEU_AI_MAX_HEROES];
    int range_x, range_z;           /* attack range */
    int aggression;                 /* 0..100 */
    int uses_token;
    int grab_chance;                /* 0..100: percent of attacks that are grabs (0 = never) */
} BeuAiView;

typedef struct BeuAiOut {
    unsigned keys;                  /* BEU_K_* held this tick */
} BeuAiOut;

void BeuTokens_Init(BeuTokens *t, int max);
int BeuTokens_Take(BeuTokens *t, int slot);         /* 1 when `slot` holds a token afterwards */
void BeuTokens_Release(BeuTokens *t, int slot);
int BeuTokens_Held(const BeuTokens *t, int slot);

void BeuAi_Init(BeuAiBrain *b);
/* `rng` is the pool's generator state. `slot` identifies the enemy for the tokens. */
void BeuAi_Think(BeuAiBrain *b, BeuTokens *tokens, int slot, const BeuAiView *v, unsigned *rng, BeuAiOut *out);
/* The brain is dropped (the enemy died or left): gives its token back. */
void BeuAi_Drop(BeuAiBrain *b, BeuTokens *tokens, int slot);

/* Deterministic generator shared by the AI and the pool: returns 0..n-1. */
int BeuRand(unsigned *state, int n);

#endif

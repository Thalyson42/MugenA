#ifndef MUGEN_BEU_STATE_H
#define MUGEN_BEU_STATE_H
/*
 * Beat 'em up mode: the mode's simulation state as one block of bytes for the rollback code (online_state.c).
 *
 * The block holds what lives in this mode's own variables and not in GameVars or the Player slots: the director, the enemy
 * pool with its AI brains and attack tokens, the items, props and weapons lying in the level, what each hero holds, and the
 * run counters. Enemies and items are Player slots, so their bodies travel with the normal snapshot.
 *
 * Beu_State_Register() installs the hooks in online_state.c; Beu_Run_Start calls it.
 */
#include <stddef.h>
#include <stdint.h>

/* Upper bound of Beu_State_Save, fixed for a build. */
size_t Beu_State_Size(void);
/* 0 ok, -1 buffer too small. */
int Beu_State_Save(void *buf, size_t cap, size_t *written);
/* 0 ok, -1 corrupt, truncated, out of range or of another layout. apply = 0 checks and changes nothing. */
int Beu_State_Load(const void *buf, size_t len, int apply);
/* Hash of the same fields, identical on every device when the simulations agree. */
uint32_t Beu_State_Hash(void);
void Beu_State_Register(void);

#endif

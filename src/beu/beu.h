#ifndef MUGEN_BEU_H
#define MUGEN_BEU_H
/*
 * Beat 'em up mode (docs/beatemup/PLAN.md): the mode switch. Every hook this mode adds to the engine is guarded by
 * Beu_IsActive(), so the other game modes behave exactly as before. The flag lives here and not in GameVars, whose layout
 * mirrors the original executable.
 */
int Beu_IsActive(void);
void Beu_SetActive(int active);

#endif

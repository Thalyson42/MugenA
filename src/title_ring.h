#ifndef MUGEN_TITLE_RING_H
#define MUGEN_TITLE_RING_H

struct TitleState;
typedef struct TitleRing TitleRing;

extern int g_titleRingEnabled;      /* [Title Ring] enabled of the active motif (D-077) */
extern char g_titleRingSpr[0x200];  /* [Title Ring] spr */

TitleRing *TitleRing_Create(const struct TitleState *title);
void TitleRing_Free(TitleRing *ring);
void TitleRing_Move(TitleRing *ring, int direction);
void TitleRing_Tick(TitleRing *ring);
void TitleRing_Draw(TitleRing *ring, const struct TitleState *title);

#endif

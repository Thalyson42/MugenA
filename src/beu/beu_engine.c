#include "mugen.h"
#include "beu.h"
#include "beu_engine.h"

static BeuDepthCfg s_cfg;
static int s_cfg_init;

static void Init(void)
{
    if (!s_cfg_init) {
        BeuDepth_Default(&s_cfg);
        s_cfg_init = 1;
    }
}

const BeuDepthCfg *Beu_Depth(void)
{
    Init();
    return &s_cfg;
}

void Beu_SetDepth(const BeuDepthCfg *c)
{
    s_cfg = *c;
    s_cfg_init = 1;
}

void Beu_LoadStageDepth(const Stage *st)
{
    Stream *s;
    long size;
    char *text;
    BeuDiag *diag;
    int i;

    Init();
    BeuDepth_Default(&s_cfg);
    if (!Beu_IsActive() || st == NULL || st->path[0] == '\0' || st->unit == 0.0) return;
    s = Stream_OpenFile(st->path, "rb");
    if (s == NULL) return;
    Stream_Seek(s, 0, SEEK_END);
    size = Stream_Tell(s);
    Stream_Seek(s, 0, SEEK_SET);
    if (size <= 0 || size > 4L * 1024 * 1024) {
        Stream_Close(s);
        return;
    }
    text = (char *)malloc((size_t)size + 1);
    diag = (BeuDiag *)calloc(1, sizeof *diag);
    if (text == NULL || diag == NULL) {
        free(text);
        free(diag);
        Stream_Close(s);
        return;
    }
    size = (long)Stream_Read(text, 1, (size_t)size, s);
    Stream_Close(s);
    BeuDepth_Parse(&s_cfg, text, (size_t)size, st->path, g_gameCoord[0] / st->unit, diag);
    for (i = 0; i < diag->count; ++i) {
        char line[BEU_DIAG_FILE + BEU_DIAG_TEXT + 32];
        BeuDiag_Format(&diag->item[i], line, sizeof line);
        Log_Printf("BeatEmUp: %s\n", line);
    }
    if (s_cfg.declared)
        Log_Printf("BeatEmUp: belt z %.1f..%.1f, zscale %.2f, %d walk region(s)\n", s_cfg.zmin, s_cfg.zmax, s_cfg.zscale, s_cfg.walk_count);
    free(text);
    free(diag);
}

void Beu_ClampZ(Player *p)
{
    if (!Beu_IsActive()) return;
    p->pos.z = BeuDepth_ClampZ(Beu_Depth(), p->pos.x, p->pos.z);
}

void Beu_FrictionZ(Player *p)
{
    double vz;
    float limit;
    if (!Beu_IsActive()) return;
    if (p->physics == 1) vz = p->consts.stand_friction * p->vel.z;
    else if (p->physics == 2) vz = p->consts.crouch_friction * p->vel.z;
    else return;
    limit = (float)((double)Ftol(g_gameCoord[0]) / 320.0);
    p->vel.z = (p->physics == 1 && limit > fabs(vz)) ? 0.0 : vz;
}

double Beu_ScreenYAt(double z)
{
    if (!Beu_IsActive()) return 0.0;
    return BeuDepth_ScreenY(Beu_Depth(), z);
}

double Beu_ScaleAt(double z)
{
    if (!Beu_IsActive()) return 1.0;
    return BeuDepth_Scale(Beu_Depth(), z);
}

double Beu_ScreenYOf(const Player *p)
{
    return Beu_ScreenYAt(p->pos.z);
}

double Beu_ScaleOf(const Player *p)
{
    return Beu_ScaleAt(p->pos.z);
}

void Beu_AttackZWidth(const Player *att, double *front, double *back)
{
    double r = att->data != NULL && att->data->localcoord[0] != 0 ? g_gameCoord[0] / att->data->localcoord[0] : 1.0;
    *front = att->consts.attack_z_width[0] * r;
    *back = att->consts.attack_z_width[1] * r;
}

int Beu_HitZAt(const Player *att, double tz)
{
    double f, b;
    if (!Beu_IsActive()) return 1;
    Beu_AttackZWidth(att, &f, &b);
    return BeuDepth_InAttackRange(att->pos.z, f, b, tz);
}

int Beu_HitZOk(const Player *att, const Player *tgt)
{
    return Beu_HitZAt(att, tgt->pos.z);
}

int Beu_ProjZOk(const Player *owner, double pz, const Player *tgt)
{
    double f, b;
    if (!Beu_IsActive()) return 1;
    Beu_AttackZWidth(owner, &f, &b);
    return BeuDepth_InAttackRange(pz, f, b, tgt->pos.z);
}

int Beu_PushZOk(const Player *a, const Player *b)
{
    double d = Beu_Depth()->body_depth;
    if (!Beu_IsActive()) return 1;
    return BeuDepth_BodiesOverlap(a->pos.z, b->pos.z, d, d);
}

int Beu_ThrowZOk(const Player *att, const Player *tgt)
{
    if (!Beu_IsActive()) return 1;
    return Beu_HitZOk(att, tgt) && Beu_PushZOk(att, tgt);   /* a grab needs the bodies in the same lane */
}

int Beu_ProjProjZOk(double za, double zb)
{
    double d = Beu_Depth()->body_depth;
    if (!Beu_IsActive()) return 1;
    return BeuDepth_BodiesOverlap(za, zb, d, d);
}

void Beu_PlaceStartZ(void)
{
    GameVars *g = g_game;
    int i;
    if (!Beu_IsActive()) return;
    for (i = 1; i <= 4; i++) {
        Player *p = g->players[i];
        /* the native [PlayerInfo] p<n>startz, in stage units */
        double z = (double)g->stage.startz[i - 1] * (g_gameCoord[0] / g->stage.unit);
        if (p != NULL) p->pos.z = BeuDepth_ClampZ(Beu_Depth(), p->pos.x, z);
    }
}

int Beu_DrawOrder(int *idx, int max)
{
    GameVars *g = g_game;
    double z[MUGEN_PLAYERS_ARRAY];
    int map[MUGEN_PLAYERS_ARRAY], order[MUGEN_PLAYERS_ARRAY];
    int i, n = 0, k;
    for (i = g->players_first; i <= g->players_last && n < MUGEN_PLAYERS_ARRAY; i++) {
        Player *p = g->players[i];
        map[n] = i;
        z[n] = p != NULL ? p->pos.z : 0.0;
        n++;
    }
    BeuDepth_Order(z, n, order);
    for (k = 0; k < n && k < max; k++) idx[k] = map[order[k]];
    return k;
}

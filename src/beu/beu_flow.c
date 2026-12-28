#include "beu_flow.h"
#include <string.h>

#define MAX_LIVES 99

void BeuCampaign_Init(BeuCampaign *c, const BeuPackRules *rules, int level_count)
{
    memset(c, 0, sizeof *c);
    c->level_count = level_count < 1 ? 1 : level_count;
    c->lives_start = c->lives = rules->lives < 1 ? 1 : rules->lives;
    c->continues_start = c->continues = rules->continues < 0 ? 0 : rules->continues;
    c->last_action = BEU_FA_NONE;
}

static int Done(BeuCampaign *c, int action)
{
    c->last_action = action;
    return action;
}

static void AddLives(BeuCampaign *c, int extra)
{
    if (extra > 0) c->lives += extra;
    if (c->lives > MAX_LIVES) c->lives = MAX_LIVES;
}

int BeuCampaign_Event(BeuCampaign *c, int event, int arg, int extra)
{
    switch (event) {
    case BEU_EV_START:
        c->level = 0;
        return Done(c, BEU_FA_PLAY);
    case BEU_EV_LEVEL_WON:
        c->score += arg > 0 ? arg : 0;
        AddLives(c, extra);
        c->cleared++;
        return Done(c, c->level + 1 < c->level_count ? BEU_FA_LEVEL_CLEAR : BEU_FA_CAMPAIGN_END);
    case BEU_EV_HEROES_DOWN:
        (void)arg;                  /* the points of a lost attempt are lost with it */
        AddLives(c, extra);
        c->lives--;
        if (c->lives > 0) return Done(c, BEU_FA_PLAY);                  /* the level starts again */
        if (c->continues > 0) return Done(c, BEU_FA_ASK_CONTINUE);
        return Done(c, BEU_FA_GAME_OVER);
    case BEU_EV_CONTINUE_YES:
        if (c->last_action != BEU_FA_ASK_CONTINUE || c->continues <= 0) return Done(c, BEU_FA_GAME_OVER);
        c->continues--;
        c->continues_used++;
        c->lives = c->lives_start;
        return Done(c, BEU_FA_PLAY);
    case BEU_EV_CONTINUE_NO:
        return Done(c, BEU_FA_GAME_OVER);
    case BEU_EV_SCREEN_DONE:
        if (c->last_action == BEU_FA_LEVEL_CLEAR) {
            c->level++;
            return Done(c, BEU_FA_PLAY);
        }
        return Done(c, BEU_FA_EXIT);
    case BEU_EV_ABORT:
    default:
        return Done(c, BEU_FA_EXIT);
    }
}

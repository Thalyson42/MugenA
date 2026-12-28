/* Host tests of src/beu/beu_flow.c: lives, continues, level order, game over. */
#include "beu_flow.h"
#include <stdio.h>

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); g_fail++; } } while (0)

static BeuPackRules Rules(int lives, int continues)
{
    BeuPackRules r = { lives, continues, 0, 1, 8, 100 };
    return r;
}

static void TestWin(void)
{
    BeuCampaign c; BeuPackRules r = Rules(3, 1);
    BeuCampaign_Init(&c, &r, 2);
    CHECK(BeuCampaign_Event(&c, BEU_EV_START, 0, 0) == BEU_FA_PLAY && c.level == 0);
    CHECK(BeuCampaign_Event(&c, BEU_EV_LEVEL_WON, 700, 1) == BEU_FA_LEVEL_CLEAR);
    CHECK(c.score == 700 && c.lives == 4 && c.cleared == 1);
    CHECK(BeuCampaign_Event(&c, BEU_EV_SCREEN_DONE, 0, 0) == BEU_FA_PLAY && c.level == 1);
    CHECK(BeuCampaign_Event(&c, BEU_EV_LEVEL_WON, 300, 0) == BEU_FA_CAMPAIGN_END && c.score == 1000 && c.cleared == 2);
    CHECK(BeuCampaign_Event(&c, BEU_EV_SCREEN_DONE, 0, 0) == BEU_FA_EXIT);
}

static void TestLose(void)
{
    BeuCampaign c; BeuPackRules r = Rules(2, 1);
    BeuCampaign_Init(&c, &r, 3);
    BeuCampaign_Event(&c, BEU_EV_START, 0, 0);
    BeuCampaign_Event(&c, BEU_EV_LEVEL_WON, 100, 0);
    BeuCampaign_Event(&c, BEU_EV_SCREEN_DONE, 0, 0);
    CHECK(c.level == 1 && c.score == 100);
    CHECK(BeuCampaign_Event(&c, BEU_EV_HEROES_DOWN, 50, 0) == BEU_FA_PLAY && c.lives == 1 && c.level == 1 && c.score == 100);   /* retry, points lost */
    CHECK(BeuCampaign_Event(&c, BEU_EV_HEROES_DOWN, 0, 0) == BEU_FA_ASK_CONTINUE && c.lives == 0);
    CHECK(BeuCampaign_Event(&c, BEU_EV_CONTINUE_YES, 0, 0) == BEU_FA_PLAY && c.lives == 2 && c.continues == 0 && c.continues_used == 1 && c.level == 1);
    BeuCampaign_Event(&c, BEU_EV_HEROES_DOWN, 0, 0);
    CHECK(BeuCampaign_Event(&c, BEU_EV_HEROES_DOWN, 0, 0) == BEU_FA_GAME_OVER);          /* no continue left */
    CHECK(BeuCampaign_Event(&c, BEU_EV_SCREEN_DONE, 0, 0) == BEU_FA_EXIT);
}

static void TestOthers(void)
{
    BeuCampaign c; BeuPackRules r = Rules(1, 2);
    BeuCampaign_Init(&c, &r, 1);
    BeuCampaign_Event(&c, BEU_EV_START, 0, 0);
    CHECK(BeuCampaign_Event(&c, BEU_EV_HEROES_DOWN, 0, 2) == BEU_FA_PLAY && c.lives == 2);       /* extra lives picked up count first */
    BeuCampaign_Event(&c, BEU_EV_HEROES_DOWN, 0, 0);
    CHECK(BeuCampaign_Event(&c, BEU_EV_HEROES_DOWN, 0, 0) == BEU_FA_ASK_CONTINUE);
    CHECK(BeuCampaign_Event(&c, BEU_EV_CONTINUE_NO, 0, 0) == BEU_FA_GAME_OVER);
    CHECK(BeuCampaign_Event(&c, BEU_EV_CONTINUE_YES, 0, 0) == BEU_FA_GAME_OVER);                 /* an answer out of place does nothing good */
    BeuCampaign_Init(&c, &r, 1);
    BeuCampaign_Event(&c, BEU_EV_START, 0, 0);
    CHECK(BeuCampaign_Event(&c, BEU_EV_ABORT, 0, 0) == BEU_FA_EXIT);
    BeuCampaign_Init(&c, &r, 0);
    CHECK(c.level_count == 1);
    BeuCampaign_Event(&c, BEU_EV_START, 0, 0);
    BeuCampaign_Event(&c, BEU_EV_LEVEL_WON, -5, 500);
    CHECK(c.score == 0 && c.lives == 99);                                                         /* capped */
}

int main(void)
{
    TestWin();
    TestLose();
    TestOthers();
    if (g_fail) { printf("%d check(s) failed\n", g_fail); return 1; }
    printf("flow_tests: ok\n");
    return 0;
}

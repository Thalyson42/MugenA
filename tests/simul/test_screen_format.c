/* Real stage activation, world projection and motif target restoration. */
#include "mugen.h"
#include <stdlib.h>
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

static GameVars game;
GameVars *g_game = &game;
double g_gameCoord[4], g_glNear, g_glFar, g_glZScale;
int g_androidWideWidth, g_glProjection, g_renderTargetSprite;
SpriteSet *g_renderTarget;
static SpriteSet buffer;
static Renderer renderer;
const Renderer *g_renderer = &renderer;
static void clear(unsigned int color) {}
GfxClearFn g_gfxClear = clear;
void Log_Printf(const char *fmt, ...) {}
void Error_Printf(const char *fmt, ...) { abort(); }
void Bgm_Stop(void) {}
int Bgm_Load(const BgmInfo *info) { abort(); }
int SpriteSet_Free(SpriteSet *set) { return 1; }
SpriteSet *Screen_Create(int depth, int w, int h) { return &buffer; }
int Gfx_SetRenderTarget(SpriteSet *target, int index) { g_renderTarget = target; return 1; }

int main(void)
{
    Stage *stage = &game.stage;
    game.motif_coord[0] = 1280;
    stage->loaded = 1;
    stage->unit = 320;
    stage->height = 240;
    stage->zoffset = 190;
    stage->startzoom = stage->zoomout = 1;
    game.camera_zoom = game.stage_scale = 1;
    const int heights[] = {540, 720, 900};
    for (int i = 0; i < 3; i++) {
        int h = heights[i], base = h * 16 / 9, wide = h * 20 / 9;
        game.game_height = h;
        game.game_width = base;
        g_androidWideWidth = wide;
        stage->boundleft = -150;
        stage->boundright = 150;
        CHECK(Stage_Activate(stage));
        CHECK(game.game_coord[0] == wide && game.game_coord[1] == h);
        Coord world;
        Coord_ScreenToGame(&world, wide / 2 + 64, 0, 0, 1, 0, 0);
        CHECK(world.x == 64 && g_gameCoord[0] == base);
        CHECK(game.stage_zoffset == (int)(base * 190.0 / 320));
        Camera_Set(10000, 0);
        CHECK(game.screen_right == base * 150.0 / 320 + base / 2.0);
        CHECK(game.screen_right - game.screen_left == wide);
        Camera_Set(0, 0);
        stage->boundleft = stage->boundright = 0;
        CHECK(Stage_Activate(stage));
        CHECK(game.game_coord[0] == base);

        stage->boundright = 10;
        CHECK(Stage_Activate(stage));
        CHECK(game.game_coord[0] == (int)(base + 10.0 * base / 320));
        Gfx_SetCoordSpace(1280, 720, 0);
        CHECK(game.game_coord[0] == base && g_gameCoord[0] == base);
        game.stage_fit = 1;
        stage->boundright = 300;
        CHECK(Stage_Activate(stage));
        CHECK(g_gameCoord[0] == h * 4 / 3 && game.game_coord[0] == wide);
        game.stage_fit = 0;
        g_androidWideWidth = 0;
        CHECK(Stage_Activate(stage));
        CHECK(game.game_coord[0] == base && game.game_coord[1] == h);
    }
    return 0;
}

/* Real stage activation, world projection and motif target restoration. */
#include "mugen.h"
#include "screen_format.h"
#include <stdlib.h>
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

static GameVars game;
Stage3D g_stage3d;
GameVars *g_game = &game;
double g_gameCoord[4], g_glNear, g_glFar, g_glZScale;
int g_onlineQuickVs, g_androidAdaptScreen = FORMAT_DEVICE;
int g_androidWideWidth, g_glProjection, g_renderTargetSprite;
int g_videoWidth = 2400, g_videoHeight = 1080;
static int wide_menu, reject_target;
SpriteSet *g_renderTarget;
static SpriteSet buffer;
static int target_width, target_height;
static Renderer renderer;
const Renderer *g_renderer = &renderer;
static void clear(unsigned int color) {}
GfxClearFn g_gfxClear = clear;
void Log_Printf(const char *fmt, ...) {}
void Error_Printf(const char *fmt, ...) { CHECK(reject_target); }
int MotifUI_WideMenu(void) { return wide_menu && g_androidWideWidth > 0; }
void Bgm_Stop(void) {}
DrawParams *Player_UpdateDrawParams(Player *p, int bound) { return NULL; }
float Math_Approach(float a, float b, float step, float t, float snap) { abort(); }
int Bgm_Load(const BgmInfo *info) { abort(); }
int SpriteSet_Free(SpriteSet *set) { return 1; }
SpriteSet *Screen_Create(int depth, int w, int h)
{
    if (reject_target) return NULL;
    target_width = w;
    target_height = h;
    return &buffer;
}
int Gfx_SetRenderTarget(SpriteSet *target, int index) { g_renderTarget = target; return 1; }

int main(void)
{
    Sprite art = {.w=320, .h=240};
    DrawParams frame = {.scale_x=3, .scale_y=3, .scale2_x=1, .scale2_y=1,
                        .width_ratio=1, .top_stretch=1, .bottom_stretch=1};
    DrawParams draw = frame;
    CHECK(Screen_CoverBackdrop(&draw, &frame, &art, 1600, 720));
    CHECK(draw.x == 0 && draw.y == -240 && draw.scale_x == 5 && draw.scale_y == 5);
    CHECK(frame.scale_x == 3 && frame.y == 0);
    art.h = 120;
    CHECK(!Screen_CoverBackdrop(&draw, &frame, &art, 1600, 720));
    art.h = 240;
    frame.angle = 45;
    CHECK(!Screen_CoverBackdrop(&draw, &frame, &art, 1600, 720));
    Stage *stage = &game.stage;
    game.motif_coord[0] = 1280;
    stage->loaded = 1;
    stage->unit = 320;
    stage->height = 240;
    stage->zoffset = 190;
    stage->startzoom = stage->zoomout = 1;
    game.camera_zoom = game.stage_scale = 1;
    const int heights[] = {540, 720, 900, 1080};
    for (unsigned i = 0; i < sizeof(heights) / sizeof(heights[0]); ++i) {
        int h = heights[i], base = h * 16 / 9, wide = h * 20 / 9;
        game.game_height = h;
        game.game_width = base;
        g_androidWideWidth = wide;
        stage->boundleft = -150;
        stage->boundright = 150;
        CHECK(Stage_Activate(stage));
        CHECK(game.game_coord[0] == wide && game.game_coord[1] == h);
        CHECK(target_width == wide && target_height == h);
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
        g_androidAdaptScreen = FORMAT_SMART;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == base);
        BgElem layer = {.enabled=1, .visible=1, .tile_x=1, .width=320, .scalestart_x=1, .scalestart_y=1};
        KeyedArraySlot slot = {.used=1};
        KeyedArray layers = {.capacity=1, .slots=&slot, .data=(unsigned char *)&layer, .elem_size=sizeof(layer)};
        Bg bg = {.elems=&layers};
        stage->xscale = stage->yscale = 1;
        stage->bg = &bg;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == wide);
        layer.window = 1;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == base);
        /* A finite layer must cover the entire camera travel, even when
         * the stage bounds alone permit a much wider viewport. */
        Sprite backing = {.x=180, .w=360};
        KeyedArray images = {.capacity=1, .slots=&slot, .data=(unsigned char *)&backing, .elem_size=sizeof(backing)};
        SpriteSet set = {.sprites=&images};
        bg.sprites = &set;
        layer.window = layer.tile_x = 0;
        layer.width = backing.w;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == base * 360 / 320);
        layer.delta_x = 1;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == base);
        /* A static masked city backdrop can supply the new margins,
         * even with a controller for a separate decoration. */
        BgCtrl ctrl = {.ids={1,-1}};
        bg.ctrls = &ctrl;
        bg.ctrl_count = 1;
        layer.mask = 1;
        layer.trans = -1;
        layer.id = 0;
        backing.w = 390;
        backing.h = 331;
        backing.mostly_opaque = 1;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == base * 390 / 320);
        CHECK(bg.smartfit_backdrop == &layer);
        /* With a floor spanning both original camera edges, the skyline
         * can be continued behind the real extra scenery. */
        BgElem pair[] = {layer, {.enabled=1, .visible=1, .mask=1, .sprite=1,
            .scalestart_x=1, .scalestart_y=1, .delta_x=-1, .delta_y=-1, .start_x=5}};
        pair[0].delta_x = -.16f;
        Sprite art_pair[] = {backing, {.x=384, .w=768, .h=240}};
        KeyedArraySlot slots[] = {slot, slot};
        layers.data = (unsigned char *)pair;
        images.data = (unsigned char *)art_pair;
        layers.slots = images.slots = slots;
        layers.capacity = images.capacity = 2;
        layers.last = images.last = 1;
        stage->boundleft = -219;
        stage->boundright = 229;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == wide);
        CHECK(bg.smartfit_backdrop == pair);
        art_pair[1].w--;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == base * 390 / 320);
        layers.data = (unsigned char *)&layer;
        images.data = (unsigned char *)&backing;
        layers.capacity = images.capacity = 1;
        layers.last = images.last = 0;
        ctrl.ids[0] = 0;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == base);
        CHECK(bg.smartfit_backdrop == NULL);
        ctrl.ids[0] = 1;
        backing.mostly_opaque = 0;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == base);
        backing.mostly_opaque = 1;
        CHECK(Stage_Activate(stage) && bg.smartfit_backdrop == &layer);
        g_onlineQuickVs = 1;
        CHECK(Stage_Activate(stage) && bg.smartfit_backdrop == NULL);
        g_onlineQuickVs = 0;

        /* Legacy Hires renders 1280-pixel sprites at half scale. A delta
         * of 2 then tracks the camera, so widening keeps the world edges. */
        game.stage_fit = 1;
        stage->hires = 1;
        stage->xscale = stage->yscale = .5f;
        stage->zoomin = 1;
        stage->boundleft = -150;
        stage->boundright = 150;
        bg.ctrl_count = 0;
        layer.mask = 0;
        layer.delta_x = -2;
        layer.width = 1280;
        backing.w = 1280;
        backing.x = 650;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == wide);
        CHECK(bg.smartfit_backdrop == NULL);
        Camera_Set(10000, 0);
        CHECK(game.screen_right == g_gameCoord[0] * 310 / 320);
        Camera_Set(0, 0);
        backing.x = 700;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == h * 4 / 3);
        stage->hires = 0;
        game.stage_fit = 0;
        stage->bg = NULL;
        for (int mode=0; mode<FORMAT_COUNT; ++mode) {
            g_androidAdaptScreen = mode;
            g_onlineQuickVs = 1;
            CHECK(Stage_Activate(stage));
            CHECK(game.game_coord[0] == 1280 && game.game_coord[1] == 720 && g_gameCoord[0] == 1280);
            g_onlineQuickVs = 0;
        }
        g_androidAdaptScreen = FORMAT_4_3;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == h * 4 / 3);
        game.camera_zoom = 1;
        int classic_zoffset = game.stage_zoffset;
        Coord classic;
        Coord_ScreenToGame(&classic, game.game_coord[0]/2 + 64, 0, 0, 1, 0, 0);
        g_androidAdaptScreen = FORMAT_4_3_EXPANDED;
        const int aspects[][2] = {{4,3}, {16,9}, {195,90}, {20,9}};
        for (unsigned a = 0; a < sizeof(aspects)/sizeof(aspects[0]); ++a) {
            g_videoWidth = aspects[a][0] * 120;
            g_videoHeight = aspects[a][1] * 120;
            CHECK(Stage_Activate(stage));
            int expanded = (int)floor((double)h * g_videoWidth / g_videoHeight + .5);
            CHECK(game.game_coord[0] == expanded && game.game_coord[1] == h);
            CHECK(target_width == expanded && target_height == h);
            CHECK(g_gameCoord[0] == (int)floor(h * 4.0/3 + .5));
            CHECK(game.stage_zoffset == classic_zoffset);
            Coord revealed;
            Coord_ScreenToGame(&revealed, expanded/2 + 64, 0, 0, 1, 0, 0);
            CHECK(revealed.x == classic.x && revealed.y == classic.y);
            stage->boundleft = stage->boundright = 0;
            Camera_Set(a ? 10000 : 0, 0);
            CHECK(game.camera_offset_x == 0 && game.camera_zoom == 1);
            CHECK(game.screen_left == -expanded/2.0 && game.screen_right == expanded/2.0);
            /* Even a stage with zero horizontal travel must retain its
             * vertical scale while the normal camera tick tracks players. */
            static CharData data;
            static Player fighters[2];
            data.localcoord[0] = 320;
            for (int p = 0; p < 2; ++p) {
                fighters[p].data = &data;
                fighters[p].active = 1;
                fighters[p].movecamera_x = fighters[p].movecamera_y = 1;
                fighters[p].pos.x = p ? 64 : -64;
                game.players[p+1] = &fighters[p];
            }
            game.players_first = 1; game.players_last = 2;
            game.camera_mode = 2;
            stage->zoomin = stage->zoomout = 1;
            stage->verticalfollow = 0;
            Camera_Update();
            CHECK(game.camera_zoom == 1 && game.screen_right - game.screen_left == expanded);
            game.players_first = game.players_last = 0;
            game.players[1] = game.players[2] = NULL;
        }
        g_videoWidth = 2400; g_videoHeight = 1080;
        g_androidAdaptScreen = FORMAT_16_9;
        CHECK(Stage_Activate(stage) && game.game_coord[0] == base);
        g_androidAdaptScreen = FORMAT_DEVICE;
        g_androidWideWidth = 0;
        CHECK(Stage_Activate(stage));
        CHECK(game.game_coord[0] == base && game.game_coord[1] == h);
        CHECK(target_width == base && target_height == h);
    }
    /* The sewer has two animated layers whose opaque rows overlap,
     * even though neither one covers the full height on its own. */
    Sprite tiles[] = {
        {.w=768, .h=208, .x=384, .y=104, .opaque_rows={{0,208}}},
        {.w=768, .h=478, .x=0, .y=239, .opaque_rows={{66,187},{188,228},{366,478}}},
        {.w=768, .h=478, .x=0, .y=239, .opaque_rows={{66,187},{188,228},{366,478}}}
    };
    KeyedArraySlot tile_slots[] = {{.used=1}, {.used=1,.key2=1}, {.used=1,.key2=2}, {0}};
    KeyedArray tile_list = {.elem_size=sizeof(Sprite), .count=3, .capacity=3, .last=2,
        .data=(unsigned char *)tiles, .slots=tile_slots, .cache_size=KEYED_CACHE_SIZE,
        .cache_pos=KEYED_CACHE_SIZE};
    SpriteSet tile_set = {.sprites=&tile_list};
    AnimElem frames[] = {{.time=-1}, {.number=1,.time=1}, {.number=2,.time=1}};
    KeyedArray back_frames = {.elem_size=sizeof(AnimElem), .data=(unsigned char *)frames};
    KeyedArray front_frames = {.elem_size=sizeof(AnimElem), .data=(unsigned char *)(frames+1)};
    AnimAction sewer_actions[] = {{.elems=&back_frames,.elem_count=1}, {.elems=&front_frames,.elem_count=2}};
    KeyedArray action_list = {.elem_size=sizeof(AnimAction), .data=(unsigned char *)sewer_actions};
    Anim sewer_anim = {.actions=&action_list};
    AnimState back = {.anim=&sewer_anim,.sprites=&tile_set};
    AnimState front = {.anim=&sewer_anim,.sprites=&tile_set,.action=1};
    BgElem scenery[] = {
        {.type=BG_TYPE_ANIM,.anim=&back,.enabled=1,.visible=1,.mask=1,.start_y=57,
         .delta_x=-.89285714f,.delta_y=-.75f,.scalestart_x=1,.scalestart_y=1},
        {.type=BG_TYPE_ANIM,.anim=&front,.enabled=1,.visible=1,.mask=1,.start_x=-384,.start_y=10,
         .delta_x=-1,.delta_y=-.9f,.scalestart_x=1,.scalestart_y=1}
    };
    KeyedArraySlot scenery_slots[] = {{.used=1}, {.used=1}};
    KeyedArray scenery_list = {.elem_size=sizeof(BgElem),.capacity=2,.last=1,
        .slots=scenery_slots,.data=(unsigned char *)scenery};
    Bg sewer = {.elems=&scenery_list,.sprites=&tile_set};
    stage->bg = &sewer;
    stage->xscale = stage->yscale = 1;
    stage->zoffsetlink = -1;
    stage->boundleft = -224;
    stage->boundright = 224;
    stage->boundhigh = -180;
    game.stage_fit = 1;
    game.game_width = 1280;
    game.game_height = 720;
    g_androidAdaptScreen = FORMAT_SMART;
    g_androidWideWidth = 1600;
    CHECK(Stage_Activate(stage) && game.game_coord[0] == 1600);
    CHECK(!sewer.smartfit_backdrop);
    tiles[2].opaque_rows[2][0] = 430;
    CHECK(Stage_Activate(stage) && game.game_coord[0] == 960);

    /* The output stays 20:9 while the menu reallocates its render target. */
    game.motif_coord[1] = 720;
    game.system_fit = 1;
    wide_menu = 1;
    CHECK(Screen_ApplyMenuVideo(960, 540));
    CHECK(target_width == 1200 && target_height == 540 && game.motif_scale == .75);
    CHECK(Screen_ApplyMenuVideo(1920, 1080));
    CHECK(target_width == 2400 && target_height == 1080 && game.motif_scale == 1.5);
    CHECK(g_videoWidth == 2400 && g_videoHeight == 1080);
    CHECK(game.game_width == 1920 && game.game_height == 1080 && g_androidWideWidth == 2400);

    g_androidAdaptScreen = FORMAT_4_3_EXPANDED;
    CHECK(Screen_ApplyMenuVideo(1920, 1080));
    CHECK(target_width == 2400 && target_height == 1080 && g_androidWideWidth == 2400);
    g_androidAdaptScreen = FORMAT_SMART;

    reject_target = 1;
    CHECK(!Screen_ApplyMenuVideo(1600, 900));
    CHECK(game.game_width == 1920 && game.game_height == 1080 && g_androidWideWidth == 2400);
    CHECK(game.game_coord[0] == 2400 && game.game_coord[1] == 1080 && g_renderTarget == game.screen);
    reject_target = 0;

    g_androidAdaptScreen = FORMAT_ORIGINAL;
    CHECK(Screen_ApplyMenuVideo(1920, 1080));
    CHECK(target_width == 1920 && target_height == 1080 && game.motif_scale == 1.5);
    CHECK(g_videoWidth == 2400 && g_videoHeight == 1080 && !g_androidWideWidth);
    wide_menu = 0;
    CHECK(Screen_ApplyMenuVideo(960, 540));
    CHECK(target_width == 960 && target_height == 540 && game.motif_scale == .75);
    return 0;
}

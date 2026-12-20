/* Real stage activation, world projection and motif target restoration. */
#include "mugen.h"
#include "screen_format.h"
#include "render/render_scale.h"
#include <stdlib.h>
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

static GameVars game;
Stage3D g_stage3d;
GameVars *g_game = &game;
double g_gameCoord[4], g_glNear, g_glFar, g_glZScale;
int g_onlineQuickVs, g_androidAdaptScreen = FORMAT_SMART;
int g_androidWideWidth, g_glProjection, g_renderTargetSprite;
int g_targetWidth,g_targetHeight,g_targetPixels,g_clipX1,g_clipY1,g_clipX2,g_clipY2,g_clipW,g_clipH,g_clipRowSkip;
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

static void check_fixed_camera(int width)
{
    static CharData data;
    static Player fighters[2];
    float low=game.stage.boundleft, high=game.stage.boundright;
    game.stage.boundleft=game.stage.boundright=0;
    data.localcoord[0]=320;
    for (int i=0;i<2;++i) {
        fighters[i].data=&data; fighters[i].active=1;
        fighters[i].movecamera_x=fighters[i].movecamera_y=1;
        fighters[i].pos.x=i?64:-64;
        game.players[i+1]=&fighters[i];
    }
    game.players_first=1; game.players_last=2;
    game.camera_mode=2; game.camera_zoom=1;
    Camera_Set(10000,0);
    CHECK(game.camera_offset_x==0);
    Camera_Update();
    CHECK(game.camera_zoom==1 && game.screen_right-game.screen_left==width);
    game.players[1]=game.players[2]=NULL;
    game.players_first=game.players_last=0;
    game.stage.boundleft=low; game.stage.boundright=high;
    Camera_Set(0,0);
}
int Bgm_Load(const BgmInfo *info) { abort(); }
int SpriteSet_Free(SpriteSet *set) { return 1; }
SpriteSet *Screen_Create(int depth, int w, int h)
{
    if (reject_target) return NULL;
    target_width = w;
    target_height = h;
    return &buffer;
}
int Gfx_SetRenderTarget(SpriteSet *target, int index) {
    g_renderTarget=target; g_renderTargetSprite=index;
    g_targetWidth=target_width; g_targetHeight=target_height;
    RenderScale_LogicalTarget(&g_targetWidth,&g_targetHeight);
    return 1;
}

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
    stage->unit = 320; stage->height = 240;
    stage->zoffset = 190; stage->zoffsetlink = -1;
    stage->startzoom = stage->zoomout = stage->zoomin = 1;
    stage->xscale = stage->yscale = 1;
    game.camera_zoom = game.stage_scale = 1;
    const int heights[] = {540,720,900,1080};
    const int phones[][2] = {{1280,720},{1560,720},{1600,720},{2400,1080}};
    BgElem layer = {.type=BG_TYPE_NORMAL, .enabled=1,.visible=1,.mask=1,
                   .scalestart_x=1,.scalestart_y=1,.width=512,.height=449};
    Sprite backing = {.w=512,.h=449,.x=265,.y=3,.mostly_opaque=1};
    KeyedArraySlot slot = {.used=1};
    KeyedArray images = {.capacity=1,.first=0,.last=0,.slots=&slot,.data=(unsigned char *)&backing,.elem_size=sizeof(backing)};
    KeyedArray layers = {.capacity=1,.first=0,.last=0,.slots=&slot,.data=(unsigned char *)&layer,.elem_size=sizeof(layer)};
    SpriteSet set = {.sprites=&images};
    Bg bg = {.elems=&layers,.sprites=&set};
    for (unsigned hidx=0; hidx<sizeof(heights)/sizeof(heights[0]); ++hidx) {
        int h=heights[hidx], base=h*4/3;
        game.game_height=h; game.game_width=h*16/9;
        for (unsigned phone=0; phone<sizeof(phones)/sizeof(phones[0]); ++phone) {
            g_videoWidth=phones[phone][0]; g_videoHeight=phones[phone][1];
            g_androidWideWidth=(int)floor((double)h*g_videoWidth/g_videoHeight+.5);
            stage->bg=&bg; stage->boundleft=-224; stage->boundright=224;
            for (int mode=0;mode<FORMAT_COUNT;++mode) {
                g_androidAdaptScreen=mode; g_onlineQuickVs=1;
                CHECK(Stage_Activate(stage));
                CHECK(game.game_coord[0]==1560 && game.game_coord[1]==720 && g_gameCoord[0]==960);
                CHECK(target_height==h && target_width==h*1560/720);
                CHECK(g_targetWidth==1560 && g_targetHeight==720);
                CHECK(RenderScale_PixelWidth()==target_width && RenderScale_PixelHeight()==h);
                check_fixed_camera(1560);
                g_onlineQuickVs=0;
            }
            g_androidAdaptScreen=FORMAT_4_3;
            CHECK(Stage_Activate(stage) && game.game_coord[0]==base);
            int ground=game.stage_zoffset;
            Coord classic;
            Camera_Set(0,0);
            Coord_ScreenToGame(&classic,base/2+64,0,0,1,0,0);
            for (int mode=FORMAT_16_9;mode<=FORMAT_19_5_9;++mode) {
                g_androidAdaptScreen=mode;
                int width=(int)floor(h*(mode==FORMAT_16_9?16.0:19.5)/9+.5);
                CHECK(Stage_Activate(stage) && game.game_coord[0]==width && game.game_coord[1]==h);
                CHECK(g_gameCoord[0]==base && game.stage_zoffset==ground);
                Camera_Set(0,0);
                Coord visible;
                Coord_ScreenToGame(&visible,width/2+64,0,0,1,0,0);
                CHECK(visible.x==classic.x && visible.y==classic.y);
                Camera_Set(10000,0);
                CHECK(game.screen_right==base*224.0/320+base*.5);
                check_fixed_camera(width);
            }
        }
        g_androidAdaptScreen=FORMAT_SMART;
        g_androidWideWidth=h*20/9;
        /* Arctic's opaque tiled sky remains usable with horizontal drift,
         * bobbing, a linked ground and controllers for other scenery. */
        layer.tile_x=1; layer.velocity_x=.2; layer.siny_amp=4;
        stage->zoffsetlink=4; bg.ctrl_count=3;
        CHECK(Stage_Activate(stage) && game.game_coord[0]==g_androidWideWidth);
        CHECK(bg.smartfit_backdrop==&layer && g_gameCoord[0]==base);
        /* Daily Bugle's opaque backdrop moves vertically through phases,
         * uses non-unit zoom and is no longer rejected by the static test. */
        layer.tile_x=0; layer.velocity_x=0; layer.siny_amp=0;
        layer.velocity_y=.14; layer.delta_x=.3632142857;
        backing.w=764; backing.h=382; layer.width=764; layer.height=382;
        stage->zoomout=.8; stage->zoomin=1.15; stage->boundleft=-155; stage->boundright=160;
        stage->zoffsetlink=-1;
        CHECK(Stage_Activate(stage) && game.game_coord[0]==g_androidWideWidth);
        CHECK(bg.smartfit_backdrop==&layer);
        stage->zoomout=stage->zoomin=1; layer.velocity_y=0;
        stage->bg=NULL;
        CHECK(Stage_Activate(stage) && game.game_coord[0]==base);
        backing.w=512; backing.h=449; layer.width=512; layer.height=449;
        bg.ctrl_count=0;
        Camera_Set(0,0);
    }
    g_videoWidth=2400; g_videoHeight=1080;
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

    g_androidAdaptScreen = FORMAT_19_5_9;
    CHECK(Screen_ApplyMenuVideo(1920, 1080));
    CHECK(target_width == 2400 && target_height == 1080 && g_androidWideWidth == 2400);
    g_androidAdaptScreen = FORMAT_SMART;

    reject_target = 1;
    CHECK(!Screen_ApplyMenuVideo(1600, 900));
    CHECK(game.game_width == 1920 && game.game_height == 1080 && g_androidWideWidth == 2400);
    CHECK(game.game_coord[0] == 2400 && game.game_coord[1] == 1080 && g_renderTarget == game.screen);
    reject_target = 0;

    g_androidAdaptScreen = FORMAT_4_3;
    CHECK(Screen_ApplyMenuVideo(1920, 1080));
    CHECK(target_width == 1920 && target_height == 1080 && game.motif_scale == 1.5);
    CHECK(g_videoWidth == 2400 && g_videoHeight == 1080 && !g_androidWideWidth);
    wide_menu = 0;
    CHECK(Screen_ApplyMenuVideo(960, 540));
    CHECK(target_width == 960 && target_height == 540 && game.motif_scale == .75);
    return 0;
}

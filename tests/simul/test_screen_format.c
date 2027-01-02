/* Real stage activation, world projection and motif target restoration. */
#include "mugen.h"
#include "screen_format.h"
#include "simul_camera.h"
#include "online.h"
#include "stage_coverage.h"
#include "render/render_scale.h"
#include <stdlib.h>
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

static GameVars game;
Stage3D g_stage3d;
GameVars *g_game = &game;
double g_gameCoord[4], g_glNear, g_glFar, g_glZScale;
int g_quitRequested;
static NpSession online;
NpSession *Online_Selection(void) { return &online; }
int g_onlineQuickVs, g_androidAdaptScreen = FORMAT_SMART;
int g_simulCameraMode, g_onlineSimulCameraMode;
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
PalFx *g_palFxCur;
PalRemap *g_palRemapCur;
static int air_draws, air_pane_x;
static void air_rect(int x1, int y1, int x2, int y2, unsigned int color) {}
GfxFillRectFn g_gfxFillRect = air_rect;
unsigned int Video_MapRGB(int r, int g, int b) { return 0; }
void Bg_DrawAirView(Bg *bg, int layer, float zoom, float dx, float dy) { abort(); }
void Gfx_SetClipRect(int x1, int y1, int x2, int y2)
{
    g_clipX1 = x1; g_clipY1 = y1; g_clipX2 = x2; g_clipY2 = y2;
}
void Anim_Draw(AnimState *st, const DrawParams *dp, float sx, float sy)
{
    CHECK(st->queue == NULL);
    if (dp->x < g_clipX1 || dp->x >= g_clipX2 || dp->y < g_clipY1 || dp->y >= g_clipY2) return;
    air_pane_x = g_clipX1;
    air_draws++;
}
void Log_Printf(const char *fmt, ...) {}
void Error_Printf(const char *fmt, ...) { CHECK(reject_target); }
int Select_HasPages(void) { return 0; }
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
    /* The fixed-wide setter clamps the initial center. The original 4:3
     * setter accepts the stage's start position directly. */
    Camera_Set(width > g_gameCoord[0] ? 10000 : 0, 0);
    CHECK(game.camera_offset_x==0);
    Camera_Update();
    CHECK(game.camera_zoom==1 && game.screen_right-game.screen_left==width);
    game.players[1]=game.players[2]=NULL;
    game.players_first=game.players_last=0;
    game.stage.boundleft=low; game.stage.boundright=high;
    Camera_Set(0,0);
}
static void check_simul_camera(void)
{
    GameVars saved = game;
    double coord_width = g_gameCoord[0];
    g_gameCoord[0] = 320;
    CharData data = {.localcoord = {320, 240}};
    Player floor_fighter = {.data = &data, .active = 1, .alive = 1,
                            .movecamera_x = 1, .movecamera_y = 1};
    Player flyer = floor_fighter;
    Player helper = floor_fighter;
    floor_fighter.pos.x = -60;
    flyer.pos.x = 60;
    flyer.pos.y = -280;
    helper.helper = 1;
    helper.pos.y = -3000;
    game.players[1] = &floor_fighter;
    game.players[2] = &flyer;
    game.players[3] = &helper;
    game.players_first = 1;
    game.players_last = 3;
    game.screen_kind = 4;
    game.camera_mode = 2;
    game.stage = (Stage){.unit = 320, .height = 240, .startzoom = 1, .zoomout = 1, .zoomin = 1,
                         .verticalfollow = 1, .boundleft = -100, .boundright = 100,
                         .boundhigh = -400, .boundlow = 0};
    game.game_coord[0] = 320;
    game.game_coord[1] = 240;
    game.draw_offset_y = 200;
    game.match_members[0].mode = TEAM_SIMUL;
    game.camera_zoom = 1;

    Camera_Set(0, 0);
    Camera_Update();
    CHECK(game.camera_zoom == 1 && game.camera_y_target < -250);

    g_simulCameraMode = SIMUL_CAMERA_ZOOM_OUT;
    Camera_Set(0, 0);
    Camera_Update();
    float zoom = game.camera_zoom;
    CHECK(zoom > .46f && zoom < .65f);
    float floor_y = game.draw_offset_y - game.camera_offset_y * zoom;
    CHECK(floor_y < 240 && floor_y + flyer.pos.y * zoom > 0);

    g_simulCameraMode = SIMUL_CAMERA_DYNAMIC;
    game.camera_zoom = 1;
    Camera_Set(0, 0);
    Camera_Update();
    CHECK(game.camera_zoom == 1 && game.camera_y_target == 0);
    CHECK(game.draw_offset_y + flyer.pos.y < 0);

    AnimState pose = {0};
    floor_fighter.anim = flyer.anim = &pose;
    floor_fighter.visible = flyer.visible = 1;
    floor_fighter.draw.x = 250;
    floor_fighter.draw.y = 200;
    flyer.draw.x = 170;
    flyer.draw.y = -80;
    Gfx_SetClipRect(0, 0, 320, 240);
    Camera_DrawAirView();
    CHECK(air_draws == 1 && air_pane_x < 160);
    CHECK(g_clipX1 == 0 && g_clipY1 == 0 && g_clipX2 == 320 && g_clipY2 == 240);
    floor_fighter.draw.x = 50;
    Camera_DrawAirView();
    CHECK(air_draws == 2 && air_pane_x > 160);
    flyer.draw.y = 20;
    Camera_DrawAirView();
    CHECK(air_draws == 2);

    g_onlineQuickVs = 1;
    g_onlineSimulCameraMode = SIMUL_CAMERA_ZOOM_OUT;
    Camera_Set(0, 0);
    Camera_Update();
    CHECK(game.camera_zoom == zoom);  /* host mode overrides the local menu */
    g_onlineQuickVs = 0;

    game.match_members[0].mode = TEAM_TURNS;
    game.camera_zoom = 1;
    Camera_Set(0, 0);
    Camera_Update();
    CHECK(game.camera_zoom == 1 && game.camera_y_target < -250);

    g_simulCameraMode = g_onlineSimulCameraMode = SIMUL_CAMERA_DEFAULT;
    game = saved;
    g_gameCoord[0] = coord_width;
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

static void test_coverage_geometry(void)
{
    StageRect view={0,0,100,100};
    StageRect panels[]={{0,0,50,100},{50,0,100,50},{50,50,100,100}};
    CHECK(StageRectsCover(panels,3,view));
    panels[2].t=50.01;
    CHECK(!StageRectsCover(panels,3,view));
    panels[2].t=50;panels[1].l=50.01;
    CHECK(!StageRectsCover(panels,3,view));
    unsigned char rgba[8*8*4]={0};
    for(int i=0;i<64;++i) rgba[i*4+3]=255;
    Sprite s={.w=8,.h=8};
    StageSpriteOpacity(&s,rgba,sizeof(rgba),32);
    CHECK(s.mostly_opaque && s.opaque_rows[0][0]==0 && s.opaque_rows[0][1]==8);
    rgba[(3*8+4)*4+3]=254;
    StageSpriteOpacity(&s,rgba,sizeof(rgba),32);
    CHECK(s.opaque_rows[0][1]==3 && s.opaque_rows[1][0]==4 && s.opaque_rows[1][1]==8);
    StageSpriteOpacity(&s,rgba,sizeof(rgba)-1,32);
    CHECK(!s.mostly_opaque && !s.opaque_rows[0][1]); /* truncated data is not read */
    unsigned char rgb[8*8*3]={0};
    StageSpriteOpacity(&s,rgb,sizeof(rgb),24);
    CHECK(s.mostly_opaque && s.opaque_rows[0][1]==8); /* RGB black is not a transparent index */
    unsigned char indexed[64];memset(indexed,1,sizeof(indexed));indexed[16]=0;
    StageSpriteOpacity(&s,indexed,sizeof(indexed),8);
    CHECK(s.opaque_rows[0][1]==2 && s.opaque_rows[1][0]==3);
}

static void test_composite_stages(void)
{
    memset(&game,0,sizeof(game));
    Stage *st=&game.stage;
    game.game_width=1280;game.game_height=720;game.motif_coord[0]=1280;
    st->loaded=1;st->unit=320;st->height=240;st->zoffset=190;st->zoffsetlink=-1;
    st->startzoom=st->zoomout=st->zoomin=1;st->xscale=st->yscale=1;
    st->boundleft=-224;st->boundright=224;
    g_androidAdaptScreen=FORMAT_SMART;g_androidWideWidth=1600;
    unsigned char *pixels=calloc(800*480,3);CHECK(pixels);
    Sprite images[3]={{.w=400,.h=240,.x=400},{.w=400,.h=240},{.w=420,.h=260,.x=20,.y=10}};
    for(int i=0;i<3;++i) StageSpriteOpacity(&images[i],pixels,800*480*3,24);
    KeyedArraySlot image_slots[]={{.used=1},{.used=1,.key2=1},{.used=1,.key2=2},{0}};
    KeyedArray image_list={.capacity=3,.count=3,.first=0,.last=2,.elem_size=sizeof(Sprite),
                          .slots=image_slots,.data=(unsigned char *)images,.cache_size=KEYED_CACHE_SIZE,.cache_pos=KEYED_CACHE_SIZE};
    SpriteSet set={.sprites=&image_list};
    BgElem parts[3]={
        {.enabled=1,.visible=1,.type=BG_TYPE_NORMAL,.mask=1,.sprite=0,.delta_x=-1,.scalestart_x=1,.scalestart_y=1,.width=400,.height=240,.id=1},
        {.enabled=1,.visible=1,.type=BG_TYPE_NORMAL,.mask=1,.sprite=1,.delta_x=-1,.scalestart_x=1,.scalestart_y=1,.width=400,.height=240,.id=2},
        {.enabled=1,.visible=1,.type=BG_TYPE_PARALLAX,.id=77}
    };
    KeyedArraySlot slots[]={{.used=1},{.used=1},{.used=1}};
    KeyedArray list={.capacity=3,.first=0,.last=2,.slots=slots,.data=(unsigned char *)parts,.elem_size=sizeof(BgElem)};
    BgCtrl ctrl={.ids={77,-1}};
    Bg bg={.sprites=&set,.elems=&list,.ctrls=&ctrl,.ctrl_count=1};
    st->bg=&bg;
    CHECK(Stage_Activate(st) && game.game_coord[0]==1600 && !bg.smartfit_backdrop);
    /* A stationary camera can have enough art to fill a wide display. */
    st->boundleft=st->boundright=0;
    CHECK(Stage_Activate(st) && game.game_coord[0]==1600 && !bg.smartfit_backdrop);
    check_fixed_camera(1600);

    /* A 4:3 backdrop can also fill the added bands without camera travel. */
    list.capacity=1; list.last=0;
    parts[0].start_x=160;
    images[0].w=320; images[0].x=320;
    CHECK(Stage_Activate(st) && game.game_coord[0]==1600 && bg.smartfit_backdrop==&parts[0]);
    images[0].mostly_opaque=0;
    CHECK(Stage_Activate(st) && game.game_coord[0]==960 && !bg.smartfit_backdrop);
    parts[0].start_x=0;
    list.capacity=3; list.last=2;
    st->boundleft=-224; st->boundright=224;

    /* The same mosaic in a Hires stage must be scaled once, not twice. */
    st->hires=1;st->xscale=st->yscale=.5;
    for(int i=0;i<2;++i) {
        images[i].w=800;images[i].h=480;images[i].x=i?0:800;
        StageSpriteOpacity(&images[i],pixels,800*480*3,24);
        parts[i].delta_x=-2;parts[i].width=800;parts[i].height=480;
    }
    CHECK(Stage_Activate(st) && game.game_coord[0]==1600 && !bg.smartfit_backdrop);
    st->hires=0;st->xscale=st->yscale=1;
    for(int i=0;i<2;++i) {
        images[i].w=400;images[i].h=240;images[i].x=i?0:400;
        StageSpriteOpacity(&images[i],pixels,800*480*3,24);
        parts[i].delta_x=-1;parts[i].width=400;parts[i].height=240;
    }
    AnimElem frames[]={{.time=2,.number=1},{.time=3,.number=2,.dp={.x=20,.y=10,.flags=DRAW_POS}}};
    KeyedArray elems={.capacity=2,.data=(unsigned char *)frames,.elem_size=sizeof(AnimElem)};
    AnimAction action={.elems=&elems,.elem_count=2};
    KeyedArray actions={.capacity=1,.data=(unsigned char *)&action,.elem_size=sizeof(AnimAction)};
    Anim anim={.actions=&actions};
    AnimState state={.anim=&anim,.sprites=&set};
    parts[1].type=BG_TYPE_ANIM;parts[1].anim=&state;
    CHECK(Stage_Activate(st) && game.game_coord[0]==1600 && !bg.smartfit_backdrop);
    /* Changing axis, offsets and facing still preserves common opacity. */
    frames[1].dp.flags|=DRAW_FLIP;frames[1].dp.flip=DRAW_FLIP_H;frames[1].dp.x=400;
    CHECK(Stage_Activate(st) && game.game_coord[0]==1600 && !bg.smartfit_backdrop);
    /* An actual hole in just one frame must reject the native proof. */
    images[2].opaque_rows[0][0]=100;
    CHECK(Stage_Activate(st) && bg.smartfit_backdrop);
    /* A large authored 640x480 backdrop also covers camera travel and
     * zoom-out. It does not need the reflected fallback. */
    parts[0].type=BG_TYPE_NORMAL;parts[0].mask=0;parts[0].delta_x=-1;parts[0].delta_y=-1;
    parts[0].zoomdelta=1;parts[0].sprite=0;
    list.capacity=1;list.last=0;
    images[0]=(Sprite){.w=3000,.h=3200,.x=1500,.y=1600};
    st->unit=640;st->height=480;st->boundleft=-400;st->boundright=400;st->boundhigh=-1160;
    st->zoffset=432;st->zoomout=.6;
    CHECK(Stage_Activate(st) && game.game_coord[0]==1600 && !bg.smartfit_backdrop);
    /* A centred, stationary trapezoid can contribute its narrowest span. */
    parts[0].type=BG_TYPE_PARALLAX;parts[0].centered=1;parts[0].delta_x=0;
    parts[0].width_top=3000;parts[0].width_bottom=4000;parts[0].yscale_start=1;
    CHECK(Stage_Activate(st) && game.game_coord[0]==1600 && !bg.smartfit_backdrop);
    /* An unrendered root gives a linked panel its velocity and origin.
     * The child stays inside a camera-dependent window and can be shifted
     * by a PosSet controller without exposing an edge. */
    list.capacity=2;list.last=1;
    parts[0]=(BgElem){.type=BG_TYPE_DUMMY,.start_x=440,.delta_x=-1};
    parts[1]=(BgElem){.type=BG_TYPE_NORMAL,.enabled=1,.visible=1,.id=77,
        .positionlink=1,.start_x=-440,.delta_x=9,.scalestart_x=1,.scalestart_y=1,
        .zoomdelta=1,.window=1,.window_x1=-1600,.window_x2=1600,
        .window_y1=-1600,.window_y2=1600,.windowdelta_x=1};
    ctrl.type=BGCTRL_POSSET;ctrl.x=140;ctrl.y=BGCTRL_UNSET;
    CHECK(Stage_Activate(st) && game.game_coord[0]==1600 && !bg.smartfit_backdrop);
    parts[1].window_x2=5;
    CHECK(Stage_Activate(st) && game.game_coord[0]<1600);
    parts[1].window_x2=1600;
    ctrl.type=BGCTRL_POSADD;
    CHECK(Stage_Activate(st) && game.game_coord[0]<1600);
    free(pixels);
    st->bg=NULL;memset(&game,0,sizeof(game));
    g_androidAdaptScreen=FORMAT_SMART;
}

static void test_versus_loading(void)
{
    const int modes[] = {GAME_MODE_ARCADE, GAME_MODE_TEAM_ARCADE, GAME_MODE_TEAM_COOP,
                         GAME_MODE_SURVIVAL, GAME_MODE_SURVIVAL_COOP,
                         GAME_MODE_TRAINING, GAME_MODE_WATCH};
    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i) {
        game.game_mode = modes[i];
        game.arcade_side = i < 3;
        game.survival_side = i == 3 || i == 4;
        game.vs_screen.fadeout_time = 10;
        ScreenLoop vs = {.kind = 9, .input = SCREEN_IN_BACK};
        Screen_MenuInput(&vs);
        CHECK(vs.key == 27);
        vs.done = 1;   /* The common screen reader marks cancellation. */
        Versus_Update(&vs, NULL);
        CHECK(!vs.done && vs.fade_out);
        vs.input = SCREEN_IN_BACK;
        Screen_MenuInput(&vs);
        vs.done = 1;
        Versus_Update(&vs, NULL);
        CHECK(!vs.done && vs.fade_out);
        vs.key = 27;
        vs.done = g_quitRequested = 1;
        Versus_Update(&vs, NULL);
        CHECK(vs.done);
        g_quitRequested = 0;
    }

    game.game_mode = GAME_MODE_VERSUS;
    ScreenLoop versus = {.kind = 9, .input = SCREEN_IN_BACK};
    Screen_MenuInput(&versus);
    versus.done = 1;
    Versus_Update(&versus, NULL);
    CHECK(versus.done && !versus.fade_out);
    memset(&game, 0, sizeof(game));
}

static void test_campaign_result(void)
{
    game.arcade_order_wins = 1;
    game.survival_side = 2;
    game.player_sides[0] = 0;
    game.player_sides[1] = 1;
    ScreenLoop result = {.kind = 7, .input_side = 1, .fadeout_time = 10,
                         .ticks = 2000};
    ResultState choice = {0};
    Result_Update(&result, &choice);
    CHECK(!result.fade_out);
    result.input = SCREEN_IN_DOWN;
    Result_Update(&result, &choice);
    CHECK(choice.main_menu && !result.fade_out);
    result.input = SCREEN_IN_CONFIRM;
    Result_Update(&result, &choice);
    CHECK(choice.main_menu && result.fade_out);

    result.fade_out = 0;
    choice.main_menu = 0;
    Result_Update(&result, &choice);
    CHECK(!choice.main_menu && result.fade_out);

    result.fade_out = 0;
    result.input = SCREEN_IN_BACK;
    Screen_MenuInput(&result);
    result.done = 1;
    Result_Update(&result, &choice);
    CHECK(choice.main_menu && result.fade_out);
    memset(&game, 0, sizeof(game));
}

int main(void)
{
    check_simul_camera();
    char sprite_dir[512];
    Stage_SpriteDirectory("stages/training.def", "stages/training.sff", sprite_dir);
    CHECK(!strcmp(sprite_dir, ""));
    Stage_SpriteDirectory("game/stages/training.def", "stages/training.sff", sprite_dir);
    CHECK(!strcmp(sprite_dir, "game/"));
    Stage_SpriteDirectory("stages/gym/training.def", "training.sff", sprite_dir);
    CHECK(!strcmp(sprite_dir, "stages/gym/"));

    test_versus_loading();
    test_campaign_result();
    test_coverage_geometry();
    test_composite_stages();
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
            const int views[] = {NP_VIEW_4_3, NP_VIEW_16_9, NP_VIEW_19_5_9, NP_VIEW_20_9};
            const int expected_widths[] = {960, 1280, 1560, 1600};
            for (int mode = 0; mode < FORMAT_COUNT; ++mode) {
                g_androidAdaptScreen = mode;
                g_onlineQuickVs = 1;
                for (int view = 0; view < (int)(sizeof(views)/sizeof(*views)); ++view) {
                    int width = expected_widths[view];
                    online.cfg.logical_width = views[view];
                    CHECK(Stage_Activate(stage));
                    CHECK(game.game_coord[0] == width && game.game_coord[1] == 720 && g_gameCoord[0] == 960);
                    CHECK(target_height == h && target_width == h * width / 720);
                    CHECK(g_targetWidth == width && g_targetHeight == 720);
                    CHECK(RenderScale_PixelWidth() == target_width && RenderScale_PixelHeight() == h);
                    check_fixed_camera(width);
                    CHECK(g_androidAdaptScreen == mode);
                }
                g_onlineQuickVs = 0;
            }
            g_androidAdaptScreen=FORMAT_4_3;
            CHECK(Stage_Activate(stage) && game.game_coord[0]==base);
            int ground=game.stage_zoffset;
            Coord classic;
            Camera_Set(0,0);
            Coord_ScreenToGame(&classic,base/2+64,0,0,1,0,0);
            for (int mode=FORMAT_16_9;mode<=FORMAT_20_9;++mode) {
                g_androidAdaptScreen=mode;
                int width=(int)floor(h*(mode==FORMAT_16_9?16.0:mode==FORMAT_19_5_9?19.5:20.0)/9+.5);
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
    KeyedArray action_list = {.capacity=2,.elem_size=sizeof(AnimAction), .data=(unsigned char *)sewer_actions};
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
    CHECK(Stage_Activate(stage) && game.game_coord[0] == 1600);
    CHECK(sewer.smartfit_backdrop==&scenery[0]);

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

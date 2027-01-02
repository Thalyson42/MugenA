/* Host integration tests. No SDL window or audio device required. */
#include "mugen.h"
#include "simul_camera.h"
#include "online_teams.h"
#include "online_campaign.h"
#include "motif_extras.h"
#include "motif_ui.h"
#include "fight_extras.h"
#include "select_extras.h"
#include <stdlib.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/stat.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

static GameVars game;
int g_androidWideWidth, g_targetWidth;
int g_teamCoopSize = 2;
GameVars *g_game = &game;
SelectCell *g_selectCells;
SelectInfo *g_selectInfo;
int g_selectColumns, g_selectRows, g_quitRequested, g_iniCaseSensitive, g_sysElemSerial;
unsigned char g_inputState[INPUT_CODE_COUNT];
static int last_group, last_number;
/* Parse the real screenpack DEF and geometry. Only sprite availability is simulated. */
#undef fopen
static const char *config_fixture;
FILE *Mugen_fopen(const char *path, const char *mode)
{
    if (config_fixture && !strcmp(path, "data/mugen.cfg")) path = config_fixture;
    return fopen(path, mode);
}
void __wrap_Input_InitPads(void) {}
int __wrap_Input_Remap(void) { return 1; }
void Bgm_SetVolume(double volume) { abort(); }

static void screen_format_persistence(void)
{
    char path[] = "/tmp/mugena-video-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    FILE *file = fdopen(fd, "w");
    CHECK(file);
    CHECK(fputs("[Video]\nRenderMode = System\n", file) >= 0);
    CHECK(fclose(file) == 0);
    config_fixture = path;

    /* Smart Fit defaults, then the same option reload used at startup. */
    Options_SetDefaults();
    Options_Load();
    CHECK(g_androidAdaptScreen == FORMAT_SMART);
    CHECK(g_simulCameraMode == SIMUL_CAMERA_DEFAULT);

    g_simulCameraMode = SIMUL_CAMERA_DYNAMIC;
    g_androidVideoDirty = VIDEO_DIRTY_SIMUL_CAMERA;
    Options_Save();
    Options_SetDefaults();
    Options_Load();
    CHECK(g_simulCameraMode == SIMUL_CAMERA_DYNAMIC);

    for (int format = 0; format < FORMAT_COUNT; ++format) {
        g_androidAdaptScreen = format;
        g_androidFormatDirty = 1;
        Options_Save();
        Options_SetDefaults();
        Options_Load();
        CHECK(g_androidAdaptScreen == format);
        CHECK(g_androidFormatDirty == 0);
    }
    const int migrated[] = {FORMAT_SMART, FORMAT_SMART, FORMAT_SMART, FORMAT_4_3,
                            FORMAT_16_9, FORMAT_SMART, FORMAT_19_5_9};
    for (int old=0; old<7; ++old) {
        file = fopen(path, "w");
        CHECK(file);
        fprintf(file, "[Video]\nAdaptScreen = %d\n", old);
        CHECK(fclose(file)==0);
        Options_Load();
        CHECK(g_androidAdaptScreen==migrated[old]);
        g_androidFormatDirty=1;
        Options_Save();
        Options_Load();
        CHECK(g_androidAdaptScreen==migrated[old]);
    }
    CHECK(!strcmp(Options_FormatName(FORMAT_19_5_9), "19.5:9"));
    config_fixture = NULL;
    CHECK(unlink(path) == 0);
}
int unzClose(unzFile f) { abort(); }
int unzCloseCurrentFile(unzFile f) { abort(); }
unzFile unzOpen(const char *path) { abort(); }
int unzLocateFile(unzFile f, const char *name, int sensitive) { abort(); }
int unzGetCurrentFileInfo(unzFile f, unz_file_info *info, char *name, uLong name_size, void *extra, uLong extra_size,
                          char *comment, uLong comment_size) { abort(); }
int unzOpenCurrentFile(unzFile f) { abort(); }
int unzReadCurrentFile(unzFile f, voidp buf, unsigned len) { abort(); }
int unzeof(unzFile f) { abort(); }
/* select.def loading: the sprites and palettes of the characters in the fixtures do not exist. */
const char *Mugen_ResolvePathTmp(const char *path) { return path; }
int g_bufferedRead;
Ini *g_selectIni;
const char *g_palKeymapKeys[12] = {"a", "b", "c", "x", "y", "z", "a2", "b2", "c2", "x2", "y2", "z2"};
void TextRing_Printf(TextRing *ring, const char *fmt, ...) {}
SpriteSet *Sff_LoadSelected(Stream *s, const int *select) { return NULL; }
int Pal_Init(Palette *pal, int count, void *colors, int flags) { abort(); }
void Pal_Free(Palette *pal) { abort(); }
int Pal_ReadAct(Stream *s, unsigned char *out) { abort(); }
int SpriteSet_AddPalette(SpriteSet *set, const Palette *pal, int group, int number) { abort(); }
Palette *SpriteSet_FindPalette(SpriteSet *set, int group, int number) { abort(); }
char g_iniLang[3];
int g_outOfMemory, g_streamError;
TitleExtras g_titleExtras;
static int art_loads, art_missing, missing_group, online_loads, online_frees;
static KeyedArray sprites;
static SpriteSet art = {.sprites = &sprites};
static SpriteSet online_art = {.sprites = &sprites};
static Bg comic_bg;
Bg *Bg_Load(const char *name, Ini *ini, const char *dir, SpriteSet *sprites, Anim *anim)
{
    CHECK(!strcmp(name, "ComicBG"));
    CHECK(Ini_SelectGroup(ini, "ComicBGdef") >= 0);
    return &comic_bg;
}
void Bg_Reset(Bg *bg) { bg->ticks = 0; }
void Bg_Free(Bg *bg) { CHECK(!bg || bg == &comic_bg); }
SpriteSet *Sff_Load(const char *path)
{
    if (!strcmp(path, "online-ui.sff")) {
        online_loads++;
        return &online_art;
    }
    CHECK(!strcmp(path, "interface.sff"));
    art_loads++;
    return art_missing ? NULL : &art;
}
int Online_Active(void) { return 0; }
int SpriteSet_Free(SpriteSet *set)
{
    CHECK(set == &art || set == &online_art);
    if (set == &online_art) online_frees++;
    return 1;
}
int KeyedArray_Find(KeyedArray *list, int group, int key)
{
    CHECK(list == &sprites);
    return group == missing_group ? -1 : 0;
}

static void ui_extensions(void)
{
    CHECK(online_loads == online_frees);
    online_loads = online_frees = 0;
    Ini *classic = Ini_Open("system-classic.def");
    Ini *regular = Ini_Open("system.def");
    Ini *large = Ini_Open("system-64.def");
    CHECK(classic && regular && large);
    game.motif_fonts[1] = &art;
    g_selectRows = g_selectColumns = game.select_info.rows = game.select_info.columns = 4;
    MotifUI_Load(regular);
    CHECK(MotifUI_SelectionEnabled() && g_motifOptions.enabled);
    CHECK(MotifUI_Background(NULL) == &comic_bg);
    CHECK(online_loads == 1 && online_frees == 0);
    game.motif_coord[0] = 1280;
    game.motif_coord[1] = 720;
    for (int h = 540; h <= 900; h += 180) {
        game.motif_scale = h / 720.0;
        g_targetWidth = g_androidWideWidth = h * 20 / 9;
        game.screen_kind = 1;
        CHECK(MotifUI_Inset() == 160);
        game.screen_kind = 3;
        CHECK(MotifUI_Inset() == 160);
        game.screen_kind = 2;
        CHECK(MotifUI_Inset() == 160);
        game.screen_kind = 9;
        CHECK(MotifUI_Inset() == 160);
        game.screen_kind = 4;
        CHECK(!MotifUI_WideMenu() && MotifUI_Inset() == 0);
        game.screen_kind = 1;
        g_androidWideWidth = 0;
        CHECK(!MotifUI_WideMenu() && MotifUI_Inset() == 0);
    }
    CHECK(MotifUI_PaletteEnabled());
    missing_group = 14;
    CHECK(!MotifUI_PaletteEnabled() && MotifUI_SelectionEnabled());
    missing_group = 0;
    Bg title_bg = {0};
    game.title_bg = &title_bg;
    MotifUI_StartBackground(&title_bg);
    title_bg.ticks = 250;
    MotifUI_StartBackground(&comic_bg);
    CHECK(comic_bg.ticks == 250);
    comic_bg.ticks++;
    MotifUI_StartBackground(&title_bg);
    CHECK(title_bg.ticks == 251);
    game.title_bg = NULL;
    MotifUI_Unload();
    CHECK(!MotifUI_Background(NULL));
    CHECK(!MotifUI_SelectionEnabled() && !g_motifOptions.enabled);
    CHECK(online_frees == 1);
    MotifUI_Reload(regular);
    CHECK(MotifUI_SelectionEnabled() && g_motifOptions.enabled);
    CHECK(online_loads == 2);
    int loads = art_loads;
    MotifUI_Load(classic);
    CHECK(!MotifUI_SelectionEnabled() && !g_motifOptions.enabled && art_loads == loads);
    CHECK(online_loads == 2 && online_frees == 2);

    g_selectRows = g_selectColumns = game.select_info.rows = game.select_info.columns = 8;
    MotifUI_Load(large);
    CHECK(MotifUI_SelectionEnabled() && g_motifOptions.enabled);
    CHECK(g_motifOptions.controller);
    missing_group = 36;
    MotifUI_Load(large);
    CHECK(g_motifOptions.enabled && !g_motifOptions.controller);
    missing_group = 10;
    MotifUI_Load(large);
    CHECK(!MotifUI_SelectionEnabled() && g_motifOptions.enabled);
    missing_group = 30;
    MotifUI_Load(large);
    CHECK(MotifUI_SelectionEnabled() && !g_motifOptions.enabled);
    missing_group = 0;
    art_missing = 1;
    MotifUI_Load(large);
    CHECK(!MotifUI_SelectionEnabled() && !g_motifOptions.enabled);
    art_missing = 0;
    CHECK(Ini_SelectGroup(regular, "MugenA Extensions") >= 0);
    char *version = Ini_GetValue(regular, "version");
    CHECK(version && *version == '1');
    *version = '9';
    loads = art_loads;
    MotifUI_Load(regular);
    CHECK(!MotifUI_SelectionEnabled() && !g_motifOptions.enabled && art_loads == loads);
    MotifUI_Free();
    Ini_Free(regular);
    Ini_Free(large);
    Ini_Free(classic);
}
static int random_value = 5;
int Random_Next(void) { return random_value; }
int Mugen_snprintf(char *buf, size_t size, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int result = vsnprintf(buf, size, fmt, args);
    va_end(args);
    return result;
}
void Error_Fatal(const char *fmt, ...) { abort(); }
void Error_Printf(const char *fmt, ...) { abort(); }
void Log_Printf(const char *fmt, ...) {}
int __wrap_Precache_QueueChar(int index) { abort(); }
int __wrap_Precache_Start(void) { abort(); }
int FontSpec_Read(FontSpec *spec, Ini *ini, const char *key) { return 0; }
void __wrap_Sound_PlaySystem(Snd *snd, int group, int channel, int number, double volume)
{
    if (group >= 0) {
        last_group = group;
        last_number = number;
    }
}

static void select_input(CharselState *st, int side, unsigned int input)
{
    ScreenLoop screen = {.kind = 2, .input = input, .input_side = side};
    Screen_MenuInput(&screen);
    screen.done = screen.key == 27;
    Charsel_Update(&screen, st);
    CHECK(!screen.done && !screen.fade_out);
}

static void selection_pages(void)
{
    CHECK(SCREEN_IN_C == (1 << (KEY_C - 1)) && SCREEN_IN_Z == (1 << (KEY_Z - 1)));
    SelectPages grid = {.slots = 70, .size = SELECT_DUAL_SIZE};
    CHECK(Select_PageMove(&grid, 0, SCREEN_IN_C) == 48);
    CHECK(Select_PageMove(&grid, 0, SCREEN_IN_LEFT) == 55);
    CHECK(Select_PageMove(&grid, 7, SCREEN_IN_RIGHT) == 24);
    CHECK(Select_PageMove(&grid, 24, SCREEN_IN_LEFT) == 7);
    CHECK(Select_PageMove(&grid, 69, SCREEN_IN_RIGHT) == 16);
    CHECK(Select_PageMove(&grid, 67, SCREEN_IN_DOWN) == 51);
    CHECK(Select_PageMove(&grid, 47, SCREEN_IN_Z) == 69);
    CHECK(Select_PageMove(&grid, 69, SCREEN_IN_Z) == 21);

    grid.size = SELECT_SOLO_SIZE;
    CHECK(Select_PageMove(&grid, 0, SCREEN_IN_Z) == 64);
    CHECK(Select_PageMove(&grid, 56, SCREEN_IN_DOWN) == 0);
    CHECK(Select_PageMove(&grid, 63, SCREEN_IN_RIGHT) == 64);
    CHECK(Select_PageMove(&grid, 64, SCREEN_IN_LEFT) == 7);
    CHECK(Select_PageMove(&grid, 0, SCREEN_IN_LEFT) == 69);
    CHECK(Select_PageMove(&grid, 69, SCREEN_IN_RIGHT) == 0);

    /* Every possible last-page length, including a single fighter. */
    unsigned int keys[] = {SCREEN_IN_C, SCREEN_IN_Z, SCREEN_IN_LEFT, SCREEN_IN_RIGHT, SCREEN_IN_UP, SCREEN_IN_DOWN};
    for (int mode = 0; mode < 2; mode++) {
        grid.size = mode ? SELECT_SOLO_SIZE : SELECT_DUAL_SIZE;
        for (grid.slots = 3 * grid.size + 1; grid.slots <= 4 * grid.size; grid.slots++) {
            for (int i = 0; i < grid.slots; i++) {
                for (int k = 0; k < 6; k++) {
                    int next = Select_PageMove(&grid, i, keys[k]);
                    CHECK(next >= 0 && next < grid.slots);
                    if (keys[k] == SCREEN_IN_UP || keys[k] == SCREEN_IN_DOWN)
                        CHECK(next / grid.size == i / grid.size);
                }
            }
        }
    }
}

static void selection_colors(void)
{
    static CharselState st;
    Ini *regular = Ini_Open("system.def");
    CHECK(regular);
    game.motif_fonts[1] = &art;
    MotifUI_Load(regular);
    Ini_Free(regular);
    CHECK(MotifUI_PaletteEnabled());
    for (int t = 0; t < 2; t++) {
        g_selectInfo->teammenu[t].saved_item = -1;
        st.scripts[t].count = st.scripts[t].entered = 1;
        CharselStep *step = &st.scripts[t].steps[0];
        step->player = t;
        step->type = CHARSEL_STEP_TEAM_MENU;
        step->menu_flags = 2 | 8;
    }
    for (int t = 0; t < 2; t++) {
        for (int item = 0; item < 2; item++) {
            if (item) select_input(&st, t, SCREEN_IN_DOWN);
            select_input(&st, t, SCREEN_IN_RIGHT);
            CHECK(st.menus[t].item == item && st.menus[t].items[item].value == 3);
            select_input(&st, t, SCREEN_IN_LEFT);
            CHECK(st.menus[t].items[item].value == 2);
        }
    }

    memset(&st, 0, sizeof(st));
    for (int t = 0; t < 2; t++) {
        st.scripts[t].count = st.scripts[t].entered = 1;
        CharselStep *step = &st.scripts[t].steps[0];
        step->type = CHARSEL_STEP_CHARS;
        step->team = t;
        step->mode = t ? TEAM_SINGLE : TEAM_TURNS;
        step->count = t ? 1 : 2;
        g_selectInfo->last_col[t][0] = g_selectInfo->last_row[t][0] = 0;
    }
    CharInfo *ci = game.char_info;
    ci[0].pal_mask = 0x809; /* pal1, pal4, pal12 */
    ci[1].pal_mask = 1;
    CHECK(Select_OnlinePalette(0, 1, 1) == 4 && Select_OnlinePalette(0, 1, -1) == 12);
    CharselState net = {0};
    Select_OnlineBox(&net, 0, 0, 0, 4, 0);
    Select_OnlineBox(&net, 1, 0, 0, 12, 1);
    CHECK(Select_GetColor(0, 0)->number == 2 && Select_GetColor(1, 0)->number == 0);
    CHECK(Select_GetColor(1, 0)->palette == 12 && net.boxes[1][0].state == CHARSEL_BOX_DONE);
    Select_OnlineBox(&net, 0, 0, 0, 0, 0);
    Select_OnlineBox(&net, 1, -1, -1, 0, 0);
    PalReserve_ResetAll();
    select_input(&st, 0, SCREEN_IN_CONFIRM);
    select_input(&st, 1, SCREEN_IN_CONFIRM);
    select_input(&st, 0, SCREEN_IN_LEFT);
    CHECK(Select_GetColor(0, 0)->number == 3 && Select_GetColor(0, 0)->palette == 12);
    CHECK(Select_GetColor(1, 0)->number == 1 && !st.teams[0].char_count);
    select_input(&st, 1, SCREEN_IN_RIGHT);
    select_input(&st, 0, SCREEN_IN_BACK);
    CHECK(!Select_GetColor(0, 0)->palette && Select_GetColor(1, 0)->number == 2);
    CHECK(!st.teams[1].char_count && ci[0].pal_free == 0x809);
    select_input(&st, 1, SCREEN_IN_CONFIRM);
    CHECK(st.teams[1].members[0].slots[0].pal == 3 && ci[0].pal_free == 0x801);
    select_input(&st, 0, SCREEN_IN_CONFIRM);
    select_input(&st, 0, SCREEN_IN_LEFT);
    select_input(&st, 0, SCREEN_IN_RIGHT);
    CHECK(Select_GetColor(0, 0)->number == 1 && st.cursors[0].col == 0);
    select_input(&st, 0, SCREEN_IN_LEFT);
    select_input(&st, 0, SCREEN_IN_CONFIRM);
    CHECK(!Select_GetColor(0, 0)->number && Select_GetColor(0, 0)->palette == 12);
    CHECK(st.teams[0].members[0].slots[0].pal == 11 && st.teams[0].char_count == 1);
    st.cursors[0].col = 1;
    select_input(&st, 0, SCREEN_IN_CONFIRM);
    select_input(&st, 0, SCREEN_IN_RIGHT);
    CHECK(Select_GetColor(0, 1)->number == 1 && st.cursors[0].col == 1);
    st.scripts[0].ticks = 120;
    select_input(&st, 0, 0);
    CHECK(st.teams[0].char_count == 2 && !Select_GetColor(0, 1)->number);
    CHECK(st.teams[0].members[1].slots[0].pal == 0 && Select_GetColor(0, 0)->palette == 12);
    select_input(&st, 0, SCREEN_IN_BACK);
    CHECK(st.teams[0].char_count == 1 && st.teams[0].member_count == 1);
    CHECK(Select_GetColor(0, 1)->number == 1 && st.teams[1].char_count == 1);
    select_input(&st, 0, SCREEN_IN_BACK);
    CHECK(!Select_GetColor(0, 1)->number && st.cursors[0].slot == 1);
    select_input(&st, 0, SCREEN_IN_BACK);
    CHECK(Select_GetColor(0, 0)->palette == 12 && !st.teams[0].char_count);
    CHECK(ci[0].pal_free == 0x801 && st.teams[1].char_count == 1);
    select_input(&st, 0, SCREEN_IN_BACK);
    select_input(&st, 0, SCREEN_IN_BACK);
    CHECK(st.exit_choice == 1);
    select_input(&st, 0, SCREEN_IN_CONFIRM);
    CHECK(!st.exit_choice);

    for (int count = 1; count <= 4; count++) {
        memset(&st, 0, sizeof(st));
        Charsel_SetupMode(&st, GAME_MODE_TEAM_VERSUS, 0);
        g_selectInfo->teammenu[1].saved_item = 0;
        g_selectInfo->teammenu[0].saved_item = count == 1 ? 0 : 1;
        g_selectInfo->teammenu[0].saved_value = count == 1 ? -1 : count;
        select_input(&st, 0, 0);
        select_input(&st, 0, SCREEN_IN_CONFIRM);
        for (int i = 0; i < count; i++) {
            select_input(&st, 0, SCREEN_IN_CONFIRM);
            select_input(&st, 0, SCREEN_IN_CONFIRM);
        }
        CHECK(st.teams[0].char_count == count && !st.stage_select_shown);
        st.scripts[0].ticks = 120;
        select_input(&st, 0, SCREEN_IN_CONFIRM);
        CHECK(!st.stage_done && !st.stage_select_shown && !st.scripts[0].ticks);
        select_input(&st, 1, SCREEN_IN_CONFIRM); /* type */
        select_input(&st, 1, SCREEN_IN_CONFIRM); /* character */
        CHECK(!st.stage_select_shown && Select_GetColor(1, 0)->number);
        select_input(&st, 1, SCREEN_IN_CONFIRM); /* last palette */
        CHECK(st.stage_select_shown && !st.stage_done);
        select_input(&st, 1, SCREEN_IN_BACK);
        CHECK(!st.stage_select_shown && !st.team_done[1]);
        select_input(&st, 1, SCREEN_IN_CONFIRM);
        CHECK(st.stage_select_shown && !st.stage_done);
        for (int i = count - 1; i >= 0; i--) {
            select_input(&st, 0, SCREEN_IN_BACK);
            CHECK(!st.stage_select_shown);
            CHECK(st.teams[0].char_count == i && st.teams[0].members[0].count == i);
            CHECK(Select_GetColor(0, i)->number && st.cursors[0].slot == i);
            select_input(&st, 0, SCREEN_IN_BACK);
            CHECK(!Select_GetColor(0, i)->number && st.cursors[0].slot == i);
        }
        select_input(&st, 0, SCREEN_IN_BACK);
        select_input(&st, 0, 0);
        CHECK(st.menus[0].active && !st.stage_select_shown && !st.exit_choice);
        select_input(&st, 0, SCREEN_IN_BACK);
        CHECK(st.exit_choice == 1);
        select_input(&st, 0, SCREEN_IN_BACK);
        CHECK(!st.exit_choice && st.menus[0].active);
    }

    select_input(&st, 0, SCREEN_IN_BACK);
    select_input(&st, 0, SCREEN_IN_RIGHT);
    ScreenLoop leave = {.kind = 2, .input_side = 0, .input = SCREEN_IN_CONFIRM};
    Charsel_Update(&leave, &st);
    CHECK(leave.done && leave.fade_out);
    MotifUI_Free();
}

static void selection(void)
{
    static CharInfo chars[2];
    static CharselState st;
    ScreenLoop screen = {0};
    int groups[] = {0};
    char data[] = "[Select Info]|rows=1|columns=4|select.timer=2|face.slide=8,32|"
                  "Cell.1.variants=0,1,2,2,3,4,5|cell.2.snd=100,7|stage.announce.group=120|select.hold=12|"
                  "cell.2.icon.anim=100|cell.2.done.anim=150";
    char *lines[16];
    Ini ini = {0};
    ini.text = data;
    ini.lines = lines;
    ini.group_lines = groups;
    ini.group_count = 1;
    lines[ini.line_count++] = data;
    for (char *s = data; *s; s++) {
        if (*s == '|') {
            *s = 0;
            lines[ini.line_count++] = s + 1;
        }
    }
    CHECK(Ini_SelectGroup(&ini, "Select Info") >= 0);
    CHECK(Select_LoadLayout(&ini));
    CHECK(SelectExtras_AnimationSlots() == 6);
    g_selectColumns = g_selectInfo->columns;
    g_selectRows = g_selectInfo->rows;
    g_selectCells = g_selectInfo->cells;
    CHECK(g_selectColumns == 4 && g_selectRows == 1);
    game.char_info = chars;
    game.char_count = 2;
    for (int i = 0; i < 2; i++) {
        g_selectCells[i].char_index = i;
        chars[i].pal_mask = 4095;
        for (int k = 0; k < 12; k++) chars[i].pal_keymap[k] = k + 1;
        st.scripts[i].count = st.scripts[i].entered = 1;
        CharselStep *step = &st.scripts[i].steps[0];
        step->type = CHARSEL_STEP_CHARS;
        step->team = i;
        step->mode = TEAM_SINGLE;
        step->count = 1;
    }
    PalReserve_ResetAll();
    g_selectCells[2].char_index = SELECT_CELL_EMPTY;
    g_selectCells[3].char_index = SELECT_CELL_RANDOM;
    CHECK(SCREEN_IN_START == (1 << (KEY_START - 1)));
    CHECK(SCREEN_IN_CONFIRM == (1 << (KEY_A - 1)) && SCREEN_IN_BACK == (1 << (KEY_B - 1)));
    for (int kind = 1; kind <= SCREEN_KIND_ONLINE; ++kind) {
        ScreenLoop input = {.kind = kind, .input = SCREEN_IN_BACK};
        Screen_MenuInput(&input);
        if (kind == 1)
            CHECK(!input.key && !input.input);
        else if (kind == 2 || kind == 4 || kind == SCREEN_KIND_ONLINE)
            CHECK(!input.key && input.input == SCREEN_IN_BACK);
        else
            CHECK(input.key == 27 && !input.input);
        if (kind == 3 || kind == SCREEN_KIND_ONLINE) {
            input.input = SCREEN_IN_C | SCREEN_IN_Z;
            Screen_MenuInput(&input);
            CHECK(input.input == (SCREEN_IN_C | SCREEN_IN_Z));
        }
        input.input = SCREEN_IN_START | SCREEN_IN_CONFIRM | SCREEN_IN_LEFT;
        Screen_MenuInput(&input);
        CHECK(input.input == (SCREEN_IN_CONFIRM | SCREEN_IN_LEFT |
                              (kind >= 2 && kind <= 4 ? SCREEN_IN_START : 0)));
    }
    screen.kind = 2;
    screen.input = SCREEN_IN_START;
    Charsel_Update(&screen, &st);
    CHECK(st.cursors[0].col == 0 && st.cursors[0].sel_col == 1);
    CHECK(st.cursors[1].sel_col == 0 && !st.teams[0].char_count);
    screen.input = 1 << (KEY_Z - 1);
    Screen_MenuInput(&screen);
    Charsel_Update(&screen, &st);
    CHECK(!st.teams[0].char_count);
    screen.input = SCREEN_IN_CONFIRM;
    Charsel_Update(&screen, &st);
    CHECK(st.teams[0].members[0].slots[0].char_index == 1);
    CHECK(st.teams[0].members[0].slots[0].pal == 0);
    CHECK(last_group == 100 && last_number == 7);
    CHECK(g_selectCells[0].char_index == 0);
    screen.input = 0;
    g_selectInfo->last_col[1][0] = -1;
    st.cursors[1].col = 2;
    st.scripts[1].ticks = 119;
    Charsel_Update(&screen, &st);
    CHECK(!st.teams[1].char_count);
    Charsel_Update(&screen, &st);
    CHECK(st.teams[1].char_count == 1 && st.teams[1].members[0].slots[0].char_index == 0);
    CHECK(g_selectInfo->last_col[1][0] == 0);
    CHECK(g_selectInfo->last_col[0][0] == 0);
    game.stage_count = 3;
    st.scripts[0].steps[1].type = CHARSEL_STEP_STAGE;
    st.scripts[0].count = 2;
    st.scripts[0].ticks = 120;
    st.stage = -1;
    Charsel_Update(&screen, &st);
    CHECK(st.stage_done && st.stage >= 0 && st.stage < 3 && last_group == 120 && last_number == st.stage);
    CellExtras cell = {.variants = {2, 1, 3}, .count = 3, .interval = 30};
    CHECK(SelectVariant(&cell, 0, 29, 0, g_selectCells) == 0);
    CHECK(SelectVariant(&cell, 0, 30, 0, g_selectCells) == 1);
    CHECK(SelectVariant(&cell, 0, 60, 0, g_selectCells) == 0);
    CHECK(!SelectDeadline(2, 120, 1) && !SelectDeadline(0, 1000, 0));
    CHECK(Motif_Slide(4, 8, 32) == 8 && Motif_Slide(8, 8, 32) == 0);
    selection_colors();
    SelectExtras_Free();
    free(g_selectCells);
}

static void hud(void)
{
    char data[] = "[Simul Lifebar 3]|p5.pos=4,48|p5.range.x=0,74|p5.front.spr=40,5|"
                  "[Simul Face 4]|p8.pos=270,33|p8.face.spr=9000,0|"
                  "[Simul Name 4]|p8.pos=264,39|p8.name.font=1,0,-1|"
                  "[Simul Powerbar]|individual=1|spacing=0,-10|p7.pos=5,127|"
                  "[MugenA HUD]|item1.player=8|item1.members=4|item1.anim=55|item1.layerno=1|"
                  "item2.player=9|item2.spr=500,0|item3.player=5|item3.font=1,0,0|item3.text={life}|"
                  "[Default]|other=1";
    int groups[8];
    char *lines[32];
    Ini ini = {.text = data, .lines = lines, .group_lines = groups};
    groups[ini.group_count++] = 0;
    lines[ini.line_count++] = data;
    for (char *s = data; *s; s++) {
        if (*s == '|') {
            *s = 0;
            if (s[1] == '[') groups[ini.group_count++] = ini.line_count;
            lines[ini.line_count++] = s + 1;
        }
    }
    game.fight.powerbar[1].pos[1] = 220;
    Fight_LoadExtras(&ini, &game.fight);
    CHECK(g_fightExtras.layout[0].has_life[4] && !g_fightExtras.layout[1].has_life[4]);
    CHECK(g_fightExtras.layout[0].life[4].front.number == 5);
    CHECK(g_fightExtras.layout[1].faces[1].pos_y[3] == 33);
    CHECK(g_fightExtras.layout[1].names[1].pos_x[3] == 264);
    CHECK(g_fightExtras.individual && g_fightExtras.power[7].pos[1] == 190);
    CHECK(g_fightExtras.power[6].pos[1] == 127);
    CHECK(g_fightExtras.power[7].front.id != g_fightExtras.power[5].front.id);
    CHECK(g_fightExtras.overlays[1].value == HUD_LIFE);
    CHECK(g_fightExtras.count == 2 && g_fightExtras.overlays[0].elem.layerno == 1);
    CHECK(g_fightExtras.overlays[0].members == 4);
    ini.group_lines = &groups[5];
    ini.group_count = 1;
    Fight_LoadExtras(&ini, &game.fight);
    CHECK(!g_fightExtras.individual && !g_fightExtras.count && !g_fightExtras.layout[0].has_life[4]);
}

static void power(void)
{
    static Player roster[MUGEN_MAIN_PLAYERS];
    /* All asymmetric layouts choose the group by their own side, even at P7/P8. */
    for (int left = 1; left <= 4; left++) {
        for (int right = 1; right <= 4; right++) {
            for (int i = 0; i < MUGEN_MAIN_PLAYERS; i++) {
                int size = i % 2 ? right : left;
                game.players[i + 1] = i / 2 < size ? &roster[i] : NULL;
            }
            CHECK(Fight_LayoutFor(6) == (left >= 3 ? &g_fightExtras.layout[left - 3] : NULL));
            CHECK(Fight_LayoutFor(7) == (right >= 3 ? &g_fightExtras.layout[right - 3] : NULL));
        }
    }
    for (int individual = 0; individual <= 1; individual++) {
        g_fightExtras.individual = individual;
        memset(roster, 0, sizeof(roster));
        for (int i = 0; i < MUGEN_MAIN_PLAYERS; i++) {
            Player *p = game.players[i + 1] = &roster[i];
            p->team_side = i % 2 + 1;
            p->power_max = 1000 * (i + 1);
            Player *owner = Player_PowerOwner(p);
            p->power_ref = &owner->power;
            p->power_max_ref = &owner->power_max;
            Player_SetPower(p, 500 * (i + 1));
        }
        CHECK(roster[0].power == (individual ? 500 : 1000));
        CHECK(roster[1].power == (individual ? 1000 : 2000));
        CHECK(roster[7].power == (individual ? 4000 : 0));
        Player_SetPower(&roster[7], -5);
        CHECK(roster[1].power == (individual ? 1000 : 0));
    }
    g_fightExtras.individual = 0; /* The HUD can still use a single bar per side. */
    for (int size = 2; size <= 4; ++size) {
        for (int side = 0; side < 2; ++side) {
            game.teams[side].cur_member = 0;
            game.teams[side].members[0] = (TeamMember){.mode = TEAM_SIMUL, .count = size};
        }
        for (int i = 0; i < 2*size; ++i) {
            Player *p = &roster[i];
            p->power = 0;
            Player *owner = Player_PowerOwner(p);
            CHECK(owner == p);
            p->power_ref = &owner->power;
            p->power_max_ref = &owner->power_max;
        }
        Player *attacker = &roster[2*size-2];
        Player_SetPower(attacker, 700);
        CHECK(attacker->power == 700 && roster[0].power == 0 && roster[1].power == 0);
        static Player helper;
        helper.root = attacker;
        CHECK(Player_PowerOwner(&helper) == attacker);
        Player_SetPower(Player_PowerOwner(&helper), attacker->power + 100);
        CHECK(attacker->power == 800 && roster[0].power == 0);
    }
    memset(game.teams, 0, sizeof(game.teams));

}

static void TestCampaign(void)
{
    CampaignEntry pool[] = {{0,0,10,0},{1,0,20,0},{2,0,30,0},{3,2,40,0},{4,-1,50,0}};
    int limits[30] = {1,0,1}, cpu[4], other[4];
    CHECK(CampaignDraw(pool, 5, limits, NP_ARCADE_2, 123, 0, cpu) == 2);
    CHECK(cpu[0] < 3 && cpu[1] < 3 && cpu[0] != cpu[1]);
    CampaignEntry reversed[] = {{4,-1,50,0},{3,2,40,0},{2,0,30,0},{1,0,20,0},{0,0,10,0}};
    CHECK(CampaignDraw(reversed, 5, limits, NP_ARCADE_2, 123, 0, other) == 2);
    CHECK(cpu[0] == other[0] && cpu[1] == other[1]);
    CHECK(CampaignDraw(pool, 5, limits, NP_ARCADE_2, 123, 1, cpu) == 2);
    CHECK(cpu[0] == 3 && cpu[1] == 3);
    CHECK(!CampaignDraw(pool, 5, limits, NP_ARCADE_2, 123, 2, cpu));
    CHECK(CampaignDraw(pool, 5, limits, NP_SURVIVAL_4, 123, 999, cpu) == -1);
    CHECK(CampaignDraw(reversed, 5, limits, NP_SURVIVAL_4, 123, 999, other) == -1);
    CHECK(!memcmp(cpu, other, sizeof(cpu)));
    CHECK(CampaignRecover(0, 1000) == 200 && CampaignRecover(900, 1000) == 1000);
    CHECK(CampaignRecover(400, 800) == 560);
    CHECK(Np_PickCount(NP_ARCADE_3, 0) == 2 && Np_PickCount(NP_ARCADE_3, 1) == 1);
}

static void TestOnlineTeams(void)
{
    const int fighters[] = {11,22,33,44,55,66,77,88};
    const int colors[] = {1,3,4,5,6,7,8,11};
    const int sizes[] = {0,1,2,3,4,2,3,4,2,3,4,2,3,4};
    TeamSel teams[2];
    for (int mode = NP_SINGLE; mode <= NP_LAST_MODE; mode++) {
        NpMatchConfig cfg = {.mode = mode};
        game.difficulty = 7; game.team_lose_on_ko = 1; game.team_1vs2_life = 280;
        cfg.team = Online_HostRules(&game);
        game.difficulty = 2; game.team_lose_on_ko = 0; game.team_1vs2_life = 130;
        OnlineRuleBackup old = {0};
        Online_ApplyRules(&game, &old, &cfg);
        CHECK(game.difficulty == (mode == NP_SINGLE ? 2 : 7));
        CHECK(game.team_lose_on_ko == (mode != NP_SINGLE));
        CHECK(game.team_1vs2_life == (mode == NP_SINGLE ? 130 : 280));
        Online_RestoreRules(&game, &old);
        CHECK(game.difficulty == 2 && !game.team_lose_on_ko && game.team_1vs2_life == 130);
        Online_BuildTeams(teams, mode, 2, fighters, colors);
        int turns = mode >= NP_TURNS_2 && mode <= NP_TURNS_4;
        int coop = mode >= NP_ARCADE_2, n = sizes[mode];
        for (int side = 0; side < 2; ++side) {
            CHECK(teams[side].member_count == (turns ? n : 1));
            CHECK(teams[side].char_count == n && !teams[side].cur_member);
            for (int i = 0; i < n; ++i) {
                TeamMember *m = &teams[side].members[turns ? i : 0];
                CHECK(m->count == (turns ? 1 : n));
                TeamSlot *slot = &m->slots[turns ? 0 : i];
                int index = coop ? side*n+i : 2*i+side;
                CHECK(slot->char_index == fighters[index] && slot->pal == colors[index]);
                CHECK(slot->player == side+1+(turns ? 0 : 2*i));
                CHECK(slot->ai == (coop ? index >= 2 : !turns && i > 0));
                if (!slot->ai) CHECK(slot->side == (coop ? i : side));
            }
        }
        for (int devices = 3; devices <= Np_Seats(mode); ++devices) {
            Online_BuildTeams(teams, mode, devices, fighters, colors);
            for (int side = 0; side < 2; ++side) {
                for (int i = 0; i < n; ++i) {
                    TeamSlot *slot = &teams[side].members[turns ? i : 0].slots[turns ? 0 : i];
                    int index = coop ? i : 2*i + side;
                    CHECK(slot->ai == (coop ? side || i >= devices : !turns && index >= devices));
                    if (!slot->ai) {
                        int seat = Online_CommandSeat(mode, devices, turns ? side : index, i);
                        CHECK(seat == (index < devices ? index : side));
                        CHECK(slot->player == (coop ? 2*seat+1 : turns ? side+1 : seat+1));
                    }
                }
            }
        }
    }
}


static void TestAsymmetricOnlineTeams(void)
{
    TeamSel teams[2];
    const int fighters[] = {11, 22, 0, 44, 0, 66, 0, 88};
    const int colors[] = {0};
    NpLineup lineup = {.active=1, .size={1,4}, .control={0,1,-1,-1,-1,-1,-1,-1}};
    Online_BuildLineupTeams(teams, NP_TURNS, 2, &lineup, fighters, colors);
    CHECK(teams[0].member_count == 1 && teams[1].member_count == 4);
    CHECK(teams[1].members[3].slots[0].player == 2);
    CHECK(teams[1].members[3].slots[0].char_index == 88 && teams[1].members[3].slots[0].ai);
    Online_BuildLineupTeams(teams, NP_SIMUL, 2, &lineup, fighters, colors);
    CHECK(teams[0].members[0].count == 1 && teams[1].members[0].count == 4);
    CHECK(teams[1].members[0].slots[3].player == 8);
    const int campaign[] = {11, 22, 33, 44, 55, 66};
    lineup.size[0] = 2;
    lineup.control[1] = 1;
    Online_BuildLineupTeams(teams, NP_ARCADE_4, 2, &lineup, campaign, colors);
    CHECK(teams[0].members[0].count == 2 && teams[1].members[0].count == 4);
    CHECK(teams[1].members[0].slots[0].char_index == 33 && teams[1].members[0].slots[0].ai);
    CHECK(teams[1].members[0].slots[3].char_index == 66);
}

/* [Characters] "name, hidden=1": no grid cell, never picked at random, still an arcade opponent by order=. */
static void write_text(const char *path, const char *text)
{
    FILE *file = fopen(path, "w");
    CHECK(file && fputs(text, file) >= 0 && fclose(file) == 0);
}

static void hidden_characters(void)
{
    char root[] = "/tmp/mugena-hidden-XXXXXX", old[512], path[600];
    CHECK(mkdtemp(root) && getcwd(old, sizeof(old)));
    CHECK(chdir(root) == 0);
    CHECK(mkdir("chars", 0700) == 0);
    static const char *const names[] = {"a", "boss", "b", "c", "late", "overflow"};
    for (int i = 0; i < 6; i++) {
        char def[256];
        sprintf(path, "chars/%s", names[i]);
        CHECK(mkdir(path, 0700) == 0);
        sprintf(path, "chars/%s/%s.def", names[i], names[i]);
        sprintf(def, "[Info]\nname = \"%c%s\"\n[Files]\nsprite = none.sff\n", names[i][0] - 32, names[i] + 1);
        write_text(path, def);
    }
    /* The grid has four cells; boss and late do not use one, overflow does not fit and is ignored. */
    write_text("select.def",
               "[Options]\narcade.maxmatches = 1,0,1,0,0,0,0,0,0,0\n"
               "[Characters]\na\nboss, hidden=1, order=3\nb\nrandomselect\nc\nlate,,hidden=1\noverflow\n"
               "[ExtraStages]\n");

    MotifUI_Free();
    int groups[] = {0};
    char data[] = "[Select Info]|rows=1|columns=4";
    char *lines[4];
    Ini ini = {0};
    ini.text = data;
    ini.lines = lines;
    ini.group_lines = groups;
    ini.group_count = 1;
    lines[ini.line_count++] = data;
    for (char *c = data; *c; c++) {
        if (*c == '|') {
            *c = 0;
            lines[ini.line_count++] = c + 1;
        }
    }
    CHECK(Ini_SelectGroup(&ini, "Select Info") >= 0 && Select_LoadLayout(&ini));
    CHECK(g_selectAllocated == 4);
    game.char_count = 0;
    game.char_capacity = 32;
    game.char_info = calloc(32, sizeof(CharInfo));
    game.char_info_2 = calloc(32 + 90, sizeof(int));
    game.stage_count = 0;
    CHECK(Select_OpenDef("select.def") && Select_LoadDef());

    CharInfo *ci = game.char_info;
    CHECK(game.char_count == 5);                       /* a, boss, b, c, late */
    for (int i = 0; i < 5; i++) CHECK(ci[i].hidden == (i == 1 || i == 4));
    CHECK(!ci[1].stage[0] && !ci[1].include_stage && ci[1].order == 2);
    CHECK(g_selectCells[0].char_index == 0 && g_selectCells[1].char_index == 2);
    CHECK(g_selectCells[2].char_index == SELECT_CELL_RANDOM && g_selectCells[3].char_index == 3);
    CHECK(g_selectAllocated == 6 && ci[1].cell == 4 && ci[4].cell == 5);
    CHECK(g_selectCells[4].char_index == 1 && !strcmp(g_selectCells[4].name, "Boss"));
    CHECK(g_selectCells[5].char_index == 4 && !strcmp(g_selectCells[5].name, "Late"));
    int col, row;
    CHECK(Select_FindCell(1, &col, &row) == 0 && Select_FindCell(4, &col, &row) == 0);
    CHECK(Select_FindCell(3, &col, &row) == 1 && col == 3 && row == 0);

    /* Random picks skip the hidden fighters, and keep the old order when none is hidden. */
    CHECK(Select_PlayableTotal() == 3);
    CHECK(Select_PlayableChar(0) == 0 && Select_PlayableChar(1) == 2 && Select_PlayableChar(2) == 3);
    for (random_value = 0; random_value < 40; random_value++) CHECK(!ci[Select_RandomChar()].hidden);
    ci[1].hidden = ci[4].hidden = 0;
    CHECK(Select_PlayableTotal() == 5);
    for (random_value = 0; random_value < 40; random_value++)
        CHECK(Select_RandomChar() == random_value % 5 && Select_PlayableChar(random_value % 5) == random_value % 5);
    random_value = 5;

    CHECK(chdir(old) == 0);
    sprintf(path, "rm -rf '%s'", root);
    CHECK(system(path) == 0);
}

int main(void)
{
    TestOnlineTeams();
    TestAsymmetricOnlineTeams();
    TestCampaign();
    SysElem left = {.x = 100, .y = 190, .facing = 1};
    SysElem right = {.x = 1180, .y = 190, .facing = -1};
    Sprite image = {.w = 120, .h = 100, .x = 10, .y = 5};
    Motif_FitSprite(&left, &image, 240, 260);
    Motif_FitSprite(&right, &image, 240, 260);
    CHECK(left.x == 120 && right.x == 1160 && left.y == 230 && right.y == left.y);
    CHECK(left.scale_x == 2 && left.scale_y == 2);
    selection();
    selection_pages();
    hud();
    power();
    ui_extensions();
    screen_format_persistence();
    hidden_characters();
    puts("Selection, variations, voices, timeout, transition and power OK");
    return 0;
}

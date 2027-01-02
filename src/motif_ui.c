/* Optional motif extensions. All resources and geometry belong to the active motif. */
#include <limits.h>
#include "mugen.h"
#include "motif_ui.h"
#include "motif_extras.h"
#include "select_extras.h"

enum {
    MAX_POINTS = 16, STAGE_LAYERS = 32, LARGE_GRID = 36, STAGE_PANE = 100,
    DUAL_GRID = 101, PANE_COUNT = DUAL_GRID + 2 * SELECT_DUAL_SIZE
};
typedef struct {
    int x, y, w, h, vertices;
    int points[MAX_POINTS][2];
    int name[4], actor[3];
    float zoom, angle, shear;
} Pane;

typedef struct {
    int group, number, dx, dy, end;
} Pose;
typedef struct {
    int count, duration;
    Pose frames[UI_PREVIEW_FRAMES];
} Motion;

typedef struct {
    int index, front, masked, tile_x, tile_y, gap_x, gap_y;
    int blend, alpha_src, alpha_dst;
    float x, y, sx, sy;
} PreviewLayer;

static struct {
    SpriteSet *art, *stage, *online_art;
    Bg *comic_bg, *active_comic_bg;
    int comic, wide_menu, wide_versus;
    char file[512], online_file[512];
    int selection, options, masks, actors, palette, stages, action, font, grid, cells, shine;
    int last_stage, stage_image, stage_count, stage_width, stage_height;
    PreviewLayer stage_layers[STAGE_LAYERS];
    int online_font;
    int paging;
    Pane panes[PANE_COUNT];
    Motion *motion;
} ui;
MotifOptions g_motifOptions;

static int find(SpriteSet *set, int group, int number)
{
    return set && set->sprites ? KeyedArray_Find(set->sprites, group, number) : -1;
}

static Sprite *sprite(SpriteSet *set, int index)
{
    return (Sprite *)(set->sprites->data + index * set->sprites->elem_size);
}

void MotifUI_ClearStage(void)
{
    if (ui.stage) SpriteSet_Free(ui.stage);
    ui.stage = NULL;
    ui.last_stage = -1;
    ui.stage_image = -1;
    ui.stage_count = 0;
}

void MotifUI_Unload(void)
{
    MotifUI_ClearStage();
    Bg_Free(ui.comic_bg);
    ui.comic_bg = ui.active_comic_bg = NULL;
    if (ui.art) SpriteSet_Free(ui.art);
    ui.art = NULL;
    if (ui.online_art) SpriteSet_Free(ui.online_art);
    ui.online_art = NULL;
    g_motifOptions.enabled = g_motifOptions.controller = g_motifOptions.pad_open = 0;
}

void MotifUI_Free(void)
{
    MotifUI_Unload();
    free(ui.motion);
    memset(&ui, 0, sizeof(ui));
    memset(&g_motifOptions, 0, sizeof(g_motifOptions));
    ui.last_stage = -1;
    ui.stage_image = -1;
}

static int read_pane(Ini *ini, int id)
{
    Pane *p = &ui.panes[id];
    char group[32];
    sprintf(group, "Pane %d", id);
    if (Ini_SelectGroup(ini, group) < 0 || Ini_Scanf(ini, "box", "%i,%i,%i,%i", &p->x, &p->y, &p->w, &p->h) != 4 ||
        p->w < 1 || p->h < 1 || p->w > 8192 || p->h > 8192 || p->x < -8192 || p->x > 8192 || p->y < -8192 ||
        p->y > 8192)
        return 0;
    if (id < 20) {
        if (Ini_Scanf(ini, "name", "%i,%i,%i,%i", &p->name[0], &p->name[1], &p->name[2], &p->name[3]) != 4)
            return 0;
        Ini_Scanf(ini, "character", "%i,%i,%i", &p->actor[0], &p->actor[1], &p->actor[2]);
    }
    p->zoom = 1;
    Ini_Scanf(ini, "transform", "%f,%f,%f", &p->zoom, &p->angle, &p->shear);
    if (!(p->zoom > 0 && p->zoom <= 8 && fabsf(p->angle) <= 360 && fabsf(p->shear) <= 4)) return 0;
    if (!ui.masks) return 1;
    const char *s = Ini_GetValue(ini, "mask");
    while (s && *s && p->vertices < MAX_POINTS) {
        for (int j = 0; j < 2; j++) {
            char *end;
            long value = strtol(s, &end, 10);
            if (end == s || value < 0 || value > (j ? p->h : p->w)) return 0;
            p->points[p->vertices][j] = (int)value;
            while (*end == ' ' || *end == '\t')
                end++;
            if (*end != ',' && (j == 0 || *end)) return 0;
            s = *end ? end + 1 : end;
        }
        p->vertices++;
    }
    return p->vertices >= 3 && !*s;
}

static int read_layout(const char *file)
{
    Ini *ini = Ini_Open(file);
    if (!ini) return 0;
    int ok = read_pane(ini, STAGE_PANE);
    for (int i = 0; ok && i < 20; i++)
        ok = read_pane(ini, i);
    for (int i = 0; ok && i < ui.cells; i++)
        ok = read_pane(ini, ui.grid + i);
    for (int i = LARGE_GRID; ok && ui.paging && i < PANE_COUNT; i++)
        if (!ui.panes[i].w && !read_pane(ini, i)) ui.paging = 0;
    Ini_Free(ini);
    return ok;
}

Bg *MotifUI_Background(Bg *fallback)
{
    return ui.comic_bg ? ui.comic_bg : fallback;
}

void MotifUI_StartBackground(Bg *bg)
{
    int comic = ui.comic_bg && (bg == ui.comic_bg || bg == g_game->title_bg);
    int ticks = comic && ui.active_comic_bg ? ui.active_comic_bg->ticks : 0;
    Bg_Reset(bg);
    if (comic) {
        bg->ticks = ticks;
        ui.active_comic_bg = bg;
    }
}

void MotifUI_Reload(Ini *ini)
{
    if (ui.art || (!ui.selection && !ui.options)) return;
    ui.art = Sff_Load(ui.file);
    if (find(ui.art, 1, 0) < 0) {
        Log_Printf("UI extension unavailable, using motif defaults\n");
        MotifUI_Unload();
        return;
    }
    if (ui.online_file[0]) ui.online_art = Sff_Load(ui.online_file);
    g_motifOptions.enabled = ui.options && find(ui.art, 30, 6) >= 0 &&
                             find(ui.art, 35, 0) >= 0 && find(ui.art, 35, 1) >= 0;
    for (int i = 0; i <= 20; i++) {
        if (find(ui.art, 34, i) < 0) g_motifOptions.enabled = 0;
    }
    for (int i = 0; i < 6; i++) {
        if (find(ui.art, 30, i) < 0 || find(ui.art, 31, i) < 0 || find(ui.art, 32, i) < 0 ||
            (i < 4 && find(ui.art, 33, i) < 0))
            g_motifOptions.enabled = 0;
    }
    g_motifOptions.controller = g_motifOptions.enabled && find(ui.art, 36, 0) >= 0 &&
                                find(ui.art, 36, 1) >= 0 && find(ui.art, 36, 2) >= 0;
    if (find(ui.art, 1, 1) < 0) ui.selection = 0;
    for (int i = 0; ui.selection && i <= STAGE_PANE; i++) {
        if (!ui.panes[i].w) continue;
        for (int group = 10; group <= 13; group++)
            if (find(ui.art, group, i) < 0) ui.selection = 0;
    }
    if (ui.paging && (find(ui.art, 16, 0) < 0 || find(ui.art, 16, 1) < 0)) ui.paging = 0;
    for (int i = DUAL_GRID; ui.paging && i < PANE_COUNT; i++)
        for (int group = 10; group <= 13; group++)
            if (find(ui.art, group, i) < 0) ui.paging = 0;
    if (ui.comic && ini && (ui.selection || g_motifOptions.enabled))
        ui.comic_bg = Bg_Load("ComicBG", ini, g_game->motif_dir, g_game->motif_sprites, g_game->motif_anims);
}

void MotifUI_Load(Ini *ini)
{
    char file[240], path[512];
    int version = 0;
    MotifUI_Free();
    if (Ini_SelectGroup(ini, "MugenA Extensions") < 0) return;
    Ini_GetInt(ini, "version", &version);
    if (version != 1) return;
    Ini_GetIntDef(ini, "transition.enabled", &version, 1);
    if (!version) g_titleExtras.transition_ticks = 0;
    Ini_GetIntDef(ini, "ui.font", &ui.font, 1);
    Ini_GetIntDef(ini, "online.font", &ui.online_font, -1);
    if (ui.font < 0 || ui.font >= 10 || !g_game->motif_fonts[ui.font] || strlen(g_game->motif_dir) > 260 ||
        !Ini_GetString(ini, "ui.sff", file, sizeof(file)))
        return;
    Path_Join(file, g_game->motif_dir, ui.file);
    if (Ini_GetString(ini, "online.sff", file, sizeof(file)))
        Path_Join(file, g_game->motif_dir, ui.online_file);
    Ini_GetInt(ini, "comic.bg", &ui.comic);
    Ini_GetInt(ini, "menu.wide", &ui.wide_menu);
    Ini_GetInt(ini, "versus.wide", &ui.wide_versus);
    Ini_GetInt(ini, "select.advanced", &ui.selection);
    Ini_GetInt(ini, "select.pages", &ui.paging);
    Ini_GetInt(ini, "portrait.mask", &ui.masks);
    Ini_GetInt(ini, "character.preview", &ui.actors);
    Ini_GetInt(ini, "character.palette", &ui.palette);
    Ini_GetInt(ini, "character.action", &ui.action);
    Ini_GetInt(ini, "stage.preview", &ui.stages);
    Ini_GetIntDef(ini, "reflection.period", &ui.shine, 180);
    int rows = g_game->select_info.rows, cols = g_game->select_info.columns;
    if (rows > 0 && cols > 0 && rows <= SELECT_SOLO_SIZE / cols) ui.cells = rows * cols;
    Ini_GetIntDef(ini, "grid.start", &ui.grid, 20);
    if (ui.selection && ui.cells > 0 && ui.cells <= SELECT_SOLO_SIZE && ui.grid >= 20 &&
        ui.grid <= STAGE_PANE - ui.cells && Ini_GetString(ini, "select.layout", file, sizeof(file))) {
        Path_Join(file, g_game->motif_dir, path);
        ui.selection = read_layout(path);
        if (ui.selection) {
            ui.motion = calloc(ui.cells, sizeof(*ui.motion));
            if (!ui.motion) ui.selection = 0;
        }
    } else
        ui.selection = 0;
#ifdef MUGEN_PLATFORM_ANDROID
    MotifOptions *menu = &g_motifOptions;
    Ini_GetInt(ini, "options.advanced", &ui.options);
    if (Ini_Scanf(ini, "options.rows", "%i,%i,%i,%i", &menu->center_x, &menu->center_y, &menu->spacing,
                  &menu->width) != 4 ||
        menu->width < 1 || menu->width > 4096 || menu->spacing < 1 || menu->spacing > 2048)
        ui.options = 0;
    for (int i = 0; i < 6; i++) {
        char key[32];
        sprintf(key, "options.card.%d", i + 1);
        if (Ini_Scanf(ini, key, "%i,%i", &menu->cards[i][0], &menu->cards[i][1]) != 2) ui.options = 0;
    }
#endif
    MotifUI_Reload(ini);
}

/* The engine keeps a single flat roster for selection, VS and match loading.
 * Only the visible panes are shared between pages. Allocate before loading
 * any sprites, so both the cells and their pose frames use the same indices. */
int MotifUI_ResizeRoster(Ini *select)
{
    if (!ui.paging || !MotifUI_SelectionEnabled()) return 1;
    int entries = 0;
    while (Ini_NextLine(select)) entries++;
    Ini_Rewind(select);
    if (entries <= ui.cells) return 1;
    if (entries > INT_MAX - (SELECT_PAGE_COLUMNS - 1)) return 0;
    int capacity = entries < SELECT_SOLO_SIZE ? SELECT_SOLO_SIZE : entries;
    int rows = (capacity + SELECT_PAGE_COLUMNS - 1) / SELECT_PAGE_COLUMNS;
    capacity = rows * SELECT_PAGE_COLUMNS;
    SelectCell *cells = calloc(capacity, sizeof(*cells));
    Motion *motion = calloc(capacity, sizeof(*motion));
    if (!cells || !motion) {
        free(cells);
        free(motion);
        return 0;
    }
    free(g_selectCells);
    free(ui.motion);
    g_selectInfo->cells = g_selectCells = cells;
    g_selectInfo->columns = g_selectColumns = SELECT_PAGE_COLUMNS;
    g_selectInfo->rows = g_selectRows = rows;
    ui.motion = motion;
    ui.cells = capacity;
    ui.grid = LARGE_GRID;
    return 1;
}

/* Broken entries must not generate empty pages. Keep randomselect in its
 * original order, giving real fighters priority in a full fixed grid. */
int MotifUI_FinishRoster(void)
{
    if (!ui.paging || ui.cells <= SELECT_SOLO_SIZE) return 0;
    int paged = g_game->char_count > SELECT_SOLO_SIZE;
    int random_slots = SELECT_SOLO_SIZE - g_game->char_count;
    int count = 0;
    for (int i = 0; i < ui.cells; i++) {
        SelectCell *cell = &g_selectCells[i];
        if (cell->char_index == SELECT_CELL_EMPTY) continue;
        if (cell->char_index == SELECT_CELL_RANDOM && !paged) {
            if (!random_slots) {
                cell->char_index = SELECT_CELL_EMPTY;
                continue;
            }
            random_slots--;
        }
        if (count != i) {
            if (cell->char_index >= 0) g_game->char_info[cell->char_index].cell = count;
            g_selectCells[count] = *cell;
            ui.motion[count] = ui.motion[i];
            *cell = (SelectCell){.char_index = SELECT_CELL_EMPTY};
        }
        count++;
    }
    if (paged) return count;
    g_selectInfo->rows = g_selectRows = SELECT_SOLO_SIZE / SELECT_PAGE_COLUMNS;
    ui.cells = SELECT_SOLO_SIZE;
    return 0;
}

/* Read only the requested AIR action, with a bounded list of SFF pairs.
 * The normal selection loader retains ownership of all character sprites. */
void MotifUI_Preview(Ini *def, Stream *zip, const char *dir, int cell, int *pairs)
{
    if (!ui.selection || !ui.art || !ui.actors || cell < 0 || cell >= ui.cells) return;
    Motion *motion = &ui.motion[cell];
    memset(motion, 0, sizeof(*motion));
    char file[240], path[512], action[48];
    Ini *air = NULL;
    if (Ini_GetString(def, "anim", file, sizeof(file))) {
        Str_Unquote(file);
        if (zip) {
            if (Stream_ZipLoad(zip, file)) {
                air = Ini_Parse(zip, INI_MODE_READ);
                Stream_ZipUnload(zip);
            }
        } else if (strlen(dir) < 260) {
            Path_Join(file, dir, path);
            air = Ini_Open(path);
        }
    }
    sprintf(action, "Begin Action %d", ui.action);
    if (air && Ini_SelectGroup(air, action) >= 0) {
        for (const char *line = Ini_FirstLine(air); line && motion->count < UI_PREVIEW_FRAMES;
             line = Ini_NextLine(air)) {
            Pose *pose = &motion->frames[motion->count];
            int ticks;
            if (sscanf(line, "%d ,%d ,%d ,%d ,%d", &pose->group, &pose->number, &pose->dx, &pose->dy, &ticks) !=
                    5 ||
                pose->group < 0 || pose->number < 0 || ticks == 0)
                continue;
            motion->duration += ticks > 0 && ticks <= 600 ? ticks : 60;
            pose->end = motion->duration;
            motion->count++;
            if (ticks < 0) break;
        }
    }
    if (air) Ini_Free(air);
    if (!motion->count) {
        motion->frames[0] = (Pose){0, 0, 0, 0, 1};
        motion->duration = motion->count = 1;
    }
    for (int i = 0; i < motion->count; i++) {
        Pose *pose = &motion->frames[i];
        int *p = pairs;
        while (*p != -1 && (p[0] != pose->group || p[1] != pose->number))
            p += 2;
        if (*p == -1) {
            p[0] = pose->group;
            p[1] = pose->number;
            p[2] = -1;
        }
    }
}

/* The comic tiles follow the render target. Other artwork stays on the
 * original 1280-wide canvas, except for the independently anchored corners. */
int MotifUI_WideMenu(void)
{
#ifdef MUGEN_PLATFORM_ANDROID
    return ui.wide_menu && ui.comic_bg && g_motifOptions.enabled &&
           (g_game->screen_kind == 1 || g_game->screen_kind == 3 ||
            g_game->screen_kind == SCREEN_KIND_ONLINE ||
            (g_game->screen_kind == 9 && ui.wide_versus) ||
            (g_game->screen_kind == 2 && MotifUI_SelectionEnabled())) &&
           g_game->motif_coord[0] == 1280 && g_game->motif_coord[1] == 720 &&
           g_androidWideWidth > 0;
#else
    return 0;
#endif
}

float MotifUI_Inset(void)
{
    if (!MotifUI_WideMenu() || g_game->motif_scale <= 0) return 0;
    return fmaxf(0, (g_targetWidth / (float)g_game->motif_scale - 1280) * .5f);
}

void MotifUI_TitleCorners(void)
{
    float inset=MotifUI_Inset();
    if (!inset) return;
    SpriteSet *sprites=g_game->motif_sprites;
    int index=find(sprites,1,4);
    if (index<0) return;
    float s=(float)g_game->motif_scale;
    int left=g_clipX1, right=g_clipX2;
    int mid=g_targetWidth/2;
    Gfx_SetClipRect(left,g_clipY1,mid,g_clipY2);
    Sprite_DrawAt(sprites,index,0,0,s,s);
    Gfx_SetClipRect(mid,g_clipY1,right,g_clipY2);
    Sprite_DrawAt(sprites,index,2*inset*s,0,s,s);
    Gfx_SetClipRect(left,g_clipY1,right,g_clipY2);
}

static void draw_corners(void)
{
    if (!ui.wide_menu) return;
    int left = find(ui.art, 1, 3), right = find(ui.art, 1, 4);
    if (left < 0 || right < 0) return;
    float s = (float)g_game->motif_scale;
    Sprite_DrawAt(ui.art, left, 0, 0, s, s);
    Sprite_DrawAt(ui.art, right, g_targetWidth - 380*s, 440*s, s, s);
}

/* Anchor the decorations behind the VS panels. At 16:9 their edges
 * overlap the portrait and nameplate. The loading meter uses layer 1. */
void MotifUI_Versus(void)
{
    if (!ui.wide_versus) return;
    SpriteSet *sprites = g_game->motif_sprites;
    float inset = MotifUI_Inset();
    int index = find(sprites, 4, inset > 0 ? 1 : 0);
    if (index < 0) return;
    if (inset > 0) draw_corners();
    float scale = (float)g_game->motif_scale;
    Sprite_DrawAt(sprites, index, inset * scale, 0, scale, scale);
}

static void draw_art(int group, int key, float x, float y, float width_scale, float height_scale, int alpha)
{
    int index = find(ui.art, group, key);
    if (index < 0) return;
    float s = (float)g_game->motif_scale;
    float inset=MotifUI_Inset();
    if (inset && group==1 && key==0 && find(ui.art,1,2)>=0 &&
        find(ui.art,1,3)>=0 && find(ui.art,1,4)>=0) {
        draw_corners();
        index=find(ui.art,1,2);
    }
    x+=group==35 && key==0 ? inset*2 : inset;
    if (alpha < 256)
        Sprite_DrawAlpha(ui.art, index, x * s, y * s, width_scale * s, height_scale * s, alpha, 256);
    else
        Sprite_DrawAt(ui.art, index, x * s, y * s, width_scale * s, height_scale * s);
}

void MotifUI_Art(int group, int number, float x, float y) { draw_art(group, number, x, y, 1, 1, 256); }

void MotifUI_ArtScaled(int group, int number, float x, float y, float width_scale, float height_scale)
{
    draw_art(group, number, x, y, width_scale, height_scale, 256);
}

/* Anchor to the visible frame, including the extra width of Fit device. */
void MotifUI_MenuHints(void)
{
    int index = find(ui.art, 35, 2);
    if (index < 0) return;
    float scale = (float)g_game->motif_scale;
    Sprite_DrawAt(ui.art, index, g_targetWidth - 274 * scale,
                  g_targetHeight - 74 * scale, scale, scale);
}

static void draw_text(Font *font, const char *text, float x, float y, float width, float height, int bank)
{
    if (!font || !text || !text[0] || font->size_h <= 0 || width <= 0 || height <= 0) return;
    float s = (float)g_game->motif_scale;
    float sy = height / font->size_h;
    float sx = fminf(sy, width / fmaxf(1, Font_TextWidth(text, font)));
    Font_DrawTextScaled(text, font, (x + MotifUI_Inset()) * s, (y + height * .5f) * s, sx * s, sy * s, FONT_ALIGN_CENTER, bank, 256,
                        256, 256);
}

void MotifUI_Text(const char *text, float x, float y, float width, float height, int bank)
{
    draw_text(g_game->motif_fonts[ui.font], text, x, y, width, height, bank);
}

void MotifUI_OnlineText(const char *text, float x, float y, float width, float height, int bank)
{
    Font *font = NULL;
    if (ui.online_font >= 0 && ui.online_font < (int)(sizeof(g_game->motif_fonts) / sizeof(g_game->motif_fonts[0])))
        font = g_game->motif_fonts[ui.online_font];
    draw_text(font ? font : g_game->motif_fonts[ui.font], text, x, y, width, height, bank);
}

void MotifUI_LobbyPane(int id, float x, float y)
{
    if (id >= 4) { MotifUI_Art(37, id, x, y); return; }
    int index = find(ui.art, 37, id);
    if (index < 0) return;
    float s = (float)g_game->motif_scale;
    Sprite_DrawAlpha(ui.art, index, (x + MotifUI_Inset())*s, y*s, s, s, 189, 67);
}

void MotifUI_Row(int id, float x, float y, float scale) { draw_art(33, id, x, y, scale, scale, 256); }

static int draw_online_art(int group, int number, float x, float y, float scale)
{
    int index = find(ui.online_art, group, number);
    if (index < 0) return 0;
    float s = (float)g_game->motif_scale;
    Sprite_DrawAt(ui.online_art, index, (x + MotifUI_Inset()) * s, y * s, scale * s, scale * s);
    return 1;
}

int MotifUI_OnlineTitle(void)
{
    return draw_online_art(2, 0, 492, 20, 1);
}

static int draw_online_icon(OnlineIcon icon, float x, float y, float scale)
{
    float size = icon <= ONLINE_ICON_Z ? 52 : 40;
    return draw_online_art(1, icon, x - size * scale * .5f, y - size * scale * .5f, scale);
}

int MotifUI_OnlineIcon(OnlineIcon icon, float x, float y)
{
    return draw_online_icon(icon, x, y, icon <= ONLINE_ICON_Z ? .68f : .75f);
}

void MotifUI_OnlineRow(int active, int arrows, float x, float y, float scale)
{
    float left = x - 286 * scale, top = y - 50 * scale;
    if (!draw_online_art(0, !active, left, top, scale)) {
        MotifUI_Row(active ? 2 : 3, left, top, scale);
        return;
    }
    if (active && arrows) {
        draw_online_icon(ONLINE_ICON_LEFT, x - 220 * scale, y, .75f * scale);
        draw_online_icon(ONLINE_ICON_RIGHT, x + 220 * scale, y, .75f * scale);
    }
}

void MotifUI_Meter(int level) { MotifUI_Art(34, level < 0 ? 0 : level > 20 ? 20 : level, 445, 514); }

/* Intersect a horizontal band with the polygon. A notch can split the
 * visible area, so pair sorted intersections instead of using a hull. */
static int intersections(const Pane *p, float y, float *cuts)
{
    if (!p->vertices) {
        cuts[0] = 0;
        cuts[1] = p->w;
        return 2;
    }
    int count = 0;
    for (int i = 0, j = p->vertices - 1; i < p->vertices; j = i++) {
        const int *a = p->points[i], *b = p->points[j];
        if ((a[1] > y) == (b[1] > y)) continue;
        float x = a[0] + (y - a[1]) * (b[0] - a[0]) / (b[1] - a[1]);
        int k = count++;
        while (k && cuts[k - 1] > x) {
            cuts[k] = cuts[k - 1];
            k--;
        }
        cuts[k] = x;
    }
    return count;
}

typedef void (*PaneImage)(void *data, int left, int top, int right, int bottom);

static void masked_pane(const Pane *p, PaneImage draw, void *data)
{
    float s = (float)g_game->motif_scale;
    float origin = p->x + MotifUI_Inset();
    int left = g_clipX1, top = g_clipY1, right = g_clipX2, bottom = g_clipY2;
    int bands = p->vertices ? (int)fminf(64, ceilf(p->h / 3.f)) : 1;
    for (int b = 0; b < bands; b++) {
        int y1 = (int)roundf((p->y + (float)b * p->h / bands) * s);
        int y2 = (int)roundf((p->y + (float)(b + 1) * p->h / bands) * s);
        if (y1 < top) y1 = top;
        if (y2 > bottom) y2 = bottom;
        if (y2 <= y1) continue;
        float cuts[MAX_POINTS];
        int n = intersections(p, (b + .5f) * p->h / bands, cuts);
        for (int j = 1; j < n; j += 2) {
            int x1 = (int)ceilf((origin + cuts[j - 1] + 1) * s);
            int x2 = (int)floorf((origin + cuts[j] - 1) * s);
            if (x1 < left) x1 = left;
            if (x2 > right) x2 = right;
            if (x2 <= x1) continue;
            Gfx_SetClipRect(x1, y1, x2, y2);
            draw(data, x1, y1, x2, y2);
        }
    }
    Gfx_SetClipRect(left, top, right, bottom);
}

typedef struct {
    SpriteSet *set;
    int index;
    DrawParams params;
    int clip[4];
} PaneSprite;

static void draw_clipped_sprite(void *data, int left, int top, int right, int bottom)
{
    PaneSprite *image = data;
    if (image->clip[2] > image->clip[0]) {
        if (left < image->clip[0]) left = image->clip[0];
        if (top < image->clip[1]) top = image->clip[1];
        if (right > image->clip[2]) right = image->clip[2];
        if (bottom > image->clip[3]) bottom = image->clip[3];
        if (right <= left || bottom <= top) return;
        Gfx_SetClipRect(left, top, right, bottom);
    }
    Sprite_Draw(image->set, image->index, &image->params);
}

static int thumbnail_rect(const Sprite *sp, int rect[4])
{
    rect[0] = rect[1] = 0;
    rect[2] = sp->w;
    rect[3] = sp->h;
#ifdef MUGEN_PLATFORM_ANDROID
    if (sp->thumbnail[2] < 0) return 0;
    if (sp->thumbnail[2] > 0) memcpy(rect, sp->thumbnail, sizeof(sp->thumbnail));
#endif
    return rect[2] - rect[0] > 1 && rect[3] - rect[1] > 1 && (sp->bpp > 8 || sp->pal_index >= 0);
}

static int portrait_panel(const Sprite *sp, int rect[4])
{
#ifdef MUGEN_PLATFORM_ANDROID
    if (sp->portrait[2] > 0) {
        if (rect) memcpy(rect, sp->portrait, sizeof(sp->portrait));
        return 1;
    }
#endif
    return 0;
}

/* Keep a centered portrait within the same horizontal bands used by the
 * mask. Where a corner narrows, its band limits either width or height. */
static float portrait_mask_scale(const Pane *p, float width, float height, float scale)
{
    if (!p->vertices) return scale;
    float cx = p->w * .5f, cy = p->h * .5f;
    int bands = (int)fminf(64, ceilf(p->h / 3.f));
    float band_h = (float)p->h / bands;
    for (int b = 0; b < bands; b++) {
        float cuts[MAX_POINTS];
        int n = intersections(p, (b + .5f) * band_h, cuts);
        float room = 0;
        for (int j = 1; j < n; j += 2) {
            if (cuts[j - 1] < cx && cx < cuts[j]) {
                room = fmaxf(0, fminf(cx - cuts[j - 1], cuts[j] - cx) - 1);
                break;
            }
        }
        float distance = fmaxf(0, fabsf((b + .5f) * band_h - cy) - band_h * .5f);
        scale = fminf(scale, fmaxf(2 * room / width, 2 * distance / height));
    }
    return scale;
}

static void masked_image(const Pane *p, SpriteSet *set, int index, int flip, int fit, int thumbnail, int portrait)
{
    Sprite *sp = sprite(set, index);
    if (sp->w <= 0 || sp->h <= 0) return;
    int rect[4] = {0, 0, sp->w, sp->h};
    if (thumbnail && !thumbnail_rect(sp, rect)) return;
    int sheet = (portrait || thumbnail) && portrait_panel(sp, rect);
    int portrait_fit = sheet;
    int fit_mask = 0;
    if (portrait && !sheet) {
        int visible[4];
        if (thumbnail_rect(sp, visible)) {
            float visible_width = visible[2] - visible[0], visible_height = visible[3] - visible[1];
            portrait_fit = visible_height > 1.38f * visible_width;
            /* The fill scale can crop a moderately tall sprite on a wide pane. */
            fit_mask = !portrait_fit && visible_height > visible_width &&
                       p->w * p->zoom * visible_height > 1.45f * p->h * visible_width;
            if (portrait_fit || fit_mask) memcpy(rect, visible, sizeof(rect));
        }
    }
    float s = (float)g_game->motif_scale;
    float width = rect[2] - rect[0], height = rect[3] - rect[1];
    if (width <= 0 || height <= 0) return;
    if (thumbnail && (width < .7f * height || height < .7f * width)) fit = 1;
    if (portrait_fit || fit_mask) fit = 1;
    float xscale = p->w / width, yscale = p->h / height;
    float size = fit ? fminf(xscale, yscale) : fmaxf(xscale, yscale) * p->zoom;
    if (portrait_fit) size *= .9f;
    if (fit_mask) size = portrait_mask_scale(p, width, height, size) * .98f;
    PaneSprite image = {.set = set, .index = index};
    DrawParams *dp = DrawParams_Init(&image.params);
    dp->scale_x = (flip ? -size : size) * s;
    dp->scale_y = size * s;
    float origin = p->x + MotifUI_Inset();
    dp->x = (origin + p->w * .5f) * s + (sp->x - (rect[0] + rect[2]) * .5f) * dp->scale_x;
    dp->y = (p->y + p->h * .5f) * s + (sp->y - (rect[1] + rect[3]) * .5f) * dp->scale_y;
    if (!fit) {
        dp->angle = p->angle;
        dp->shear_x = p->shear;
    }
    if (sheet) {
        float half_w = width * size * s * .5f, half_h = height * size * s * .5f;
        float cx = (origin + p->w * .5f) * s, cy = (p->y + p->h * .5f) * s;
        image.clip[0] = (int)ceilf(cx - half_w);
        image.clip[1] = (int)ceilf(cy - half_h);
        image.clip[2] = (int)floorf(cx + half_w);
        image.clip[3] = (int)floorf(cy + half_h);
    }
    masked_pane(p, draw_clipped_sprite, &image);
}

static void draw_stage_preview(const Pane *p);

static void draw_pane(int id, SpriteSet *set, int index, int flip, int focus, int ticks)
{
    Pane *pane = &ui.panes[id];
    int x = pane->x - 14, y = pane->y - 14;
    MotifUI_Art(10, id, x, y);
    if (id == STAGE_PANE) {
        draw_stage_preview(pane);
    } else if (index >= 0) {
        masked_image(pane, set, index, flip, 0, id >= ui.grid, id < 20);
    }
    draw_art(11, id, x, y, 1, 1, 162);
    if (ui.shine > 0) {
        float s = (float)g_game->motif_scale;
        float phase = (float)(ticks % ui.shine) / ui.shine;
        float inset = MotifUI_Inset();
        int a = (int)((inset + phase * g_game->motif_coord[0] * 1.4f - 90) * s);
        int b = a + (int)(42 * s);
        int left = g_clipX1, right = g_clipX2;
        if (a < left) a = left;
        if (b > right) b = right;
        if (a < b && b > (inset + pane->x) * s && a < (inset + pane->x + pane->w) * s) {
            Gfx_SetClipRect(a, g_clipY1, b, g_clipY2);
            draw_art(11, id, x, y, 1, 1, 138);
            Gfx_SetClipRect(left, g_clipY1, right, g_clipY2);
        }
    }
    if (focus >= 0) MotifUI_Art(12 + focus, id, x, y);
}

static int actor_uses_player_palette(SpriteSet *set, int palette)
{
    if (palette < 0 || !set->palettes || palette >= set->palettes->capacity) return 0;
    const KeyedArraySlot *slot = &set->palettes->slots[palette];
    if (set->version != SFF_VERSION_101)
        return slot->key1 == 1 && slot->key2 == 1;

    /* The match remaps only the banks shared with the base stance or small
     * portrait in SFF1. Idle accessories can carry independent colours. */
    int base = find(set, 0, 0);
    int icon = find(set, 9000, 0);
    return base >= 0 && (sprite(set, base)->pal_index == palette ||
                         (icon >= 0 && sprite(set, icon)->pal_index == palette));
}

static void actor(const Pane *p, int cell, int team, int ticks, int palette)
{
    Motion *motion = &ui.motion[cell];
    SpriteSet *set = g_selectCells[cell].sprites;
    if (!motion->duration || p->actor[2] <= 0 || !set) return;
    int time = ticks % motion->duration;
    float scale = 0, extent = 0;
    Pose *pose = NULL;
    int index = -1;
    for (int i = 0; i < motion->count; i++) {
        Pose *frame = &motion->frames[i];
        int key = find(set, frame->group, frame->number);
        if (key < 0) continue;
        Sprite *sp = sprite(set, key);
        int rect[4] = {0, 0, sp->w, sp->h};
        if (!thumbnail_rect(sp, rect)) {
            rect[0] = rect[1] = 0;
            rect[2] = sp->w;
            rect[3] = sp->h;
        }
        scale = fmaxf(scale, fmaxf(rect[2] - rect[0], rect[3] - rect[1]));
        /* Reserve the widest frame at the screen edge so the axis stays
         * fixed throughout the action, including when facing left. */
        extent = fmaxf(extent, (sp->x ? sp->x - rect[0] : (rect[2] - rect[0]) * .5f) - frame->dx);
        if (!pose || pose->end <= time) {
            pose = frame;
            index = key;
        }
    }
    if (!pose || scale < 1) return;
    float s = (float)g_game->motif_scale, factor = p->actor[2] / scale;
    float dir = team ? -1 : 1;
    Sprite *sp = sprite(set, index);
    int rect[4];
    int trimmed = thumbnail_rect(sp, rect);
    float ax = sp->x ? 0 : trimmed ? -(rect[0] + rect[2]) * .5f : -sp->w * .5f;
    float ay = sp->y ? 0 : trimmed ? -rect[3] : -sp->h;
    float margin = extent * factor + 5;
    float x = team ? fminf(p->actor[0], g_game->motif_coord[0] - margin) : fmaxf(p->actor[0], margin);
    /* P1, P2, the grid and the portrait can share this very sprite. */
    int original = sp->pal_index;
    if (palette && actor_uses_player_palette(set, original))
        SpriteSet_LinkPalette(set, sp, 1, palette);
    Sprite_DrawAt(set, index, (MotifUI_Inset() + x + (ax + pose->dx) * factor * dir) * s,
                  (p->actor[1] + (ay + pose->dy) * factor) * s, dir * factor * s, factor * s);
    sp->pal_index = original;
}

static void draw_team(CharselState *state, int team, int ticks)
{
    int count = 1;
    for (int i = 0; i < 2; i++) {
        CharselCursor *cursor = &state->cursors[i];
        if (cursor->team == team && cursor->count > count && cursor->count <= 4) count = cursor->count;
    }
    for (int i = 0; i < 4; i++)
        if (state->boxes[team][i].state && count < i + 1) count = i + 1;
    int first = team * 10 + count * (count - 1) / 2;
    for (int i = 0; i < count; i++) {
        CharselBox *box = &state->boxes[team][i];
        int id = first + i;
        Pane *p = &ui.panes[id];
        int cell = box->sel_cell;
        SelectCell *fighter = box->state && cell >= 0 && cell < ui.cells ? &g_selectCells[cell] : NULL;
        SpriteSet *set = fighter ? fighter->sprites : NULL;
        int face = find(set, 9000, 1);
        if (face < 0) face = find(set, 9000, 0);
        draw_pane(id, set, face, team, box->state == CHARSEL_BOX_ACTIVE ? team : -1, ticks);
        const SelectColor *color = Select_GetColor(team, i);
        if (fighter && ui.actors) {
            int palette = color->palette;
            if (!palette && ui.palette && fighter->char_index >= 0)
                palette = Select_OnlinePalette(fighter->char_index, 0, 1);
            actor(p, cell, team, ticks, palette);
        }
        MotifUI_Text(team ? "P2" : "P1", p->x + p->w * (team ? .88f : .12f), p->name[1], p->w * .23f, p->w * .12f,
                     team + 1);
        if (fighter)
            MotifUI_Text(fighter->name, p->name[0], p->name[1] - p->name[3] * .42f, p->name[2], p->name[3] * 1.22f,
                         0);
    }
    /* Draw last so a neighboring shard never covers the arrows. */
    for (int i = 0; i < count; i++) {
        int number = Select_GetColor(team, i)->number;
        if (!number || state->boxes[team][i].state != CHARSEL_BOX_ACTIVE) continue;
        Pane *p = &ui.panes[first + i];
        float k = fminf(1.12f, p->w / 184.f);
        float x = p->x + p->w * (team ? .42f : .58f), y = p->y + p->h - 24 * k;
        char label[12];
        sprintf(label, "%d", number);
        draw_art(14, team, x - 80 * k, y - 31 * k, k, k, 256);
        MotifUI_Text(label, x, y, 55 * k, 32 * k, team + 1);
    }
}

/* Load just the sprites visible in a still of the stage's background. */
static void load_stage(int stage)
{
    MotifUI_ClearStage();
    ui.last_stage = stage;
    const char *file = g_game->select_screen[stage].path;
    Ini *ini = Ini_Open(file);
    if (!ini) return;
    char path[512], dir[512], base[512], sff[240] = {0};
    int selected[2 * (STAGE_LAYERS + 1) + 1];
    int count = 0, first = 0, hires = 0;
    float camera_x = 0, camera_y = 0;
    float bg_xscale = 1, bg_yscale = 1;
    ui.stage_width = 320;
    ui.stage_height = 240;
    if (Ini_SelectGroup(ini, "StageInfo") >= 0) {
        Ini_Scanf(ini, "localcoord", "%i,%i", &ui.stage_width, &ui.stage_height);
        Ini_GetInt(ini, "hires", &hires);
        bg_xscale = bg_yscale = hires ? .5f : 1.f;
        Ini_GetFloat(ini, "xscale", &bg_xscale);
        Ini_GetFloat(ini, "yscale", &bg_yscale);
    }
    if (ui.stage_width < 1 || ui.stage_height < 1) {
        ui.stage_width = 320;
        ui.stage_height = 240;
    }
    if (Ini_SelectGroup(ini, "Camera") >= 0) {
        Ini_Scanf(ini, "startx", "%f", &camera_x);
        Ini_Scanf(ini, "starty", "%f", &camera_y);
    }
    if (Ini_SelectGroup(ini, "BGdef") >= 0) {
        Ini_GetString(ini, "spr", sff, sizeof(sff));
        if (Ini_Scanf(ini, "preview.spr", "%i,%i", selected, selected + 1) == 2 &&
            selected[0] >= 0 && selected[1] >= 0) first = 1;
        ini->group = -1;
        const char *header;
        while (count < STAGE_LAYERS && (header = Ini_NextGroup(ini))) {
            if (!Str_StartsWithI(header, "[BG ") && !Str_StartsWithI(header, "[BG]")) continue;
            const char *type = Ini_GetValue(ini, "type");
            if (!type) continue;
            int animated = _stricmp(type, "anim") == 0;
            if (!animated && _stricmp(type, "normal") && _stricmp(type, "parallax")) continue;
            PreviewLayer layer = {
                .sx = 1, .sy = 1, .masked = animated, .blend = TRANS_DEFAULT, .alpha_src = 256
            };
            float dx = 1, dy = 1;
            Ini_Scanf(ini, "start", "%f,%f", &layer.x, &layer.y);
            Ini_Scanf(ini, "delta", "%f,%f", &dx, &dy);
            Ini_Scanf(ini, "scalestart", "%f,%f", &layer.sx, &layer.sy);
            const char *trans = Ini_GetValue(ini, "trans");
            if (trans) {
                int mode = Trans_Parse(trans, &layer.alpha_dst, &layer.alpha_src);
                if (mode != TRANS_INVALID) layer.blend = mode;
                Ini_Scanf(ini, "alpha", "%i,%i", &layer.alpha_src, &layer.alpha_dst);
                if (mode == TRANS_ADD || mode == TRANS_SUB) layer.masked = 1;
            }
            Ini_Scanf(ini, "mask", "%i", &layer.masked);
            Ini_Scanf(ini, "layerno", "%i", &layer.front);
            Ini_Scanf(ini, "tile", "%i,%i", &layer.tile_x, &layer.tile_y);
            Ini_Scanf(ini, "tilespacing", "%i,%i", &layer.gap_x, &layer.gap_y);
            int group = -1, number = -1;
            if (animated) {
                int action, section = ini->group;
                if (!Ini_GetInt(ini, "actionno", &action)) continue;
                char name[40];
                snprintf(name, sizeof(name), "Begin Action %d", action);
                if (Ini_SelectGroup(ini, name) >= 0) {
                    int ax, ay;
                    for (const char *line = Ini_FirstLine(ini); line; line = Ini_NextLine(ini)) {
                        if (sscanf(line, "%i ,%i ,%i ,%i", &group, &number, &ax, &ay) == 4 &&
                            group >= 0 && number >= 0) {
                            layer.x += ax * layer.sx;
                            layer.y += ay * layer.sy;
                            break;
                        }
                        group = -1;
                    }
                }
                ini->group = section;
            } else if (Ini_Scanf(ini, "spriteno", "%i,%i", &group, &number) != 2) {
                continue;
            }
            /* Hires backgrounds use double-resolution image coordinates,
             * while localcoord and the camera are still in stage units. */
            float camera_factor = hires ? .5f : 1.f;
            layer.x = layer.x * bg_xscale - camera_x * dx * camera_factor;
            layer.y = layer.y * bg_yscale - camera_y * dy * camera_factor;
            layer.sx *= bg_xscale;
            layer.sy *= bg_yscale;
            if (group < 0 || number < 0 || !isfinite(layer.x) || !isfinite(layer.y) ||
                !(layer.sx > 0 && layer.sx <= 256) || !(layer.sy > 0 && layer.sy <= 256)) continue;
            selected[2 * (first + count)] = group;
            selected[2 * (first + count) + 1] = number;
            ui.stage_layers[count++] = layer;
        }
    }
    Ini_Free(ini);
    Str_Unquote(sff);
    if (!sff[0] || !(first + count)) return;
    selected[2 * (first + count)] = -1;
    Path_Split(file, dir, base);
    Stream *stream = Stream_OpenFile(sff, "rb");
    if (!stream && strlen(dir) + strlen(sff) + 2 <= sizeof(path)) {
        Path_Join(sff, dir, path);
        stream = Stream_OpenFile(path, "rb");
    }
    if (!stream) return;
    ui.stage = Sff_LoadSelected(stream, selected);
    Stream_Close(stream);
    if (first) ui.stage_image = find(ui.stage, selected[0], selected[1]);
    for (int i = 0; i < count; i++) {
        int index = find(ui.stage, selected[2 * (first + i)], selected[2 * (first + i) + 1]);
        if (index < 0) continue;
        PreviewLayer layer = ui.stage_layers[i];
        layer.index = index;
        ui.stage_layers[ui.stage_count++] = layer;
    }
}

typedef struct {
    float x, y, scale;
} PreviewView;

static void draw_stage_band(void *data, int left, int top, int right, int bottom)
{
    const PreviewView *view = data;
    for (int front = 0; front <= 1; front++) {
        for (int i = 0; i < ui.stage_count; i++) {
            const PreviewLayer *layer = &ui.stage_layers[i];
            if ((layer->front != 0) != front) continue;
            const Sprite *sp = sprite(ui.stage, layer->index);
            DrawParams dp;
            DrawParams_Init(&dp);
            dp.masked = layer->masked;
            DrawParams_SetBlend(layer->blend, &dp, layer->alpha_src, layer->alpha_dst);
            dp.scale_x = layer->sx * view->scale;
            dp.scale_y = layer->sy * view->scale;
            float x = view->x + layer->x * view->scale;
            float y = view->y + layer->y * view->scale;
            float x0 = x - sp->x * dp.scale_x, y0 = y - sp->y * dp.scale_y;
            float width = sp->w * dp.scale_x, height = sp->h * dp.scale_y;
            float pitch_x = fmaxf(1.f, width + layer->gap_x * dp.scale_x);
            float pitch_y = fmaxf(1.f, height + layer->gap_y * dp.scale_y);
            if (layer->tile_x == 1) x -= ceilf((x0 - left) / pitch_x) * pitch_x;
            if (layer->tile_y == 1) y -= ceilf((y0 - top) / pitch_y) * pitch_y;
            int span_x = 1 + (int)ceilf((right - left) / pitch_x);
            int span_y = 1 + (int)ceilf((bottom - top) / pitch_y);
            int tiles_x = layer->tile_x == 1 ? span_x : (int)fmaxf(1, fminf(span_x, layer->tile_x));
            int tiles_y = layer->tile_y == 1 ? span_y : (int)fmaxf(1, fminf(span_y, layer->tile_y));
            for (int row = 0; row < tiles_y; row++) {
                dp.y = y + row * pitch_y;
                float sy = dp.y - sp->y * dp.scale_y;
                if (sy >= bottom || sy + height <= top) continue;
                for (int col = 0; col < tiles_x; col++) {
                    dp.x = x + col * pitch_x;
                    float sx = dp.x - sp->x * dp.scale_x;
                    if (sx < right && sx + width > left) Sprite_Draw(ui.stage, layer->index, &dp);
                }
            }
        }
    }
}

static void draw_stage_preview(const Pane *p)
{
    if (!ui.stage) return;
    if (ui.stage_image >= 0) {
        masked_image(p, ui.stage, ui.stage_image, 0, 1, 0, 0);
        return;
    }
    /* Keep the native camera height. Wider artwork can extend into the wings
     * of the panel without magnifying or stretching the center. */
    if (!ui.stage_count) return;
    float s = (float)g_game->motif_scale;
    PreviewView view = {
        (p->x + MotifUI_Inset() + p->w * .5f) * s,
        p->y * s,
        fminf((float)p->w / ui.stage_width, (float)p->h / ui.stage_height) * s
    };
    masked_pane(p, draw_stage_band, &view);
}

static int grid_icon(SpriteSet *set)
{
    int icon = find(set, 9000, 0), alternate = find(set, 9000, 100);
    int rect[4];
    int face = find(set, 9000, 1);
    if (face >= 0 && portrait_panel(sprite(set, face), NULL)) {
        /* The skinny icons found beside this style of portrait sheet
         * can also hold several pieces. Prefer a separate face sprite. */
        if (alternate >= 0 && thumbnail_rect(sprite(set, alternate), rect) &&
            rect[2] - rect[0] >= .7f * (rect[3] - rect[1]))
            return alternate;
        int face_icon = find(set, 9000, 3);
        if (face_icon >= 0 && thumbnail_rect(sprite(set, face_icon), rect)) return face_icon;
        if (icon >= 0 && thumbnail_rect(sprite(set, icon), rect) &&
            rect[2] - rect[0] >= .7f * (rect[3] - rect[1]))
            return icon;
        return face;
    }
    int alternate_ok = alternate >= 0 && thumbnail_rect(sprite(set, alternate), rect);
    int icon_ok = icon >= 0 && thumbnail_rect(sprite(set, icon), rect);
    if (icon_ok) {
        int w = rect[2] - rect[0], h = rect[3] - rect[1];
        if (!alternate_ok || (w >= .7f * h && h >= .7f * w)) return icon;
    }
    if (alternate_ok) return alternate;
    const int fallback[][2] = {{9000, 10}, {9000, 20}, {9000, 1}, {9000, 101}, {0, 0}};
    for (int i = 0; i < (int)(sizeof(fallback) / sizeof(*fallback)); i++) {
        int index = find(set, fallback[i][0], fallback[i][1]);
        if (index >= 0 && thumbnail_rect(sprite(set, index), rect)) return index;
    }
    return -1;
}

int MotifUI_SelectionEnabled(void)
{
    return ui.art && ui.selection && g_selectColumns > 0 && g_selectRows > 0 &&
           g_selectRows <= ui.cells / g_selectColumns && ui.cells == g_selectRows * g_selectColumns;
}

int MotifUI_PaletteEnabled(void)
{
    return ui.palette && ui.actors && MotifUI_SelectionEnabled() &&
           find(ui.art, 14, 0) >= 0 && find(ui.art, 14, 1) >= 0;
}

static void draw_grid(CharselState *state, int ticks, const SelectPages *pages, int view)
{
    int dual = pages->size == SELECT_DUAL_SIZE;
    int size = pages->slots ? pages->size : ui.cells;
    int start = dual ? DUAL_GRID + view * SELECT_DUAL_SIZE : ui.grid;
    int first = pages->slots ? pages->cursor[view] / size * size : 0;
    int active = -1;
    /* Keep C/Z attached to each grid as its layout moves. The top
     * buttons share a centerline at y=110 in the bundled motif. */
    int top = ui.panes[start].y;
    if (dual)
        MotifUI_Art(16, view, 420, view ? top + 173 : top - 51);
    else if (pages->slots)
        draw_art(16, 0, 497, top - 32, .65f, .65f, 256);
    for (int slot = 0; slot < size; slot++) {
        int i = first + slot;
        int id = start + slot;
        Pane *p = &ui.panes[id];
        if (pages->slots && i >= pages->slots) {
            if (g_selectInfo->show_empty_boxes) draw_pane(id, NULL, -1, 0, -1, ticks);
            continue;
        }
        int cell = Select_IconForCell(i, ticks), focus = -1;
        int marked[2] = {0};
        for (int t = 0; t < 2; t++) {
            for (int n = 0; n < 4; n++) {
                CharselBox *box = &state->boxes[t][n];
                if (box->state == CHARSEL_BOX_NONE || box->cell != i) continue;
                int player = dual ? box->side : t;
                if (dual && player != view) continue;
                marked[player] = box->state;
                if (box->state == CHARSEL_BOX_ACTIVE || focus < 0) focus = player;
                if (g_selectCells[i].char_index >= 0 && box->sel_cell >= 0 && box->sel_cell < ui.cells)
                    cell = box->sel_cell;
            }
        }
        if (cell < 0 || cell >= ui.cells) cell = i;
        SelectCell *item = &g_selectCells[cell];
        if (item->char_index == SELECT_CELL_EMPTY && !g_selectInfo->show_empty_boxes) continue;
        SpriteSet *set = item->sprites;
        int icon = grid_icon(set);
        int flip = dual ? view : slot % g_selectColumns >= g_selectColumns / 2;
        if (dual && marked[view] == CHARSEL_BOX_ACTIVE) focus = -1;
        draw_pane(id, set, icon, flip, focus, ticks);
        if (item->char_index == SELECT_CELL_RANDOM)
            MotifUI_Text("?", p->x + p->w * .5f, p->y + p->h * .5f, p->w * .5f, p->h * .7f, 0);
        for (int t = 0; t < 2; t++) {
            if (!marked[t]) continue;
            if (dual && marked[t] == CHARSEL_BOX_ACTIVE) {
                active = id;
                continue;
            }
            const char *badge = marked[t] == CHARSEL_BOX_DONE ? (t ? "P2+" : "P1+") : (t ? "P2" : "P1");
            MotifUI_Text(badge, p->x + (t ? .78f : .22f) * p->w, p->y + p->h * .15f, p->w * .54f, p->h * .27f,
                         t + 1);
        }
    }
    /* Keep the active rim above the neighboring shards in the player grids. */
    if (active >= 0) {
        Pane *p = &ui.panes[active];
        MotifUI_Art(12 + view, active, p->x - 14, p->y - 14);
        MotifUI_Text(view ? "P2" : "P1", p->x + p->w * .5f, p->y + 4, 42, 21, view + 1);
    }
}

void MotifUI_Select(CharselState *state, int ticks, const SelectPages *pages)
{
    if (g_game->skip_draw) return;
    MotifUI_Art(1, 0, 0, 0);
    MotifUI_Art(1, 1, 0, 0);
    for (int t = 0; t < 2; t++)
        draw_team(state, t, ticks);
    draw_grid(state, ticks, pages, 0);
    if (pages->size == SELECT_DUAL_SIZE) draw_grid(state, ticks, pages, 1);
    if (!state->stage_select_shown) return;
    int stage = state->stage;
    if (stage < 0 || stage >= g_game->stage_count) stage = -1;
    if (ui.stages && stage >= 0 && stage != ui.last_stage) load_stage(stage);
    if (stage < 0 && ui.last_stage >= 0) MotifUI_ClearStage();
    int shade = find(ui.art, 15, 1);
    if (shade >= 0)
        Sprite_DrawAlpha(ui.art, shade, 0, 0, g_targetWidth / 64.f, g_targetHeight / 64.f, 125, 131);
    draw_pane(STAGE_PANE, NULL, -1, 0, 0, ticks);
    MotifUI_Art(15, 0, 340, 330);
    Pane *p = &ui.panes[STAGE_PANE];
    MotifUI_Text("STAGE", p->x + p->w * .5f, p->y + 14, 150, 26, 1);
    const char *label = stage >= 0 ? g_game->select_screen[stage].name : "RANDOM";
    MotifUI_Text(label, p->x + p->w * .5f, p->y + p->h - 14, p->w * .74f, 34, 0);
}

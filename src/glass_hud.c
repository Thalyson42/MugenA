/* Optional fight.def HUD. All drawing passes through the active
 * renderer, in the fight render target, before presentation/touch controls. */
#include "mugen.h"
#include "fight_extras.h"
#include "glass_hud.h"
#include "pausemenu.h"

#define HUD_PATH "data/MugenA/hud-v2"
static SpriteSet *art;
static int owns_art;
static struct {
    int alive, broken;
    unsigned int frame;
} state[MUGEN_MAIN_PLAYERS];

void GlassHud_Free(void)
{
    if (art && owns_art) SpriteSet_Free(art);
    owns_art = 0;
    art = NULL;
    memset(state, 0, sizeof(state));
}

/* Art and coordinates belong to the screenpack. Missing or incomplete
 * installations leave the fight.def HUD active. */
typedef struct {
    float frame_x, frame_y, hp_x, hp_y, hp_width, hp_height;
    float power_x, power_y, power_width, power_height;
    float face_x, face_y, face_width, face_height;
    float name_x, name_y, name_h, name_width, level_x, level_y, level_h;
    float player_x, player_y, spacing;
} Slot;
static Slot slots[5];

static int load_layout(Ini *ini)
{
    static const char *groups[] = {"Single","Simul 2.1","Simul 2.2","Simul 3","Simul 4"};
    for (int i=0;i<5;i++) {
        Slot *s=&slots[i];
        if (Ini_SelectGroup(ini,groups[i])<0 ||
            Ini_Scanf(ini,"frame","%f,%f",&s->frame_x,&s->frame_y)!=2 ||
            Ini_Scanf(ini,"life","%f,%f,%f,%f",&s->hp_x,&s->hp_y,&s->hp_width,&s->hp_height)!=4 ||
            Ini_Scanf(ini,"power","%f,%f,%f,%f",&s->power_x,&s->power_y,&s->power_width,&s->power_height)!=4 ||
            Ini_Scanf(ini,"face","%f,%f,%f,%f",&s->face_x,&s->face_y,&s->face_width,&s->face_height)!=4 ||
            Ini_Scanf(ini,"name","%f,%f,%f,%f",&s->name_x,&s->name_y,&s->name_h,&s->name_width)!=4 ||
            Ini_Scanf(ini,"level","%f,%f,%f",&s->level_x,&s->level_y,&s->level_h)!=3)
            return 0;
        if (i>=3 && (Ini_Scanf(ini,"player","%f,%f",&s->player_x,&s->player_y)!=2 ||
                     Ini_Scanf(ini,"spacing","%f",&s->spacing)!=1 || s->spacing<=0))
            return 0;
        if (s->hp_width<=0 || s->hp_height<=0 || s->power_width<=0 || s->power_height<=0 ||
            s->face_width<=0 || s->face_height<=0 || s->name_h<=0 || s->name_width<=0 || s->level_h<=0)
            return 0;
    }
    return 1;
}

/* The installed screenpack already owns the fight SFF. The standalone
 * HUD evaluation build instead opens and owns a separate copy. */
void GlassHud_Attach(SpriteSet *sprites, const char *dir)
{
    char path[512];
    GlassHud_Free();
    Path_Join("hud-v2.def", dir, path);
    Stream *file=Stream_OpenFile(path,"rt");
    if (!file) return;
    Ini *ini=Ini_Parse(file,INI_MODE_READ);
    Stream_Close(file);
    if (!ini) return;
    int ok=load_layout(ini);
    Ini_Free(ini);
    if (ok && sprites && KeyedArray_Find(sprites->sprites,1,7)>=0 &&
        KeyedArray_Find(sprites->sprites,2,8)>=0)
        art=sprites;
    Log_Printf("Glass HUD v2: %s\n",art ? "loaded" : "using normal motif");
}

void GlassHud_Load(void)
{
    Stream *file=Stream_OpenFile(HUD_PATH ".sff","rb");
    SpriteSet *sprites = file ? Sff_LoadStream(file) : NULL;
    if (file) Stream_Close(file);
    GlassHud_Attach(sprites, "data/MugenA/");
    if (art) owns_art=1;
    else if (sprites) SpriteSet_Free(sprites);
}

typedef struct {
    float scale, x, y, dir;
} View;

static void blit(const View *v, int group, int key, float x, float y, float sx, float sy, int mirror)
{
    int index = KeyedArray_Find(art->sprites, group, key);
    if (index < 0) return;
    Sprite_DrawAt(art, index, v->x + v->dir*x*v->scale, v->y + y*v->scale,
                  sx*v->scale*(mirror ? v->dir : 1), sy*v->scale);
}

static void tile(const View *v, int group, int key, float x, float y)
{
    blit(v, group, key, x, y, 1, 1, 1);
}

/* The name is never mirrored. Compress only when it would invade the timer. */
static void word(const View *v, const char *s, float x, float y, float height, float limit,
                 int color, int centered)
{
    int n = 0;
    while (n < sizeof(((CharData *)0)->displayname) && s[n]) n++;
    if (!n) return;
    float step = fminf(height*.83f, limit/n);
    float mid = x + (centered ? 0 : n*step*.5f);
    float sx = step/35, sy = height/42;
    for (int i=0; i<n; i++) {
        int c = (unsigned char)s[i];
        if (c == ' ') continue;
        if (c >= 'a' && c <= 'z') c -= 'a'-'A';
        if (!(c >= '0' && c <= '9') && !(c >= 'A' && c <= 'Z') && c != '+') c = '-';
        float dx = (i - (n-1)*.5f)*step - 30*sx;
        blit(v, 40+color, c, mid + v->dir*dx, y-31*sy, sx, sy, 0);
    }
}

/* Clip the character's own 9000,0 portrait (9000,1 as fallback) into
 * narrow horizontal bands. No readback or copy of GPU textures is needed. */
static void portrait(const View *v, const Slot *s, Player *p, int round_face)
{
    SpriteSet *set = p->sprites;
    if (!set || !set->sprites) return;
    int index = KeyedArray_Find(set->sprites, 9000, 0);
    if (index < 0) index = KeyedArray_Find(set->sprites, 9000, 1);
    if (index < 0) return;
    Sprite *spr = (Sprite *)(set->sprites->data + index*set->sprites->elem_size);
    if (spr->w <= 0 || spr->h <= 0) return;
    float w = s->face_width, h = s->face_height;
    float size = fmaxf(w/spr->w, h/spr->h);
    float left = s->face_x + (w-size*spr->w)*.5f;
    float top = s->face_y + (h-size*spr->h)*.35f;
    float ax = v->x + v->dir*(left+size*spr->x)*v->scale;
    float ay = v->y + (top+size*spr->y)*v->scale;
    int x1=g_clipX1, y1=g_clipY1, x2=g_clipX2, y2=g_clipY2;
    const int bands=12;
    for (int i=0;i<bands;i++) {
        float t=(i+.5f)/bands;
        /* Follow the six edges of portrait() in fight.js, inset from the bevel. */
        float r=.48f*sqrtf(1-(2*t-1)*(2*t-1));
        float lo = round_face ? .5f-r : .024f+fmaxf(.33f*(1-t/.17f),
            fmaxf(.04f*(t-.17f)/.55f, .04f+.11f*(t-.72f)/.28f));
        float hi = round_face ? .5f+r : -.024f+fminf(.33f+.67f*t/.05f,
            fminf(1-.14f*(t-.05f)/.79f, .15f+.71f*(1-t)/.16f));
        float a=v->x+v->dir*(s->face_x+w*lo)*v->scale;
        float b=v->x+v->dir*(s->face_x+w*hi)*v->scale;
        int l=(int)fmaxf(x1,fminf(a,b)), right=(int)fminf(x2,fmaxf(a,b));
        int up=(int)fmaxf(y1,v->y+(s->face_y+h*i/bands)*v->scale);
        int down=(int)fminf(y2,v->y+(s->face_y+h*(i+1)/bands)*v->scale);
        if (right<=l || down<=up) continue;
        Gfx_SetClipRect(l,up,right,down);
        Sprite_DrawAt(set,index,ax,ay,v->dir*size*v->scale,size*v->scale);
    }
    Gfx_SetClipRect(x1,y1,x2,y2);
    int film=KeyedArray_Find(art->sprites,35+(int)(s-slots),0);
    if (film>=0) Sprite_DrawAlpha(art,film,v->x+v->dir*s->face_x*v->scale,
        v->y+s->face_y*v->scale,v->dir*v->scale,v->scale,115,256);
}

static void energy(const View *v, const Slot *s, Player *p, int side)
{
    int amount=p->power_ref ? *p->power_ref : p->power;
    int max=p->power_max_ref ? *p->power_max_ref : p->power_max;
    int kind=(int)(s-slots);
    if (amount<0) amount=0;
    if (kind>=3 && KeyedArray_Find(art->sprites,60+kind,40)>=0) {
        if (max>0 && amount>0) {
            int step=amount>=max ? 40 : 1+(int)(((long long)amount*40-1)/max);
            tile(v,60+kind,step,s->power_x,s->power_y);
        }
    } else if (max>0 && amount>0) {
        float a=v->x + v->dir*s->power_x*v->scale;
        float b=a + v->dir*v->scale*s->power_width*fminf(1,(float)amount/max);
        int x1=g_clipX1, x2=g_clipX2;
        int lo=(int)fmaxf(x1,fminf(a,b)), hi=(int)fminf(x2,fmaxf(a,b));
        if (hi>lo) {
            Gfx_SetClipRect(lo,g_clipY1,hi,g_clipY2);
            tile(v,30+kind,0,s->power_x,s->power_y);
            Gfx_SetClipRect(x1,g_clipY1,x2,g_clipY2);
        }
        if (amount>=max) {
            float x=s->power_x+s->power_width-30;
            blit(v,1,2,x-v->dir*23,s->power_y+s->power_height*.5f-13,.55f,.55f,0);
        }
    }
    char number[16];
    snprintf(number,sizeof(number),"%d",amount/1000);
    word(v,number,s->level_x,s->level_y,s->level_h,kind ? 30 : 53,side+1,1);
}

static void fragments(const View *v, const Slot *s, int index, float extension)
{
    unsigned int age=g_game->frames-state[index].frame;
    if (!state[index].broken || age>=42) return;
    float t=age/42.f;
    int circular=s>=slots+3;
    for (int i=0; i<20; i++) {
        float u=(i+.5f)/20, a=2.33f+4.87f*u;
        float x=s->hp_x+(s->hp_width+extension)*(circular ? .5f+.42f*cosf(a) : u);
        float y=s->hp_y+s->hp_height*(circular ? .5f+.42f*sinf(a) : .5f);
        float spread=(i*71%101-50)*t;
        float fall=(i*37%131-42)*t+186*t*t;
        float k=(1-t)*(.53f+(i%5)*.11f);
        float spin=cosf(i+9*t);
        if (fabsf(spin)>.1f) blit(v,1,4,x+spread,y+fall,k*spin,k,1);
    }
}

/* Copy a horizontal section in original artwork units. Use the same rounded
 * boundary for neighbours, including mirrored bars at fractional scales. */
static void section(const View *v, int group, int key, float x, float y,
                    float start, float end, float offset)
{
    int left=g_clipX1, right=g_clipX2;
    float a=v->x+v->dir*start*v->scale, b=v->x+v->dir*end*v->scale;
    int lo=(int)fmaxf(left,roundf(fminf(a,b)));
    int hi=(int)fminf(right,roundf(fmaxf(a,b)));
    if (hi<=lo) return;
    Gfx_SetClipRect(lo,g_clipY1,hi,g_clipY2);
    tile(v,group,key,x+offset,y);
    Gfx_SetClipRect(left,g_clipY1,right,g_clipY2);
}

/* Keep both bevels intact. Insert glass separately inside the full and
 * depleted regions so the damage boundary moves with the new length. */
static void rail(const View *v, const Slot *s, int kind, int step, int side, float extra)
{
    int group=(step ? 20 : 10)+kind, key=step ? step : side;
    float x=step ? s->hp_x : s->frame_x, y=step ? s->hp_y : s->frame_y;
    // Use the native 20:9 drawing above 16:9. Intermediate widths remove
    // interior strips, wider targets insert strips in the same positions.
    int wide=step ? (kind ? 81 : 80) : 70+kind;
    float width=s->hp_width;
    if (extra>0 && KeyedArray_Find(art->sprites,wide,key)>=0) {
        group=wide;
        width+=160;
        extra-=160;
    }
    if (extra==0) {
        tile(v,group,key,x,y);
        return;
    }
    float from=x, offset=0;
    float fraction=step/40.f;
    float boundary=s->hp_x+16+(width-16)*fraction;
    for (int i=0;i<(step ? 2 : 1);i++) {
        // At 97.5% the empty region lies in the bevel. Keep it whole.
        float delta=extra;
        if (step && step<39) delta=i ? extra-offset : roundf(extra*fraction);
        else if (i) break;
        if (!delta) continue;
        float begin=i ? boundary+1 : s->hp_x+10;
        float end=i ? s->hp_x+width-16 : fminf(boundary-3,s->hp_x+width-18);
        if (!step) {begin=444;end=530;}
        if (end-begin<4) {
            // A nearly full bar has only the tapered end left.
            begin=boundary-24;
            end=boundary-18;
        }
        float cut=roundf((begin+end+fminf(0,delta))*.5f);
        section(v,group,key,x,y,from+offset,cut+offset,offset);
        if (delta<0) {
            from=cut-delta;
            offset+=delta;
        } else {
            from=cut;
            while (delta>0) {
                float span=fminf(delta,fmaxf(1,cut-begin));
                section(v,group,key,x,y,cut+offset,cut+offset+span,offset+span);
                offset+=span;
                delta-=span;
            }
        }
    }
    section(v,group,key,x,y,from+offset,g_targetWidth/v->scale,offset);
}

static void fighter(View v, Player *p, int index, int members, int pos)
{
    int side=index&1;
    int kind=members==1 ? 0 : members==2 ? 1+pos : members;
    const Slot *s=&slots[kind];
    float half=g_targetWidth/(2*v.scale);
    float extra=0;
    if (members>=3) {
        float last=half-100-s->hp_width*.5f;
        float pitch=fmaxf(s->spacing,(last-s->player_x)/(members-1));
        v.x+=v.dir*pitch*pos*v.scale;
    } else {
        extra=fmaxf(0,roundf(half-66-s->hp_x-s->hp_width));
    }
    rail(&v,s,kind,0,side,extra);
    int life=p->life_max>0 ? p->life : 0;
    if (life>0) {
        int step=life>=p->life_max ? 40 : 1+(int)(((long long)life*40-1)/p->life_max);
        rail(&v,s,kind,step,side,extra);
        state[index].alive=1;
        state[index].broken=0;
    } else if (state[index].alive) {
        state[index].alive=0;
        state[index].broken=1;
        state[index].frame=g_game->frames;
    }
    /* Desaturate just the portrait and its reflections, even if this
     * character shares sprite data with a living teammate. */
    PalFx gray;
    PalFx *saved=g_palFxCur;
    if (life<=0) {
        PalFx_Init(&gray,NULL);
        gray.color=0;
        g_palFxCur=&gray;
    }
    portrait(&v,s,p,members>=3);
    g_palFxCur=saved;
    if (p->data)
        word(&v,p->data->displayname,s->name_x,s->name_y,s->name_h,s->name_width,0,members>=3);
    if (life<=0) {
        float k=s->face_width/103;
        blit(&v,1,1,s->face_x+s->face_width*.5f-v.dir*42*k,s->face_y+s->face_height*.6f-24*k,k,k,0);
    } else if ((g_game->frames+index*29)%156<18) {
        tile(&v,1,5,s->face_x+s->face_width*.32f-14,s->face_y-12);
    }
    View meter=v;
    if (members==1) {
        meter.y=g_targetHeight-720*v.scale;
        tile(&meter,15,side,3,621);
    }
    energy(&meter,s,p,side);
    if (members>=3)
        blit(&v,2,index+1,s->player_x-v.dir*24,s->player_y-16,1,1,0);
    fragments(&v,s,index,extra);
}

int GlassHud_Draw(int layer)
{
    if (!art) return 0;
    if (layer!=2 || g_game->skip_draw) return 1;
    PalFx *old_fx=g_palFxCur;
    PalRemap *old_map=g_palRemapCur;
    g_palFxCur=NULL;
    g_palRemapCur=NULL;
    float scale=fminf(g_targetWidth/1280.f,g_targetHeight/720.f);
    View clock={scale,(g_targetWidth-1280*scale)*.5f,0,1};
    for (int side=0;side<2;side++) {
        int members=Fight_SideSize(side), pos=0;
        View v={scale,side ? g_targetWidth : 0,0,side ? -1 : 1};
        for (int i=side;i<MUGEN_MAIN_PLAYERS;i+=2) {
            Player *p=g_game->players[i+1];
            if (p) fighter(v,p,i,members,pos++);
            else memset(&state[i],0,sizeof(state[i]));
        }
    }
    int compact=Fight_SideSize(0)>=3 || Fight_SideSize(1)>=3;
    tile(&clock,1,compact ? 7 : 0,520,4);
    int unit=g_game->fight.time.frames_per_count;
    if (g_game->round_time<0 || unit<=0) {
        tile(&clock,1,6,610,43);
    } else {
        char digits[16];
        int seconds=g_game->round_time/unit;
        snprintf(digits,sizeof(digits),"%02d",seconds);
        word(&clock,digits,640,73,42,71,seconds<=10,1);
    }
    for (int side=0;side<2;side++) {
        for (int i=0;i<2 && i<g_game->rounds_won[side];i++)
            tile(&clock,1,3,624+(side?1:-1)*(compact ? 60+23*i : 69+24*i),86);
    }
    g_palRemapCur=old_map;
    g_palFxCur=old_fx;
    return 1;
}

/* Pause art lives in fight.def's SFF. It survives UnloadSystem and is
 * drawn directly on the paused fight, without a fullscreen dim layer. */
int GlassHud_DrawPause(const PausePanel *p)
{
    if (!art) return 0;
    int sprites[10];
    for (int i = 0; i < 10; i++) {
        sprites[i] = KeyedArray_Find(art->sprites, 50, i);
        if (sprites[i] < 0) return 0;
    }

    float scale = fminf(g_targetWidth / 1280.f, g_targetHeight / 720.f);
    float width = p->kind == PANEL_DEBUG || p->kind == PANEL_TRAINING ? 400 : 328;
    float step = p->count > 5 ? 32 : 37;
    float first = p->caption ? 76 : 50;
    float height = first + (p->count - 1) * step + 48;
    float half = width / 2;
    View v = { scale, g_targetWidth / 2.f, g_targetHeight * .458f - height * .5f * scale, 1 };
    Sprite_DrawAlpha(art, sprites[0], v.x - half * scale, v.y, width / 400 * scale,
                     height / 260 * scale, 174, 94);
    blit(&v, 50, 1, -half, 0, width / 400, height / 260, 0);
    tile(&v, 50, 4 + p->kind, -158, -18);
    if (p->caption) {
        word(&v, p->caption, 0, 43, 17, 249, 2, 1);
        if (p->kind == PANEL_DEBUG) {
            blit(&v, 50, 3, -137, 32, -1, 1, 0);
            tile(&v, 50, 3, 137, 32);
        }
    }

    for (int i = 0; i < p->count; i++) {
        float y = first + step * i;
        int selected = i == p->cursor;
        if (selected) {
            float h = step - 1;
            Sprite_DrawAlpha(art, sprites[2], v.x - (half - 6) * scale, v.y + (y - h / 2) * scale,
                             scale * (width - 12) / 390, scale * h / 36, 212, 44);
            tile(&v, 50, 3, -half + 6, y - 11);
        }
        if (p->values[i]) {
            word(&v, p->labels[i], -half + 35, y, 17, 182, selected, 0);
            word(&v, p->values[i], 100, y, 15, 136, selected ? 1 : 2, 1);
            if (selected && p->kind == PANEL_TRAINING) {
                blit(&v, 50, 3, 26, y - 9, -.8f, .8f, 0);
                blit(&v, 50, 3, 172, y - 9, .8f, .8f, 0);
            }
        } else {
            word(&v, p->labels[i], 0, y, p->kind == PANEL_TRAINING ? 17 : 19,
                 width - 68, selected, 1);
        }
    }
    tile(&v, 50, p->kind == PANEL_PAUSE || p->kind == PANEL_TRAINING ? 8 : 9, -110, height - 19);
    return 1;
}

/* In the gap between the two single-player power meters. */
int GlassHud_DrawNetwork(const char *ping, const char *loss, const char *rollback, const char *sync, int warning)
{
    if (!art) return 0;
    int pane = KeyedArray_Find(art->sprites, 50, 0);
    if (pane < 0 || KeyedArray_Find(art->sprites, 50, 1) < 0) return 0;
    float scale = fminf(g_targetWidth / 1280.f, g_targetHeight / 720.f);
    View v = {scale, g_targetWidth * .5f, g_targetHeight - 72 * scale, 1};
    PalFx *fx = g_palFxCur;
    PalRemap *map = g_palRemapCur;
    g_palFxCur = NULL;
    g_palRemapCur = NULL;
    Sprite_DrawAlpha(art, pane, v.x - 160 * scale, v.y, scale * .8f, scale * 60 / 260, 190, 66);
    blit(&v, 50, 1, -160, 0, .8f, 60.f / 260, 0);
    word(&v, ping, -72, 18, 17, 133, 0, 1);
    word(&v, loss, 72, 18, 17, 133, 0, 1);
    word(&v, rollback, -72, 41, 17, 133, 2, 1);
    word(&v, sync, 72, 41, 17, 133, warning ? 1 : 2, 1);
    g_palRemapCur = map;
    g_palFxCur = fx;
    return 1;
}

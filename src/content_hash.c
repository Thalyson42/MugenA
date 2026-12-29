/*
 * Content hashing for the online compatibility checks. Every file a fighter, stage or the shared set depends on is
 * recorded in a CdManifest (path tail, presence, hash of its bytes); the value the handshake compares is the fold of
 * that list (Cd_Aggregate). Dependencies are searched the way the loaders do.
 */
#include "mugen.h"
#include "content_hash.h"
#include "stage.h"
#include <stdio.h>
#include <string.h>
#include <cgltf.h>
#include "beu/beu_content.h"

static char s_motif_dir[0x200];
static char s_fightfx_air[0x200];

void Content_Configure(const char *motif_dir, const char *fightfx_air)
{
    snprintf(s_motif_dir, sizeof(s_motif_dir), "%s", motif_dir ? motif_dir : "");
    snprintf(s_fightfx_air, sizeof(s_fightfx_air), "%s", fightfx_air ? fightfx_air : "");
}

/* Hash of one file's bytes; *found is 0 when it cannot be read. */
static uint32_t FileHash(const char *path, int *found)
{
    unsigned char buf[4096];
    uint32_t h = 2166136261u;
    size_t n;
    FILE *f = fopen(path, "rb");
    if (!f) { *found = 0; return 0; }
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        for (size_t i = 0; i < n; ++i) { h ^= buf[i]; h *= 16777619u; }
    if (ferror(f)) *found = 0;
    fclose(f);
    *found = *found != 0;
    return h;
}

/* Looks `file` up in the loaders' directories, records it under `label`, and reports where it was found. */
static int Asset(CdManifest *m, const char *label, const char *file, const char *dir, int search,
                 int required, char *resolved)
{
    char path[1536];
    const char *roots[] = {dir, s_motif_dir, "./", "data/"};
    int count = search ? 4 : 1;
    if (search && file[0] && file[1] == ':') file += 2;
    if (!*file) { Cd_Add(m, label, "", 0, 0, required); return 0; }
    int absolute = file[0] == '/' || file[0] == '\\' || (file[0] && file[1] == ':');
    for (int i = 0; i < count; ++i) {
        const char *root = absolute && i == 0 ? "" : roots[i];
        if (!root) continue;
        size_t n = strlen(root);
        const char *slash = n && root[n-1] != '/' && root[n-1] != '\\' ? "/" : "";
        if (snprintf(path, sizeof(path), "%s%s%s", root, slash, file) >= (int)sizeof(path)) continue;
        int found = 1;
        uint32_t h = FileHash(path, &found);
        if (found) {
            if (resolved) strcpy(resolved, path);
            Cd_Add(m, label, path, h, 1, required);
            return 1;
        }
    }
    Cd_Add(m, label, file, 0, 0, required);
    return 0;
}

static void Dependency(CdManifest *m, Ini *ini, const char *key, const char *dir, int search, int required)
{
    const char *file = Ini_GetValue(ini, key);
    if (!file || !*file) return;
    Asset(m, key, file, dir, search, required, NULL);
}

static void ModelAsset(CdManifest *m, const char *label, const char *uri, const char *dir, int search)
{
    char relative[1536];
    if (!uri || !*uri || !strncmp(uri, "data:", 5)) return;
    if (strlen(uri) >= sizeof(relative)) { Cd_Add(m, label, uri, 0, 0, 1); return; }
    strcpy(relative, uri);
    cgltf_decode_uri(relative);
    Asset(m, label, relative, dir, search, 1, NULL);
}

static void StageModel(CdManifest *m, const char *file, const char *dir)
{
    char path[1536], assets[1536], label[CD_LABEL];
    if (!file || !*file) return;
    if (!Asset(m, "model", file, dir, 1, 1, path)) return;
    cgltf_options options = {0};
    cgltf_data *model = NULL;
    if (cgltf_parse_file(&options, path, &model) != cgltf_result_success) {
        Cd_Add(m, "model.parse", file, 0, 0, 1);
        return;
    }
    Path_Split(path, assets, NULL);
    for (size_t i = 0; i < model->buffers_count; ++i) {
        snprintf(label, sizeof(label), "model.buf%zu", i);
        ModelAsset(m, label, model->buffers[i].uri, assets, 0);
    }
    for (size_t i = 0; i < model->images_count; ++i) {
        snprintf(label, sizeof(label), "model.img%zu", i);
        ModelAsset(m, label, model->images[i].uri, assets, 1);
    }
    cgltf_free(model);
}

static uint32_t Finish(CdManifest *m, CdManifest *own)
{
    uint32_t h = m->missing ? 0 : Cd_Aggregate(m);
    if (!own) return h;
    *own = *m;
    return h;
}

uint32_t Content_Shared(CdManifest *out)
{
    CdManifest m;
    Cd_Clear(&m);
    Asset(&m, "common1", "data/common1.cns", "", 0, 1, NULL);
    /* Hit sparks and dust are Explods whose length comes from fightfx.air, so it is part of the simulation. */
    if (s_fightfx_air[0]) Asset(&m, "fightfx.air", s_fightfx_air, "", 0, 1, NULL);
    return Finish(&m, out);
}

uint32_t Content_Character(const char *dir, const char *def_file, int is_zip, CdManifest *out)
{
    CdManifest m;
    char def[1024];
    Cd_Clear(&m);
    if (is_zip) {
        int found = 1;
        uint32_t h = FileHash(dir, &found);
        Cd_Add(&m, "zip", dir, h, found, 1);
        if (!found) return Finish(&m, out);
        Stream *archive = Stream_OpenZip(dir, def_file);
        Ini *ini = archive ? Ini_Parse(archive, INI_MODE_READ) : NULL;
        if (ini && Ini_SelectGroup(ini, "Files") != -1) {
            const char *common = Ini_GetValue(ini, "stcommon");
            if (common && *common) {
                Stream_ZipUnload(archive);
                if (!Stream_ZipLoad(archive, common)) Dependency(&m, ini, "stcommon", NULL, 1, 1);
            }
        } else {
            Cd_Add(&m, "def", def_file, 0, 0, 1);
        }
        if (ini) Ini_Free(ini);
        if (archive) Stream_Close(archive); else Cd_Add(&m, "def", def_file, 0, 0, 1);
        return Finish(&m, out);
    }
    if (snprintf(def, sizeof(def), "%s%s", dir, def_file) >= (int)sizeof(def)) {
        Cd_Add(&m, "def", def_file, 0, 0, 1);
        return Finish(&m, out);
    }
    {
        int found = 1;
        uint32_t h = FileHash(def, &found);
        Cd_Add(&m, "def", def, h, found, 1);
        if (!found) return Finish(&m, out);
    }
    Ini *ini = Ini_Open(def);
    if (!ini) { Cd_Add(&m, "def.parse", def, 0, 0, 1); return Finish(&m, out); }
    if (Ini_SelectGroup(ini, "Files") != -1) {
        static const char *const files[] = {"cmd", "cns", "anim", "st", "sprite", "sound"};
        char key[8];
        for (size_t i = 0; i < sizeof(files)/sizeof(files[0]); ++i) Dependency(&m, ini, files[i], dir, 0, 1);
        for (int i = 0; i <= 9; ++i) { snprintf(key, sizeof(key), "st%d", i); Dependency(&m, ini, key, dir, 0, 1); }
        Dependency(&m, ini, "stcommon", dir, 1, 1);
        /* Stale ACT entries are common when the palette lives in the SFF: recorded, never required. */
        for (int i = 1; i <= 12; ++i) { snprintf(key, sizeof(key), "pal%d", i); Dependency(&m, ini, key, dir, 0, 0); }
    }
    Ini_Free(ini);
    return Finish(&m, out);
}

uint32_t Content_Stage(const char *stage, CdManifest *out)
{
    CdManifest m;
    char path[160], dir[160], sprite_dir[512];
    int found = 1;
    Cd_Clear(&m);
    snprintf(path, sizeof(path), "stages/%s", stage);
    uint32_t h = FileHash(path, &found);
    Cd_Add(&m, "def", path, h, found, 1);
    if (!found) return Finish(&m, out);
    Ini *ini = Ini_Open(path);
    if (!ini) { Cd_Add(&m, "def.parse", path, 0, 0, 1); return Finish(&m, out); }
    Path_Split(path, dir, NULL);
    if (Ini_SelectGroup(ini, "BGdef") != -1) {
        Stage_SpriteDirectory(path, Ini_GetValue(ini, "spr"), sprite_dir);
        Dependency(&m, ini, "spr", sprite_dir, 0, 1);
        const char *model = Ini_GetValue(ini, "model");
        if (model && *model) {
            StageModel(&m, model, dir);
            if (Ini_SelectGroup(ini, "Model") != -1) Dependency(&m, ini, "environment", dir, 1, 1);
        }
    }
    Ini_Free(ini);
    return Finish(&m, out);
}

uint32_t Content_Pack(const char *pack_dir, CdManifest *out)
{
    CdManifest m;
    char real[512];
    Cd_Clear(&m);
    if (pack_dir == NULL || *pack_dir == '\0') { Cd_Add(&m, "pack.def", "", 0, 0, 1); return Finish(&m, out); }
    Mugen_ResolvePath(pack_dir, real, sizeof(real));
    BeuContent_Pack(real[0] ? real : pack_dir, &m);
    return Finish(&m, out);
}

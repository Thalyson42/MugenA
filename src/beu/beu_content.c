#include "beu_content.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAX_FILES 512
#define MAX_DEPTH 4
#define REL 160

typedef struct { char rel[REL]; char full[640]; } Item;
static Item *s_items;
static int s_count;
static int s_over;

static int WantedExt(const char *name)
{
    static const char *const ext[] = { ".def", ".item", ".cns", ".cmd", ".air", ".st", ".level", ".txt" };
    size_t n = strlen(name), i;
    for (i = 0; i < sizeof(ext) / sizeof(ext[0]); ++i) {
        size_t e = strlen(ext[i]);
        if (n > e) {
            size_t k;
            for (k = 0; k < e; ++k) {
                char c = name[n - e + k];
                if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
                if (c != ext[i][k]) break;
            }
            if (k == e) return 1;
        }
    }
    return 0;
}

static void Lower(char *s) { for (; *s; ++s) if (*s >= 'A' && *s <= 'Z') *s = (char)(*s + 32); }

static void Walk(const char *full, const char *rel, int depth)
{
    DIR *d = opendir(full);
    struct dirent *e;
    if (d == NULL) return;
    while ((e = readdir(d)) != NULL) {
        char f[640], r[REL];
        struct stat st;
        if (e->d_name[0] == '.') continue;
        if (snprintf(f, sizeof f, "%s/%s", full, e->d_name) >= (int)sizeof f) continue;
        if (snprintf(r, sizeof r, "%s%s%s", rel, rel[0] ? "/" : "", e->d_name) >= (int)sizeof r) continue;
        if (stat(f, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < MAX_DEPTH) Walk(f, r, depth + 1); continue; }
        if (!WantedExt(e->d_name)) continue;
        if (s_count >= MAX_FILES) { s_over = 1; continue; }
        snprintf(s_items[s_count].rel, REL, "%s", r);
        snprintf(s_items[s_count].full, sizeof s_items[s_count].full, "%s", f);
        Lower(s_items[s_count].rel);
        ++s_count;
    }
    closedir(d);
}

static int Cmp(const void *a, const void *b) { return strcmp(((const Item *)a)->rel, ((const Item *)b)->rel); }

static uint32_t FileHash(const char *path, int *found)
{
    unsigned char buf[4096];
    uint32_t h = 2166136261u;
    size_t n, i;
    FILE *f = fopen(path, "rb");
    *found = 0;
    if (f == NULL) return 0;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
        for (i = 0; i < n; ++i) { h ^= buf[i]; h *= 16777619u; }
    *found = !ferror(f);
    fclose(f);
    return h;
}

/* The label is the end of the path, the part that tells files apart. */
static const char *Tail(const char *rel, size_t room)
{
    size_t n = strlen(rel);
    return n > room ? rel + (n - room) : rel;
}

uint32_t BeuContent_Pack(const char *root, CdManifest *m)
{
    int i, have_def = 0;
    CdManifest own;
    if (m == NULL) m = &own;
    Cd_Clear(m);
    s_items = (Item *)malloc(sizeof(Item) * MAX_FILES);
    s_count = 0;
    s_over = 0;
    if (s_items == NULL) { Cd_Add(m, "pack.def", "", 0, 0, 1); return 0; }
    Walk(root, "", 0);
    qsort(s_items, (size_t)s_count, sizeof(Item), Cmp);
    for (i = 0; i < s_count; ++i) if (!strcmp(s_items[i].rel, "pack.def")) have_def = 1;
    if (!have_def) Cd_Add(m, "pack.def", "pack.def", 0, 0, 1);
    for (i = 0; i < s_count; ++i) {
        int found;
        uint32_t h = FileHash(s_items[i].full, &found);
        Cd_Add(m, Tail(s_items[i].rel, CD_LABEL - 1), Tail(s_items[i].rel, CD_FILE - 1), h, found, 1);
    }
    free(s_items);
    s_items = NULL;
    return m->missing ? 0 : Cd_Aggregate(m);
}

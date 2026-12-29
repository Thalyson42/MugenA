#include "content_diag.h"
#include <stdio.h>
#include <string.h>

static uint32_t Fnv(uint32_t h, const void *d, size_t n)
{
    const uint8_t *p = d;
    while (n--) { h ^= *p++; h *= 16777619u; }
    return h;
}

static uint16_t LabelId(const char *label)
{
    uint32_t h = Fnv(2166136261u, label, strlen(label));
    return (uint16_t)(h ^ (h >> 16));
}

void Cd_Clear(CdManifest *m) { memset(m, 0, sizeof(*m)); }

static void Tail(char *out, size_t cap, const char *path)
{
    size_t n = strlen(path);
    if (n >= cap) path += n - (cap - 1);
    snprintf(out, cap, "%s", path);
}

void Cd_Add(CdManifest *m, const char *label, const char *file, uint32_t hash, int present, int required)
{
    CdEntry *e;
    if (required && !present && !m->missing++)
        snprintf(m->first_missing, sizeof(m->first_missing), "%s", file && *file ? file : label);
    if (m->count >= CD_MAX_ENTRIES) {               /* fold the rest into the last entry */
        e = &m->e[CD_MAX_ENTRIES - 1];
        if (!m->overflow) { snprintf(e->label, sizeof(e->label), "outros"); snprintf(e->file, sizeof(e->file), "(varios arquivos)"); e->id = LabelId(e->label); }
        m->overflow++;
        e->hash = Fnv(e->hash, &hash, sizeof(hash));
        e->present = (uint8_t)(e->present && present);
        return;
    }
    e = &m->e[m->count++];
    memset(e, 0, sizeof(*e));
    snprintf(e->label, sizeof(e->label), "%s", label);
    Tail(e->file, sizeof(e->file), file ? file : "");
    e->id = LabelId(e->label);
    e->present = (uint8_t)(present != 0);
    e->required = (uint8_t)(required != 0);
    e->hash = present ? hash : 0;
}

uint32_t Cd_Aggregate(const CdManifest *m)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < m->count; ++i) {
        const CdEntry *e = &m->e[i];
        uint32_t v[3] = {e->id, e->present, e->hash};
        h = Fnv(h, v, sizeof(v));
    }
    return h ? h : 1;
}

int Cd_Pack(const CdManifest *m, uint8_t *out, int cap)
{
    int n = 2 + m->count * CD_WIRE_ENTRY;
    if (cap < n || m->count > CD_MAX_ENTRIES) return -1;
    out[0] = (uint8_t)m->count;
    out[1] = (uint8_t)(m->overflow != 0);
    for (int i = 0; i < m->count; ++i) {
        uint8_t *p = out + 2 + i * CD_WIRE_ENTRY;
        p[0] = (uint8_t)m->e[i].id; p[1] = (uint8_t)(m->e[i].id >> 8);
        p[2] = (uint8_t)(m->e[i].present | m->e[i].required << 1);
        p[3] = (uint8_t)m->e[i].hash; p[4] = (uint8_t)(m->e[i].hash >> 8);
        p[5] = (uint8_t)(m->e[i].hash >> 16); p[6] = (uint8_t)(m->e[i].hash >> 24);
    }
    return n;
}

int Cd_Unpack(CdManifest *m, const uint8_t *in, int len)
{
    Cd_Clear(m);
    if (len < 2 || in[0] > CD_MAX_ENTRIES || len < 2 + in[0] * CD_WIRE_ENTRY) return -1;
    m->count = in[0];
    m->overflow = in[1];
    for (int i = 0; i < m->count; ++i) {
        const uint8_t *p = in + 2 + i * CD_WIRE_ENTRY;
        CdEntry *e = &m->e[i];
        e->id = (uint16_t)(p[0] | p[1] << 8);
        e->present = p[2] & 1; e->required = (p[2] >> 1) & 1;
        e->hash = (uint32_t)p[3] | (uint32_t)p[4] << 8 | (uint32_t)p[5] << 16 | (uint32_t)p[6] << 24;
        if (e->required && !e->present) m->missing++;
    }
    return 2 + m->count * CD_WIRE_ENTRY;
}

static const CdEntry *Find(const CdManifest *m, uint16_t id)
{
    for (int i = 0; i < m->count; ++i) if (m->e[i].id == id) return &m->e[i];
    return NULL;
}

/* `theirs` came over the wire: it only has ids, so names come from `mine`. */
int Cd_Describe(const CdManifest *mine, const CdManifest *theirs, char *out, size_t n)
{
    int diffs = 0;
    char first[CD_TEXT] = "";
    for (int i = 0; i < mine->count; ++i) {
        const CdEntry *a = &mine->e[i], *b = Find(theirs, a->id);
        const char *why = NULL;
        if (!b) why = "so existe neste aparelho";
        else if (!a->present && b->present) why = "ausente neste aparelho";
        else if (a->present && !b->present) why = "ausente no outro aparelho";
        else if (a->present && b->present && a->hash != b->hash) why = "conteudo diferente";
        if (!why) continue;
        if (!diffs++) snprintf(first, sizeof(first), "%s (%s): %s", a->file[0] ? a->file : a->label, a->label, why);
    }
    for (int i = 0; i < theirs->count; ++i) {
        if (Find(mine, theirs->e[i].id)) continue;
        if (!diffs++) snprintf(first, sizeof(first), "arquivo que so existe no outro aparelho");
    }
    if (!diffs) { if (n) out[0] = 0; return 0; }
    if (diffs > 1) snprintf(out, n, "%s (+%d)", first, diffs - 1);
    else snprintf(out, n, "%s", first);
    return diffs;
}

const char *Cd_EntityName(int kind)
{
    return kind == CD_ENTITY_SHARED ? "arquivos compartilhados" : kind == CD_ENTITY_STAGE ? "cenario" : kind == CD_ENTITY_CHAR ? "personagem" : kind == CD_ENTITY_PACK ? "pacote beat em up" : "conteudo";
}

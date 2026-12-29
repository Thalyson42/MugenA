#ifndef MUGEN_CONTENT_DIAG_H
#define MUGEN_CONTENT_DIAG_H
/*
 * Per-file content manifests for online compatibility checks.
 *
 * Each fighter, stage and the shared files are hashed as a list of entries (one per file). The aggregate hash that
 * the handshake compares is a fold of that list, so whenever two aggregates differ the lists differ too and the first
 * differing file can be named. The lists never travel during a normal handshake; only when a mismatch is found does
 * the guest send the list of the entity that failed (see netplay.c / net_group.c).
 */
#include <stdint.h>
#include <stddef.h>

#define CD_MAX_ENTRIES 48
#define CD_LABEL 20
#define CD_FILE 40
#define CD_WIRE_ENTRY 7             /* id16, flags8, hash32 */
#define CD_TEXT 120

enum { CD_ENTITY_SHARED = 1, CD_ENTITY_STAGE, CD_ENTITY_CHAR, CD_ENTITY_PACK };

typedef struct CdEntry {
    uint16_t id;                    /* hash of the label: how the two devices pair entries up */
    uint8_t present;                /* the file exists and was read */
    uint8_t required;               /* missing makes the whole entity unusable */
    uint32_t hash;                  /* hash of this file's bytes alone */
    char label[CD_LABEL];           /* what the file is for: "cns", "st3", "model.img2" */
    char file[CD_FILE];             /* tail of the path that was read, or declared (missing) */
} CdEntry;

typedef struct CdManifest {
    int count;
    int overflow;                   /* files beyond CD_MAX_ENTRIES were folded into the last entry */
    int missing;                    /* required entries that are not present */
    char first_missing[CD_FILE + CD_LABEL + 4];
    CdEntry e[CD_MAX_ENTRIES];
} CdManifest;

void Cd_Clear(CdManifest *m);
void Cd_Add(CdManifest *m, const char *label, const char *file, uint32_t hash, int present, int required);
/* Fold of every entry (label, presence, hash): equal manifests give equal values, any difference changes it. */
uint32_t Cd_Aggregate(const CdManifest *m);
int Cd_Pack(const CdManifest *m, uint8_t *out, int cap);
int Cd_Unpack(CdManifest *m, const uint8_t *in, int len);
/* Names the first difference ("kfm.cmd: ausente neste aparelho"); returns how many entries differ, 0 when equal. */
int Cd_Describe(const CdManifest *mine, const CdManifest *theirs, char *out, size_t n);
const char *Cd_EntityName(int kind);

#endif

#ifndef MUGEN_BEU_INI_H
#define MUGEN_BEU_INI_H
/*
 * Beat 'em up mode: a small INI reader that keeps line numbers.
 *
 * The engine's own Ini (ini.c) drops comments and blank lines, so it cannot say where a mistake is. Content of this mode
 * (pack.def, level.def, .item, [BeatEmUp] sections) goes through this reader instead, for the same syntax: "[Group]" lines,
 * "key = value" lines, ';' comments, values optionally in double quotes. Group and key names ignore case. A key may repeat
 * (spawn = ..., spawn = ...) and the order is kept. A line without '=' is kept as a bare entry (list groups such as [Players]).
 */
#include "beu_diag.h"
#include <stddef.h>

typedef struct BeuEntry {
    int line;
    char *raw;                      /* the whole line, trimmed, comment removed */
    char *key;                      /* text before the first '=' (the whole line when there is none) */
    char *value;                    /* text after it, trimmed, quotes removed ("" when there is none) */
    int has_eq;
    int used;                       /* set by BeuIni_Get*: lets a reader report keys nobody asked for */
} BeuEntry;

typedef struct BeuGroup {
    char *name;
    int line;
    int count;
    int cap;
    BeuEntry *e;
} BeuGroup;

typedef struct BeuIni {
    char file[BEU_DIAG_FILE];
    int count;
    int cap;
    BeuGroup *g;
} BeuIni;

/* Parses text (len bytes, need not be NUL-terminated). Syntax errors go to diag. Always returns a usable BeuIni. */
void BeuIni_Parse(BeuIni *ini, const char *text, size_t len, const char *file, BeuDiag *diag);
void BeuIni_Free(BeuIni *ini);

/* Case-insensitive lookups. `from` is the index to continue after (-1 to start): [Wave 1] can repeat. */
int BeuIni_FindGroup(const BeuIni *ini, const char *name, int from);
/* The first entry of the group with this key, or NULL. Marks it used. */
const BeuEntry *BeuIni_Get(BeuIni *ini, int group, const char *key);
/* Next entry of the group with this key after index `from` (-1 to start); returns its index or -1. */
int BeuIni_Next(const BeuIni *ini, int group, const char *key, int from);

/* Strict number parsing: the whole text must be a number. Return 1 on success. */
int Beu_ParseInt(const char *s, int *out);
int Beu_ParseFloat(const char *s, double *out);
/* Case-insensitive helpers (not locale dependent). */
int Beu_Stricmp(const char *a, const char *b);
/* The closest known name within edit distance 2, for "did you mean" hints; NULL when nothing is close. */
const char *Beu_Suggest(const char *name, const char *const *known);
/* Splits "a, b, c" in place: trims each piece, returns the count (at most max). */
int Beu_SplitList(char *s, char **out, int max);

#endif

#ifndef MUGEN_BEU_DIAG_H
#define MUGEN_BEU_DIAG_H
/*
 * Beat 'em up mode: diagnostics for content files (pack.def, level.def, ...).
 *
 * Without an editor, the author's only feedback is this list. Every entry names the file, the line and what was expected.
 * Pure C: no engine dependency, so the same code runs in the game and in the validator tool.
 */
#include <stddef.h>

#define BEU_DIAG_MAX 128
#define BEU_DIAG_FILE 96
#define BEU_DIAG_TEXT 200

enum { BEU_INFO = 0, BEU_WARNING = 1, BEU_ERROR = 2 };

typedef struct BeuDiagItem {
    int severity;
    int line;                       /* 1-based, 0 = the file as a whole */
    char file[BEU_DIAG_FILE];
    char text[BEU_DIAG_TEXT];
} BeuDiagItem;

typedef struct BeuDiag {
    int count;                      /* stored items (at most BEU_DIAG_MAX) */
    int dropped;                    /* items beyond BEU_DIAG_MAX */
    int errors;                     /* total, including dropped ones */
    int warnings;
    BeuDiagItem item[BEU_DIAG_MAX];
} BeuDiag;

void BeuDiag_Clear(BeuDiag *d);
void BeuDiag_Add(BeuDiag *d, int severity, const char *file, int line, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 5, 6)))
#endif
    ;
/* "file:line: error: text" (line omitted when 0). Returns the length written (snprintf style). */
int BeuDiag_Format(const BeuDiagItem *it, char *out, size_t n);

#endif

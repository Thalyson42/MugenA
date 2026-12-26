#include "beu_diag.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void BeuDiag_Clear(BeuDiag *d)
{
    memset(d, 0, sizeof *d);
}

void BeuDiag_Add(BeuDiag *d, int severity, const char *file, int line, const char *fmt, ...)
{
    BeuDiagItem *it;
    va_list ap;

    if (!d) return;
    if (severity == BEU_ERROR) d->errors++;
    else if (severity == BEU_WARNING) d->warnings++;
    if (d->count >= BEU_DIAG_MAX) {
        d->dropped++;
        return;
    }
    it = &d->item[d->count++];
    it->severity = severity;
    it->line = line;
    snprintf(it->file, sizeof it->file, "%s", file ? file : "");
    va_start(ap, fmt);
    vsnprintf(it->text, sizeof it->text, fmt, ap);
    va_end(ap);
}

int BeuDiag_Format(const BeuDiagItem *it, char *out, size_t n)
{
    static const char *const names[] = { "info", "warning", "error" };
    const char *sev = names[it->severity >= 0 && it->severity <= 2 ? it->severity : 0];
    if (it->line > 0) return snprintf(out, n, "%s:%d: %s: %s", it->file, it->line, sev, it->text);
    return snprintf(out, n, "%s: %s: %s", it->file, sev, it->text);
}

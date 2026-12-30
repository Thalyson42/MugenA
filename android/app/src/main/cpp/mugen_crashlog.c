/*
 * Crash note in mugen.log. When the process takes a fatal signal (SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL) the handler appends
 * the signal, the faulting address and a native backtrace (function name when the symbol is exported, always the pc relative
 * to its library) to mugen.log, which the app shows after a restart. The handler then lets the default action run (so Android
 * still makes its tombstone). It changes nothing else in the engine. Installed from Log_Init, right after mugen.log is opened.
 */
#define _GNU_SOURCE
#include <android/log.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>
#include <unwind.h>

#define CRASH_MAX_FRAMES 24

static int g_crash_fd = -1;
static char g_altstack[64 * 1024];

struct crash_bt {
    int n;
};

static void crash_say(const char *text)
{
    if (g_crash_fd >= 0) {
        size_t n = strlen(text);
        if (write(g_crash_fd, text, n) < 0) { /* nothing more to try */ }
    }
    __android_log_write(ANDROID_LOG_FATAL, "mugen-crash", text);
}

static void crash_describe(uintptr_t pc, const char *tag)
{
    Dl_info di;
    char line[400];
    const char *mod = "?";
    const char *sym = "";
    uintptr_t off = pc;

    if (dladdr((void *)pc, &di) && di.dli_fbase != NULL) {
        off = pc - (uintptr_t)di.dli_fbase;
        if (di.dli_fname != NULL) {
            const char *slash = strrchr(di.dli_fname, '/');
            mod = slash != NULL ? slash + 1 : di.dli_fname;
        }
        if (di.dli_sname != NULL) {
            sym = di.dli_sname;
        }
    }
    snprintf(line, sizeof line, "  %s pc %016lx %s %s\n", tag, (unsigned long)off, mod, sym);
    crash_say(line);
}

static _Unwind_Reason_Code crash_unwind(struct _Unwind_Context *ctx, void *arg)
{
    struct crash_bt *b = (struct crash_bt *)arg;
    uintptr_t pc = _Unwind_GetIP(ctx);
    char tag[16];

    if (pc == 0 || b->n >= CRASH_MAX_FRAMES) {
        return _URC_END_OF_STACK;
    }
    snprintf(tag, sizeof tag, "#%02d", b->n);
    crash_describe(pc, tag);
    b->n++;
    return _URC_NO_REASON;
}

static void crash_handler(int sig, siginfo_t *si, void *uctx)
{
    char line[200];
    struct crash_bt b = { 0 };
    uintptr_t pc = 0;

#if defined(__aarch64__)
    if (uctx != NULL) {
        pc = (uintptr_t)((ucontext_t *)uctx)->uc_mcontext.pc;
    }
#endif
    snprintf(line, sizeof line, "\nCRASH: signal %d (%s) code %d fault address %p\n", sig, strsignal(sig),
             si != NULL ? si->si_code : 0, si != NULL ? si->si_addr : NULL);
    crash_say(line);
    if (pc != 0) {
        crash_describe(pc, "at ");
    }
    _Unwind_Backtrace(crash_unwind, &b);
    crash_say("END OF CRASH NOTE\n");
    /* Leave now. Returning would re-run the fault and, behind Android's signal chain, call this handler again forever (a
     * 3 MB mugen.log and a frozen screen were the result). The cost: no tombstone, the note above is the report. */
    _exit(128 + sig);
}

void Mugen_CrashLogInstall(const char *log_path)
{
    static const int signals[] = { SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL };
    struct sigaction sa;
    stack_t ss;
    size_t i;

    g_crash_fd = open(log_path, O_WRONLY | O_APPEND);
    memset(&ss, 0, sizeof ss);
    ss.ss_sp = g_altstack;
    ss.ss_size = sizeof g_altstack;
    sigaltstack(&ss, NULL);
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = crash_handler;
    sa.sa_flags = SA_SIGINFO | SA_RESETHAND | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (i = 0; i < sizeof signals / sizeof signals[0]; ++i) {
        sigaction(signals[i], &sa, NULL);
    }
}

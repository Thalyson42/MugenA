/* Android port: JNI entry points of libmugen.so.
 *
 * P1: the library only proved that it builds, links its dependencies and loads on the device.
 * P3a: it also links the platform layer (src/platform) and runs it from the app: initPlatform (data directory,
 * stdout/stderr to logcat, error dialog hook), platformSelfTest and testError. The engine itself joins in P3b. */
#include <jni.h>
#include <stdio.h>
#include <string.h>
#include <android/log.h>
#include <png.h>
#include <lua.h>
#include <zlib.h>

#include "platform/platform.h"
#include "title_video.h"
#include "pad_menu.h"
#include "online_entry.h"

#define TAG "mugen"

extern int P3a_SelfTest(char *report, size_t cap, const char *altDir);

static JavaVM *g_vm;
static jclass g_nativeClass;        /* global reference to io.github.thalyson42.mugen.Native */
static jmethodID g_showError;       /* static void showError(String title, String text) */
static jmethodID g_padMenu, g_onlineEntry;
static jmethodID g_padCount;        /* static int padCount(): gamepads connected (P13b, D-072) */
static jmethodID g_versionName;     /* static String versionName(): the app's version, for the engine's About screen (D-079) */
static jmethodID g_chooseFolder;    /* static void chooseGameFolder(): "Choose Game Folder" of the Options menu (P15, D-078) */
static jmethodID g_openControls;    /* static void openControls(int mode): the app's Controls screen over the game (P13b, D-072, D-073) */

/* Versions of the statically linked libraries, one per line, shown by the diagnostic app. */
JNIEXPORT jstring JNICALL
Java_io_github_thalyson42_mugen_Native_libraryVersions(JNIEnv *env, jclass cls)
{
    char buf[256];
    (void)cls;
    snprintf(buf, sizeof buf, "%s\nlibpng %s\nzlib %s\n%zu-bit pointers",
             LUA_RELEASE, PNG_LIBPNG_VER_STRING, zlibVersion(), sizeof(void *) * 8);
    return (*env)->NewStringUTF(env, buf);
}

/*
 * NewStringUTF wants (modified) UTF-8 and CheckJNI aborts the process on anything else. The engine's texts carry
 * the bytes of the game's files (often Shift-JIS), so copy keeping ASCII and well-formed 2- and 3-byte sequences,
 * and turn every other byte into '?'.
 */
static void SanitizeUtf8(const char *in, char *out, size_t size)
{
    const unsigned char *s = (const unsigned char *)in;
    size_t n = 0;

    while (*s != '\0' && n + 4 < size) {
        if (*s < 0x80) {
            out[n++] = (char)*s++;
        } else if (s[0] >= 0xC2 && s[0] <= 0xDF && (s[1] & 0xC0) == 0x80) {
            out[n++] = (char)s[0];
            out[n++] = (char)s[1];
            s += 2;
        } else if ((s[0] & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 &&
                   !(s[0] == 0xE0 && s[1] < 0xA0) && !(s[0] == 0xED && s[1] >= 0xA0)) {
            out[n++] = (char)s[0];
            out[n++] = (char)s[1];
            out[n++] = (char)s[2];
            s += 3;
        } else {
            out[n++] = '?';
            ++s;
        }
    }
    out[n] = '\0';
}

/* The error hook (Mugen_SetErrorHandler): shows the text in a dialog of the app and returns when it is dismissed.
 * Runs on the engine's thread, never on the UI thread (Native.showError waits for the dialog). */
static void ErrorHandler(const char *title, const char *text)
{
    JNIEnv *env = NULL;
    int attached = 0;
    char t[256], x[0x4100];
    jstring jt, jx;

    if (g_vm == NULL || g_nativeClass == NULL || g_showError == NULL) {
        return;
    }
    if ((*g_vm)->GetEnv(g_vm, (void **)&env, JNI_VERSION_1_6) == JNI_EDETACHED) {
        if ((*g_vm)->AttachCurrentThread(g_vm, &env, NULL) != JNI_OK) {
            return;
        }
        attached = 1;
    }
    SanitizeUtf8(title, t, sizeof t);
    SanitizeUtf8(text, x, sizeof x);
    jt = (*env)->NewStringUTF(env, t);
    jx = (*env)->NewStringUTF(env, x);
    if (jt != NULL && jx != NULL) {
        (*env)->CallStaticVoidMethod(env, g_nativeClass, g_showError, jt, jx);
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionDescribe(env);
            (*env)->ExceptionClear(env);
        }
    }
    if (jt != NULL) {
        (*env)->DeleteLocalRef(env, jt);
    }
    if (jx != NULL) {
        (*env)->DeleteLocalRef(env, jx);
    }
    if (attached) {
        (*g_vm)->DetachCurrentThread(g_vm);
    }
}

/* D-005: dataDir is the app's own folder (Android/data/<package>/files, or the internal files dir as a fallback).
 * It becomes the current directory, so the engine's relative paths and mugen.log land in it. */
JNIEXPORT jboolean JNICALL
Java_io_github_thalyson42_mugen_Native_initPlatform(JNIEnv *env, jclass cls, jstring dataDir)
{
    const char *dir = (*env)->GetStringUTFChars(env, dataDir, NULL);
    int ok;
    (void)cls;

    if (dir == NULL) {
        return JNI_FALSE;
    }
    ok = Mugen_SetDataDir(dir);
    __android_log_print(ok ? ANDROID_LOG_INFO : ANDROID_LOG_ERROR, TAG, "data directory %s: %s", dir,
                        ok ? "ok" : "chdir failed");
    (*env)->ReleaseStringUTFChars(env, dataDir, dir);
    if (ok) {
        Mugen_StdioToLog(NULL);                 /* printf/fprintf(stderr) of the engine to logcat; only the first call acts */
        Mugen_SetErrorHandler(ErrorHandler);
    }
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_io_github_thalyson42_mugen_Native_platformSelfTest(JNIEnv *env, jclass cls, jstring altDir)
{
    static char report[16384];
    char safe[sizeof report];
    const char *alt = altDir != NULL ? (*env)->GetStringUTFChars(env, altDir, NULL) : NULL;
    (void)cls;

    P3a_SelfTest(report, sizeof report, alt);
    if (alt != NULL) {
        (*env)->ReleaseStringUTFChars(env, altDir, alt);
    }
    SanitizeUtf8(report, safe, sizeof safe);   /* file names of the game folder may not be UTF-8 */
    return (*env)->NewStringUTF(env, safe);
}

/* Shows the error dialog the way Error_Exit would (called from a background thread by the app's test button). */
JNIEXPORT void JNICALL
Java_io_github_thalyson42_mugen_Native_testError(JNIEnv *env, jclass cls)
{
    (void)env;
    (void)cls;
    Mugen_ShowError("M.U.G.E.N Error", "Error detected.\n\nThis is a test of the error screen (P3a).\n"
                    "Non-UTF-8 bytes are made visible: \x83\x65\x83\x58\x83\x67\n\nClipboard tail:\nCan't find file chars\\kfm\\kfm.def\n");
}

/* P3b M2: what the next SDL_main runs (MUGEN_START_ENGINE or MUGEN_START_SDL_PROBE), set before MugenActivity starts. */
JNIEXPORT void JNICALL
Java_io_github_thalyson42_mugen_Native_setStartMode(JNIEnv *env, jclass cls, jint mode)
{
    (void)env;
    (void)cls;
    Mugen_SetStartMode((int)mode);
}

/* P17 (D-095): the engine's state for the pause menu: 1 fight loop running, 2 paused, 4 debug keys allowed, 8 console open. */
extern volatile int g_androidFightFlags;
extern volatile int g_androidDebugForce;

JNIEXPORT jint JNICALL
Java_io_github_thalyson42_mugen_Native_fightFlags(JNIEnv *env, jclass cls)
{
    (void)env;
    (void)cls;
    return (jint)g_androidFightFlags;
}

/* P17 (D-095): the app's "allow debug keys" switch (works like [Debug] AllowDebugKeys = 1 without editing mugen.cfg). */
JNIEXPORT void JNICALL
Java_io_github_thalyson42_mugen_Native_setDebugForce(JNIEnv *env, jclass cls, jboolean on)
{
    (void)env;
    (void)cls;
    g_androidDebugForce = on ? 1 : 0;
}

/* The JNIEnv of the calling thread (the engine thread is already attached by SDL); NULL when there is none. */
static JNIEnv *CurrentEnv(void)
{
    JNIEnv *env = NULL;

    if (g_vm == NULL || (*g_vm)->GetEnv(g_vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) {
        return NULL;
    }
    return env;
}

/* P13b (D-072): how many gamepads Android reports (Options screen: "Joystick" rows and "Joystick Config"). 0 when unknown. */
int Mugen_AndroidPadCount(void)
{
    JNIEnv *env = CurrentEnv();
    int n = 0;

    if (env != NULL && g_nativeClass != NULL && g_padCount != NULL) {
        n = (int)(*env)->CallStaticIntMethod(env, g_nativeClass, g_padCount);
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
            n = 0;
        }
    }
    return n;
}

JNIEXPORT void JNICALL
Java_io_github_thalyson42_mugen_Native_padState(JNIEnv *env, jclass cls, jint player, jint mask)
{
    (void)env;
    (void)cls;
    AndroidPad_Publish(player, mask);
}

JNIEXPORT void JNICALL
Java_io_github_thalyson42_mugen_Native_touchState(JNIEnv *env, jclass cls, jint player, jint mask)
{
    (void)env;
    (void)cls;
    AndroidTouch_Publish(player, mask);
}

int Mugen_OnlineEntry(int kind, const char *initial, char *out, int capacity)
{
    JNIEnv *env = CurrentEnv();
    if (!env || !g_nativeClass || !g_onlineEntry) return -1;
    jstring value = (*env)->NewStringUTF(env, initial);
    jstring result = value ? (*env)->CallStaticObjectMethod(env, g_nativeClass, g_onlineEntry, kind, value) : NULL;
    if (value) (*env)->DeleteLocalRef(env, value);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return -1;
    }
    if (!result) return 0;
    const char *text = (*env)->GetStringUTFChars(env, result, NULL);
    int ok = text && *text && (int)strlen(text) < capacity;
    if (ok) strcpy(out, text);
    if (text) (*env)->ReleaseStringUTFChars(env, result, text);
    else (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, result);
    return ok ? 1 : -1;
}


int Mugen_AndroidPadMenu(PadMenu *menu, int player, int slot, int choice)
{
    JNIEnv *env = CurrentEnv();
    if (!env || !g_nativeClass || !g_padMenu) return 0;
    jobjectArray entries = (*env)->CallStaticObjectMethod(env, g_nativeClass, g_padMenu, player, slot, choice);
    if ((*env)->ExceptionCheck(env) || !entries) {
        (*env)->ExceptionClear(env);
        return 0;
    }
    int n = (*env)->GetArrayLength(env, entries);
    int ok = n > PAD_MENU_SLOTS && n <= PAD_MENU_SLOTS + PAD_CHOICES;
    for (int i = 0; ok && i < n; i++) {
        jstring entry = (*env)->GetObjectArrayElement(env, entries, i);
        const char *text = entry ? (*env)->GetStringUTFChars(env, entry, NULL) : NULL;
        if (text) {
            snprintf(menu->labels[i], PAD_LABEL, "%s", text);
            (*env)->ReleaseStringUTFChars(env, entry, text);
        } else {
            (*env)->ExceptionClear(env);
            ok = 0;
        }
        if (entry) (*env)->DeleteLocalRef(env, entry);
    }
    (*env)->DeleteLocalRef(env, entries);
    if (ok) menu->count = n - PAD_MENU_SLOTS;
    return ok;
}

/* P13b (D-072, D-073): opens the app's Controls screen over the game; the game stops until it is closed.
 * mode: 1 = only the touch controls, 2 = only the gamepad. */
void Mugen_AndroidOpenControls(int mode)
{
    JNIEnv *env = CurrentEnv();

    if (env != NULL && g_nativeClass != NULL && g_openControls != NULL) {
        (*env)->CallStaticVoidMethod(env, g_nativeClass, g_openControls, (jint)mode);
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
        }
    }
}

/* D-079: the app's version name ("0.1.0-p12"); "?" when unknown. The text stays valid (static buffer). */
const char *Mugen_AndroidVersionName(void)
{
    static char name[48] = "?";
    static int done;
    JNIEnv *env = CurrentEnv();

    if (!done && env != NULL && g_nativeClass != NULL && g_versionName != NULL) {
        jstring js = (jstring)(*env)->CallStaticObjectMethod(env, g_nativeClass, g_versionName);

        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
        } else if (js != NULL) {
            const char *u = (*env)->GetStringUTFChars(env, js, NULL);

            if (u != NULL) {
                snprintf(name, sizeof name, "%s", u);
                (*env)->ReleaseStringUTFChars(env, js, u);
                done = 1;
            }
            (*env)->DeleteLocalRef(env, js);
        }
    }
    return name;
}

/* P15 (D-078): the folder picker over the game; the app restarts when a good folder is chosen. */
void Mugen_AndroidChooseGameFolder(void)
{
    JNIEnv *env = CurrentEnv();

    if (env != NULL && g_nativeClass != NULL && g_chooseFolder != NULL) {
        (*env)->CallStaticVoidMethod(env, g_nativeClass, g_chooseFolder);
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
        }
    }
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved)
{
    JNIEnv *env = NULL;
    (void)reserved;

    g_vm = vm;
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) == JNI_OK) {
        jclass c = (*env)->FindClass(env, "io/github/thalyson42/mugen/Native");

        if (c != NULL) {
            g_nativeClass = (*env)->NewGlobalRef(env, c);
            g_showError = (*env)->GetStaticMethodID(env, c, "showError", "(Ljava/lang/String;Ljava/lang/String;)V");
            g_onlineEntry = (*env)->GetStaticMethodID(env, c, "onlineEntry", "(ILjava/lang/String;)Ljava/lang/String;");
            g_padMenu = (*env)->GetStaticMethodID(env, c, "padMenu", "(III)[Ljava/lang/String;");
            g_padCount = (*env)->GetStaticMethodID(env, c, "padCount", "()I");
            g_openControls = (*env)->GetStaticMethodID(env, c, "openControls", "(I)V");
            g_chooseFolder = (*env)->GetStaticMethodID(env, c, "chooseGameFolder", "()V");
            g_versionName = (*env)->GetStaticMethodID(env, c, "versionName", "()Ljava/lang/String;");
            if ((*env)->ExceptionCheck(env)) {
                (*env)->ExceptionClear(env);
            }
            (*env)->DeleteLocalRef(env, c);
        }
        if (g_showError == NULL) {
            (*env)->ExceptionClear(env);
        }
    }
    if (env != NULL) {
        TitleVideo_Bind(env, vm);
    }
    __android_log_print(ANDROID_LOG_INFO, TAG, "libmugen.so loaded (P3a)");
    return JNI_VERSION_1_6;
}

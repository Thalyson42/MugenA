#include "beu_fs.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define BEU_MAX_FILE (4u * 1024u * 1024u)

static void Full(const char *root, const char *path, char *out, size_t n)
{
    snprintf(out, n, "%s/%s", root, path);
}

static int StdRead(void *user, const char *path, char **data, size_t *len)
{
    char full[1024];
    FILE *f;
    long size;
    char *buf;
    Full((const char *)user, path, full, sizeof full);
    f = fopen(full, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 0 || (size_t)size > BEU_MAX_FILE || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return 0;
    }
    buf = (char *)malloc((size_t)size + 1);
    if (!buf) { fclose(f); return 0; }
    if (fread(buf, 1, (size_t)size, f) != (size_t)size) { free(buf); fclose(f); return 0; }
    fclose(f);
    buf[size] = '\0';
    *data = buf;
    *len = (size_t)size;
    return 1;
}

static int StdExists(void *user, const char *path)
{
    char full[1024];
    struct stat st;
    Full((const char *)user, path, full, sizeof full);
    return stat(full, &st) == 0 && S_ISREG(st.st_mode);
}

static int StdListDirs(void *user, const char *dir, void (*cb)(void *, const char *), void *cb_user)
{
    char full[1024];
    DIR *d;
    struct dirent *de;
    Full((const char *)user, dir, full, sizeof full);
    d = opendir(full);
    if (!d) return 0;
    while ((de = readdir(d)) != NULL) {
        char sub[1280];
        struct stat st;
        if (de->d_name[0] == '.') continue;
        snprintf(sub, sizeof sub, "%s/%s", full, de->d_name);
        if (stat(sub, &st) == 0 && S_ISDIR(st.st_mode)) cb(cb_user, de->d_name);
    }
    closedir(d);
    return 1;
}

BeuFs Beu_StdioFs(const char *root)
{
    BeuFs fs;
    fs.user = (void *)root;
    fs.read = StdRead;
    fs.exists = StdExists;
    fs.list_dirs = StdListDirs;
    return fs;
}

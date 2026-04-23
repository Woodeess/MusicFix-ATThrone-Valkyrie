/*
 * Ascension to the Throne: Valkyrie  (2008, 1C)
 * Music Stutter Fix  -  native one-byte binary patcher
 *
 * Build (MinGW-w64):
 *     gcc -O2 -s -o atthrone_music_fix.exe atthrone_music_fix.c
 *
 * Build (MSVC):
 *     cl /O2 atthrone_music_fix.c
 *
 * Usage:
 *     atthrone_music_fix.exe                         (auto-detect, apply)
 *     atthrone_music_fix.exe apply
 *     atthrone_music_fix.exe revert
 *     atthrone_music_fix.exe "path\to\your.exe" apply
 *
 * Public domain.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define PATCH_OFFSET  0x2F1406L
#define CONTEXT_OFFSET 0x2F1408L
#define CONTEXT_LEN   12
#define BACKUP_SUFFIX ".bak_musicfix"

static const unsigned char ORIG_BYTES[2]   = { 0x76, 0x04 };
static const unsigned char NEW_BYTES[2]    = { 0x72, 0x04 };
static const unsigned char CONTEXT_BYTES[CONTEXT_LEN] = {
    0x2B, 0xF8, 0xEB, 0x08, 0x2B, 0xF8,
    0x81, 0xC7, 0x40, 0xC4, 0x0A, 0x00
};

static const char *CANDIDATE_NAMES[] = {
    "ATThrone.exe",
    "AtThrone.exe",
    "atthrone.exe",
    NULL
};

static void die(const char *msg) {
    fprintf(stderr, "ERROR: %s\n", msg);
    exit(1);
}

/* read n bytes from file at offset; returns 0 on success */
static int read_at(const char *path, long off, void *buf, size_t n) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    if (fseek(f, off, SEEK_SET) != 0) { fclose(f); return -1; }
    size_t got = fread(buf, 1, n, f);
    fclose(f);
    return (got == n) ? 0 : -1;
}

static int write_at(const char *path, long off, const void *buf, size_t n) {
    FILE *f = fopen(path, "rb+");
    if (!f) return -1;
    if (fseek(f, off, SEEK_SET) != 0) { fclose(f); return -1; }
    size_t w = fwrite(buf, 1, n, f);
    fflush(f);
    fclose(f);
    return (w == n) ? 0 : -1;
}

/* Check if an exe matches our signature. Returns 1 if yes, 0 if no. */
static int matches_signature(const char *path) {
    unsigned char head[2], ctx[CONTEXT_LEN];
    if (read_at(path, PATCH_OFFSET, head, 2) != 0) return 0;
    if (read_at(path, CONTEXT_OFFSET, ctx, CONTEXT_LEN) != 0) return 0;
    int head_ok = (memcmp(head, ORIG_BYTES, 2) == 0) ||
                  (memcmp(head, NEW_BYTES,  2) == 0);
    int ctx_ok  = (memcmp(ctx, CONTEXT_BYTES, CONTEXT_LEN) == 0);
    return head_ok && ctx_ok;
}

/* Compose path = dir + "\\" + name. Buffer must be MAX_PATH. */
static void join_path(char *out, size_t outsz, const char *dir, const char *name) {
    snprintf(out, outsz, "%s\\%s", dir, name);
}

/* Get directory of this executable. */
static void exe_dir(char *out, size_t outsz) {
    GetModuleFileNameA(NULL, out, (DWORD)outsz);
    char *bs = strrchr(out, '\\');
    if (bs) *bs = '\0';
}

/* Try to auto-detect target EXE. Writes path into `out`. Returns 1 on success. */
static int find_target(char *out, size_t outsz) {
    char dir[MAX_PATH];
    exe_dir(dir, sizeof dir);

    /* 1) Well-known candidate names */
    for (int i = 0; CANDIDATE_NAMES[i]; i++) {
        char p[MAX_PATH];
        join_path(p, sizeof p, dir, CANDIDATE_NAMES[i]);
        DWORD a = GetFileAttributesA(p);
        if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY)) {
            strncpy(out, p, outsz);
            return 1;
        }
    }

    /* 2) Any .exe in our directory that matches the signature, skipping self */
    char self[MAX_PATH];
    GetModuleFileNameA(NULL, self, sizeof self);

    char pattern[MAX_PATH];
    join_path(pattern, sizeof pattern, dir, "*.exe");

    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int found = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        char p[MAX_PATH];
        join_path(p, sizeof p, dir, fd.cFileName);
        /* skip self */
        if (_stricmp(p, self) == 0) continue;
        if (matches_signature(p)) {
            strncpy(out, p, outsz);
            found = 1;
            break;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return found;
}

static void do_apply(const char *exe) {
    unsigned char head[2];
    if (read_at(exe, PATCH_OFFSET, head, 2) != 0) die("cannot read EXE");
    if (memcmp(head, NEW_BYTES, 2) == 0) {
        printf("Already patched. Nothing to do.\n");
        return;
    }
    if (memcmp(head, ORIG_BYTES, 2) != 0) {
        die("unexpected bytes at patch site; refusing to write");
    }
    /* write backup next to exe if absent */
    char bak[MAX_PATH];
    snprintf(bak, sizeof bak, "%s%s", exe, BACKUP_SUFFIX);
    DWORD a = GetFileAttributesA(bak);
    if (a == INVALID_FILE_ATTRIBUTES) {
        FILE *f = fopen(bak, "wb");
        if (!f) die("cannot write backup file");
        fwrite(head, 1, 2, f);
        fclose(f);
        printf("Backup: %s\n", bak);
    }
    if (write_at(exe, PATCH_OFFSET, NEW_BYTES, 2) != 0) die("cannot write EXE");
    printf("PATCHED: 76 04 -> 72 04 at file offset 0x%lX\n", PATCH_OFFSET);
    printf("Music stutter fix applied. Enjoy the soundtrack.\n");
}

static void do_revert(const char *exe) {
    unsigned char head[2];
    if (read_at(exe, PATCH_OFFSET, head, 2) != 0) die("cannot read EXE");
    if (memcmp(head, ORIG_BYTES, 2) == 0) {
        printf("Not patched (nothing to revert).\n");
        return;
    }
    /* try backup */
    char bak[MAX_PATH];
    snprintf(bak, sizeof bak, "%s%s", exe, BACKUP_SUFFIX);
    unsigned char restore[2];
    FILE *bf = fopen(bak, "rb");
    if (bf) {
        size_t got = fread(restore, 1, 2, bf);
        fclose(bf);
        if (got != 2) { restore[0] = ORIG_BYTES[0]; restore[1] = ORIG_BYTES[1]; }
    } else {
        restore[0] = ORIG_BYTES[0]; restore[1] = ORIG_BYTES[1];
    }
    if (write_at(exe, PATCH_OFFSET, restore, 2) != 0) die("cannot write EXE");
    printf("REVERTED at file offset 0x%lX\n", PATCH_OFFSET);
}

int main(int argc, char **argv) {
    const char *mode = "apply";
    const char *target = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "apply") == 0 || strcmp(argv[i], "revert") == 0) {
            mode = argv[i];
        } else {
            /* assume path */
            target = argv[i];
        }
    }

    char auto_path[MAX_PATH];
    if (!target) {
        if (!find_target(auto_path, sizeof auto_path)) {
            fprintf(stderr,
                "No target EXE found next to this program.\n"
                "Put athrone_music_fix.exe in the same folder as your\n"
                "game's EXE (usually ATThrone.exe) and run it again,\n"
                "or pass the path explicitly:\n"
                "    athrone_music_fix.exe \"C:\\path\\to\\your.exe\" apply\n");
            return 1;
        }
        target = auto_path;
    }

    printf("Target EXE: %s\n", target);

    if (!matches_signature(target)) {
        die("signature mismatch: this EXE version is not supported");
    }
    printf("Signature OK.\n");

    if (strcmp(mode, "apply") == 0)  do_apply(target);
    else if (strcmp(mode, "revert") == 0) do_revert(target);
    else die("unknown mode (use apply or revert)");

    return 0;
}

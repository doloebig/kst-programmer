/* KST-Servo-Programmer. Baut auf rcbench von Julian Wingert auf
 * (https://github.com/subtilitas/rcbench). MIT-Lizenz, siehe LICENSE. */
#include "store.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define F_MARK  "OFFEN.DAT"
#define F_SETUP "SETUP.DAT"
void (*store_written)(void);
static char s_dir[64];
static char s_buf[KST_FILE_MAX + 1];

static void path(char *out, size_t n, const char *name) { snprintf(out, n, "%s/%s", s_dir, name); }

void store_init(const char *dir)
{
    snprintf(s_dir, sizeof(s_dir), "%s", dir);
    (void)mkdir(s_dir, 0777);
}

static size_t get(const char *name)
{
    char p[128];
    path(p, sizeof(p), name);
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    const size_t n = fread(s_buf, 1, sizeof(s_buf), f);
    fclose(f);
    return n;
}

static bool put(const char *name, const char *data, size_t n)
{
    char p[128];
    path(p, sizeof(p), name);
    FILE *f = fopen(p, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, n, f) == n && fflush(f) == 0 && fsync(fileno(f)) == 0;
    ok = fclose(f) == 0 && ok;
    if (store_written) store_written();
    return ok;
}

static bool is_servo_file(const char *n)
{
    const size_t l = strlen(n);
    return l > 4 && l < STORE_NAME && n[0] != '.' && strcasecmp(n + l - 4, ".TXT") == 0
           && strcasecmp(n, "KST.TXT") != 0;
}

/* Die laufende Nummer am Ende des Namens, -1 ohne. */
static int number(const char *n)
{
    if (strncasecmp(n, "KST", 3) != 0 && strncasecmp(n, "BAK", 3) != 0) return -1;
    char *e;
    const long v = strtol(n + 3, &e, 10);
    return e != n + 3 && *e == '.' ? (int)v : -1;
}

static int cmp(const void *a, const void *b)
{
    const int x = number(a), y = number(b);
    return x != y ? (x < y ? 1 : -1) : strcasecmp(a, b);
}

/* Behält bei mehr als max Dateien die neuesten. */
int store_list(char (*names)[STORE_NAME], int max)
{
    DIR *d = opendir(s_dir);
    int n = 0;
    if (!d) return 0;
    for (struct dirent *e; (e = readdir(d)) != NULL;) {
        if (!is_servo_file(e->d_name)) continue;
        char t[STORE_NAME] = {0};
        memcpy(t, e->d_name, strlen(e->d_name));   /* Länge geprüft */
        int at = n;
        if (n == max) {
            at = 0;
            for (int i = 1; i < n; ++i) if (cmp(names[i], names[at]) > 0) at = i;
            if (cmp(t, names[at]) >= 0) continue;
        } else {
            n++;
        }
        memcpy(names[at], t, sizeof(t));
    }
    closedir(d);
    qsort(names, (size_t)n, STORE_NAME, cmp);
    return n;
}

bool store_load(const char *name, kst_file_t *out)
{
    const size_t n = get(name);
    return n > 0 && n <= KST_FILE_MAX && kst_file_parse(s_buf, n, out, NULL) == KST_FILE_OK;
}

bool store_save(const kst_image_t *img, bool backup, char name[STORE_NAME])
{
    static kst_file_t check;
    char newest[1][STORE_NAME];
    const int no = store_list(newest, 1) ? number(newest[0]) + 1 : 1;

    snprintf(name, STORE_NAME, "%s%03d.TXT", backup ? "BAK" : "KST", no < 1 ? 1 : no);
    const size_t n = kst_file_format(img, KST_TYPE_NONE, s_buf, sizeof(s_buf));
    if (n == 0 || !put(name, s_buf, n)) return false;
    /* Zurücklesen: nur ein lesbares Backup ist ein Backup. */
    return store_load(name, &check) && check.kind == KST_FILE_VERIFIED
           && memcmp(check.image.r, img->r, sizeof(img->r)) == 0;
}

bool store_mark(const char *name) { return put(F_MARK, name, strlen(name)); }

void store_unmark(void)
{
    char p[128];
    path(p, sizeof(p), F_MARK);
    if (unlink(p) == 0 && store_written) store_written();
}

bool store_marked(char name[STORE_NAME])
{
    const size_t n = get(F_MARK);
    if (n == 0 || n >= STORE_NAME) return false;
    memcpy(name, s_buf, n);
    name[n] = 0;
    return true;
}

bool store_get_switch(void) { return get(F_SETUP) > 0 && s_buf[0] == 'A'; }
bool store_set_switch(bool on) { return put(F_SETUP, on ? "A" : "H", 1); }

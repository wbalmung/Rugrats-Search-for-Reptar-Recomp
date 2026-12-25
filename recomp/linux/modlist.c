/* The Mods page's list for the Linux launcher (installer.c): the game's own mod reader (runtime/mods.c), so both accept
   the same files, plus what launcher.py's list_mods / check_mod_files / mod_conflicts / add_mod / remove_mod do.
   Built with -ffunction-sections + --gc-sections: the parts of mods.c that need the running game are dropped. */
#define MODS_LIST_ONLY 1
#pragma clang diagnostic ignored "-Wunused-function"
#include "mods.c"
#include <errno.h>
#include <ftw.h>
#include <sys/stat.h>
#include <unistd.h>
#include "modlist.h"
#include "miniz.h"

/* what mods.c expects of the game */
void rt_logf(const char *fmt, ...) { (void)fmt; }
long region_addr(long usa_off) { return usa_off; }
int hooks_level;

#define DISC_SEC 2352
static FILE *disc_f;
static char gdir[1024], gini[1100];
static MlMod view[MAX_MODS];
static struct { char (*name)[40]; int n; } tex[MAX_MODS];   /* each mod's picture names, sorted */

int cd_disc_read(uint32_t lba, uint8_t *out) {
    return disc_f && !fseeko(disc_f, (off_t)lba * DISC_SEC, SEEK_SET) && fread(out, 1, DISC_SEC, disc_f) == DISC_SEC;
}
uint32_t cd_disc_sectors(void) { return 0; }

static int is_tex_name(const char *s) {   /* 16 hex digits, maybe - and 16 more, .png */
    size_t n = strlen(s);
    if ((n != 20 && n != 37) || strcasecmp(s + n - 4, ".png")) return 0;
    for (size_t i = 0; i < n - 4; i++) if (i == 16 ? s[i] != '-' : !isxdigit((unsigned char)s[i])) return 0;
    return 1;
}
static int tex_one(const char *name, int is_dir, void *ud) {
    int i = *(int *)ud;
    size_t n = strlen(name);
    if (is_dir || n < 4 || strcasecmp(name + n - 4, ".png")) return 1;
    if (!is_tex_name(name)) { view[i].tex_bad++; return 1; }
    if (tex[i].n % 1024 == 0) {
        void *p = realloc(tex[i].name, sizeof *tex[i].name * (size_t)(tex[i].n + 1024));
        if (!p) return 0;
        tex[i].name = p;
    }
    char *d = tex[i].name[tex[i].n++];
    size_t k = 0;
    for (; name[k]; k++) d[k] = (char)tolower((unsigned char)name[k]);
    d[k] = 0;
    return 1;
}
static int name_order(const void *a, const void *b) { return strcmp(a, b); }

#define BAD(...) do { snprintf(m->err, sizeof m->err, __VA_ARGS__); m->enabled = m->live = 0; return; } while (0)
/* the checks the game makes when it starts (make_repl), without keeping the files */
static void check_files(int i) {
    Mod *m = &mods[i];
    for (int k = 0; k < m->nfiles; k++) {
        const ModFile *mf = &m->files[k];
        char path[1400];
        snprintf(path, sizeof path, "%s/%s/%s", mod_dir, m->id, mf->src);
        for (char *c = path; *c; c++) if (*c == '\\') *c = '/';
        FILE *f = fopen(path, "rb");
        if (!f) BAD("line %d: %s: file not found", mf->line, mf->src);
        fseeko(f, 0, SEEK_END);
        long long n = ftello(f);
        uint8_t head[4] = { 0 }, foot[12] = { 0 };
        rewind(f);
        if (fread(head, 1, 4, f) == 4 && n >= 19 && !fseeko(f, n - 12, SEEK_SET) && fread(foot, 1, 12, f) != 12) foot[0] = 0;
        fclose(f);
        if (!n_iso) continue;   /* no disc to look at: the game checks it */
        const IsoFile *d = iso_find(mf->disc);
        if (!d) BAD("line %d: no file %s on the disc", mf->line, mf->disc);
        if (d->stream && mf->patch) BAD("line %d: %s is a streamed file (movie/audio): use [files] with raw sectors", mf->line, mf->disc);
        if (d->stream && (n <= 0 || (n % 2352 && n % 2336) || n > (long long)MAX_STREAM_FILE))
            BAD("line %d: %s is a streamed file: give raw sectors (2352 or 2336 bytes each), up to 512 MB", mf->line, mf->disc);
        if (!d->stream && n > (long long)MAX_DATA_FILE) BAD("line %d: %s: file too big", mf->line, mf->src);
        if (!mf->patch) continue;
        if (n < 19 || memcmp(head, "BPS1", 4)) BAD("line %d: %s: not a BPS patch", mf->line, mf->src);
        uint8_t *orig = read_disc_file(d);
        uint32_t want;
        memcpy(&want, foot, 4);
        const int same = orig && crc32_buf(orig, d->size) == want;
        free(orig);
        if (!same) BAD("line %d: %s: the patch is for a different version of this file", mf->line, mf->src);
    }
}

static void add_kind(char *out, size_t n, int k, const char *what) {
    size_t l = strlen(out);
    if (k >= 0) snprintf(out + l, n - l, "%s%d %s%s", l ? ", " : "", k, what, k == 1 ? "" : "s");
}
static int wsize(int op) { return op == OP_W8 || op == OP_ADD8 ? 1 : op == OP_W16 || op == OP_ADD16 ? 2 : op == OP_W32 ? 4 : 0; }

int ml_load(const char *game, const char *ini, const char *disc) {
    for (int i = 0; i < MAX_MODS; i++) { free(tex[i].name); tex[i].name = NULL; tex[i].n = 0; }
    for (int i = 0; i < n_mods; i++) free_mod(&mods[i]);
    memset(mods, 0, sizeof mods);
    memset(view, 0, sizeof view);
    n_mods = n_iso = 0;
    snprintf(gdir, sizeof gdir, "%s", game);
    snprintf(gini, sizeof gini, "%s", ini);
    mods_init(gdir, gini);
    int files = 0;
    for (int i = 0; i < n_mods; i++) files += mods[i].nfiles;
    if (files && disc && (disc_f = fopen(disc, "rb"))) {
        uint8_t pvd[DISC_SEC];
        if (!iso) iso = calloc(2048, sizeof *iso);
        else memset(iso, 0, 2048 * sizeof *iso);
        if (iso && cd_disc_read(16, pvd) && !memcmp(pvd + 25, "CD001", 5)) {
            uint32_t rl, rs;
            memcpy(&rl, pvd + 24 + 156 + 2, 4);
            memcpy(&rs, pvd + 24 + 156 + 10, 4);
            iso_walk(rl, rs, "", 0);
        }
    }
    for (int i = 0; i < n_mods; i++) {
        Mod *m = &mods[i];
        MlMod *v = &view[i];
        char td[1400];
        if (!m->err[0] && m->texdir[0]) {
            snprintf(td, sizeof td, "%s/%s/%s", mod_dir, m->id, m->texdir);
            for (char *c = td; *c; c++) if (*c == '\\') *c = '/';
            if (plat_list_dir(td, tex_one, &i) < 0) {
                snprintf(m->err, sizeof m->err, "texture folder %s not found", m->texdir);
                m->enabled = m->live = 0;
            } else if (tex[i].n) qsort(tex[i].name, (size_t)tex[i].n, sizeof *tex[i].name, name_order);
        }
        if (!m->err[0]) check_files(i);
        v->id = m->id; v->name = mods_name(i); v->version = m->version; v->author = m->author; v->desc = m->desc;
        v->err = m->err; v->on = m->enabled;
        if (m->err[0]) { snprintf(v->what, sizeof v->what, "Not loaded: %s", m->err); continue; }
        add_kind(v->what, sizeof v->what, m->texdir[0] ? tex[i].n : -1, "texture");
        add_kind(v->what, sizeof v->what, m->nfiles ? m->nfiles : -1, "file");
        add_kind(v->what, sizeof v->what, m->ntext ? m->ntext : -1, "text");
        add_kind(v->what, sizeof v->what, m->n_ram ? m->n_ram : -1, "RAM write");
        add_kind(v->what, sizeof v->what, m->n_gs ? m->n_gs : -1, "GameShark code");
        if (!v->what[0]) snprintf(v->what, sizeof v->what, "empty");
        if (v->tex_bad) {
            size_t l = strlen(v->what);
            snprintf(v->what + l, sizeof v->what - l, " (%d .png with a wrong name ignored)", v->tex_bad);
        }
    }
    if (disc_f) { fclose(disc_f); disc_f = NULL; }
    return n_mods;
}
const MlMod *ml_get(int i) { return i >= 0 && i < n_mods ? &view[i] : NULL; }

/* enabled mods that write the same memory, replace the same disc file or the same pictures: the later one wins */
void ml_conflicts(char *out, size_t n) {
    out[0] = 0;
    for (int b = 1; b < n_mods; b++) {
        if (!mods[b].enabled) continue;
        for (int a = 0; a < b; a++) {
            const Mod *x = &mods[a], *y = &mods[b];
            int same = 0, mem = 0;
            if (!x->enabled) continue;
            for (int i = 0, j = 0; i < tex[a].n && j < tex[b].n;) {
                int c = strcmp(tex[a].name[i], tex[b].name[j]);
                if (!c) { same++; i++; j++; } else if (c < 0) i++; else j++;
            }
            size_t l = strlen(out);
            if (same) snprintf(out + l, n - l, "%s'%s' and '%s' both replace %d texture%s; '%s' wins (later in the list).",
                               l ? "\n" : "", y->id, x->id, same, same == 1 ? "" : "s", y->id);
            for (int i = 0; i < x->nfiles; i++) for (int j = 0; j < y->nfiles; j++) if (!strcmp(x->files[i].disc, y->files[j].disc)) {
                l = strlen(out);
                snprintf(out + l, n - l, "%s'%s' and '%s' both replace %s; '%s' wins (later in the list).", l ? "\n" : "",
                         y->id, x->id, y->files[j].disc, y->id);
            }
            for (int i = 0; i < x->nops && !mem; i++) for (int j = 0; j < y->nops && !mem; j++) {
                const ModOp *p = &x->ops[i], *q = &y->ops[j];
                mem = wsize(p->op) && wsize(q->op) && p->addr < q->addr + (uint32_t)wsize(q->op) && q->addr < p->addr + (uint32_t)wsize(p->op);
            }
            l = strlen(out);
            if (mem) snprintf(out + l, n - l, "%s'%s' and '%s' write the same memory; '%s' wins (later in the list).", l ? "\n" : "",
                              y->id, x->id, y->id);
        }
    }
}

/* order[]: list positions in the new order, on[]: their switches; written to [mods] enabled */
static int save_ids(const char *list) { return plat_ini_set(gini, "mods", "enabled", list); }
int ml_save(const int *order, const int *on, int n) {
    char l[4096] = "";
    for (int i = 0; i < n; i++) if (on[i]) {
        size_t k = strlen(l);
        snprintf(l + k, sizeof l - k, "%s%s", k ? "," : "", mods[order[i]].id);
    }
    return save_ids(l);
}
/* one mod on as the last of the list, another one off */
int ml_switch_on(const char *ini, const char *id, const char *off) {
    char l[1024], o[1200] = "";
    plat_ini_get(ini, "mods", "enabled", "", l, sizeof l);
    char *s;
    for (char *t = strtok_r(l, ", ", &s); t; t = strtok_r(NULL, ", ", &s)) {
        if (!strcasecmp(t, id) || !strcasecmp(t, off)) continue;
        size_t k = strlen(o);
        snprintf(o + k, sizeof o - k, "%s%s", k ? "," : "", t);
    }
    size_t k = strlen(o);
    snprintf(o + k, sizeof o - k, "%s%s", k ? "," : "", id);
    return plat_ini_set(ini, "mods", "enabled", o);
}

/* ---- adding and removing ---- */
static int rm_one(const char *p, const struct stat *s, int t, struct FTW *f) { (void)s; (void)t; (void)f; return remove(p); }
int ml_rmtree(const char *p) { return nftw(p, rm_one, 32, FTW_DEPTH | FTW_PHYS); }

static char *aerr;
static size_t aerr_n;
static int add_files;
static long long add_bytes;
#define AFAIL(...) return snprintf(aerr, aerr_n, __VA_ARGS__), 0
static int name_ok(const char *n) {
    static const char *const no[] = { ".exe", ".dll", ".bat", ".cmd", ".ps1", ".vbs", ".js", ".jse", ".wsf", ".scr", ".com",
                                      ".msi", ".lnk", ".reg", ".hta", ".cpl", ".sys", ".sh", ".so", ".desktop", ".appimage" };
    if (++add_files > 100000) AFAIL("more than 100000 files");
    if (*n == '/' || *n == '\\' || (isalpha((unsigned char)n[0]) && n[1] == ':')) AFAIL("unsafe path inside the mod: %s", n);
    for (const char *s = n; *s;) {
        size_t k = strcspn(s, "/\\");
        if (k == 2 && s[0] == '.' && s[1] == '.') AFAIL("unsafe path inside the mod: %s", n);
        s += k + (s[k] != 0);
    }
    const char *d = strrchr(n, '.');
    for (size_t i = 0; d && i < sizeof no / sizeof *no; i++)
        if (!strcasecmp(d, no[i])) AFAIL("contains a program or script (%s); mods of this version are data only", n);
    return 1;
}
static int mkdirs(char *p) {   /* the folders above p */
    for (char *s = p + 1; (s = strchr(s, '/')); s++) {
        *s = 0;
        int r = mkdir(p, 0755);
        *s = '/';
        if (r && errno != EEXIST) return 0;
    }
    return 1;
}
static int copy_one(const char *from, const char *to) {
    char b[65536];
    size_t n;
    FILE *a = fopen(from, "rb"), *o = a ? fopen(to, "wb") : NULL;
    int ok = o != NULL;
    while (ok && (n = fread(b, 1, sizeof b, a)) > 0) ok = fwrite(b, 1, n, o) == n;
    if (a) { ok = ok && !ferror(a); fclose(a); }
    if (o && fclose(o)) ok = 0;
    return ok;
}
static const char *cp_from, *cp_to;
static int cp_one(const char *p, const struct stat *s, int t, struct FTW *f) {
    (void)f;
    char to[1500];
    const char *rel = p + strlen(cp_from);
    while (*rel == '/') rel++;
    if (snprintf(to, sizeof to, "%s/%s", cp_to, rel) >= (int)sizeof to) return snprintf(aerr, aerr_n, "path too long: %s", rel), 1;
    if (t == FTW_D) return mkdir(to, 0755) && errno != EEXIST ? (snprintf(aerr, aerr_n, "can't write %s", to), 1) : 0;
    if (t != FTW_F) return 0;   /* links are not followed */
    if (!name_ok(rel)) return 1;
    if ((add_bytes += s->st_size) > 4LL << 30) return snprintf(aerr, aerr_n, "mod is bigger than 4 GB"), 1;
    return copy_one(p, to) ? 0 : (snprintf(aerr, aerr_n, "can't copy %s", rel), 1);
}
int ml_copytree(const char *from, const char *to, char *err, size_t n) {
    aerr = err; aerr_n = n; add_files = 0; add_bytes = 0; cp_from = from; cp_to = to;
    err[0] = 0;
    if (!nftw(from, cp_one, 32, FTW_PHYS)) return 1;
    if (!err[0]) snprintf(err, n, "can't read %s", from);
    return 0;
}
static int unzip(const char *zip, const char *to, char *id, size_t idn) {
    mz_zip_archive z;
    memset(&z, 0, sizeof z);
    if (!mz_zip_reader_init_file(&z, zip, 0)) AFAIL("not a zip file");
    const int n = (int)mz_zip_reader_get_num_files(&z);
    char top[256] = "";
    int root = 0, ini = 0, one = 1, ok = 1;
    for (int i = 0; i < n && ok; i++) {   /* first the names only: nothing is written before all are fine */
        mz_zip_archive_file_stat s;
        if (!mz_zip_reader_file_stat(&z, (mz_uint)i, &s)) { snprintf(aerr, aerr_n, "not a zip file"); ok = 0; break; }
        if (s.m_is_directory) continue;
        for (char *c = s.m_filename; *c; c++) if (*c == '\\') *c = '/';
        ok = name_ok(s.m_filename);
        if (ok && (add_bytes += (long long)s.m_uncomp_size) > 4LL << 30) { snprintf(aerr, aerr_n, "mod is bigger than 4 GB"); ok = 0; }
        if (!strcmp(s.m_filename, "mod.ini")) root = 1;
        char t[256];
        snprintf(t, sizeof t, "%.*s", (int)strcspn(s.m_filename, "/"), s.m_filename);
        if (!top[0]) snprintf(top, sizeof top, "%s", t);
        else if (strcmp(top, t)) one = 0;
        if (!strcmp(s.m_filename + strcspn(s.m_filename, "/"), "/mod.ini")) ini = 1;
    }
    if (ok && !root && !(one && ini)) { snprintf(aerr, aerr_n, "no mod.ini at the top of the zip (or in one top folder)"); ok = 0; }
    const size_t skip = root ? 0 : strlen(top) + 1;
    if (!root) snprintf(id, idn, "%s", top);
    for (int i = 0; i < n && ok; i++) {
        mz_zip_archive_file_stat s;
        char p[1500];
        if (!mz_zip_reader_file_stat(&z, (mz_uint)i, &s) || s.m_is_directory) continue;
        for (char *c = s.m_filename; *c; c++) if (*c == '\\') *c = '/';
        if (snprintf(p, sizeof p, "%s/%s", to, s.m_filename + skip) >= (int)sizeof p || !mkdirs(p) ||
            !mz_zip_reader_extract_to_file(&z, (mz_uint)i, p, 0)) {
            snprintf(aerr, aerr_n, "can't unpack %s", s.m_filename);
            ok = 0;
        }
    }
    mz_zip_reader_end(&z);
    return ok;
}

/* Install a mod from a .zip or a folder into <game>/mods/<id>. 1 = done, 0 = err says why, -1 = one with that name is
   there (call again with replace). id: its name. */
int ml_add(const char *game, const char *src, int replace, char *id, size_t idn, char *err, size_t n) {
    char md[1100], tmp[1200], to[1300], s[1024];
    struct stat sb;
    snprintf(s, sizeof s, "%s", src);
    for (size_t k = strlen(s); k > 1 && s[k - 1] == '/';) s[--k] = 0;
    const char *base = strrchr(s, '/') ? strrchr(s, '/') + 1 : s;
    snprintf(md, sizeof md, "%s/mods", game);
    mkdir(md, 0755);
    snprintf(tmp, sizeof tmp, "%s/.adding", md);
    ml_rmtree(tmp);
    aerr = err; aerr_n = n; add_files = 0; add_bytes = 0;
    err[0] = 0;
    snprintf(id, idn, "%s", base);
    int ok, dir = !stat(s, &sb) && S_ISDIR(sb.st_mode);
    if (dir) {
        snprintf(to, sizeof to, "%s/mod.ini", s);
        if (stat(to, &sb)) { snprintf(err, n, "no mod.ini in that folder"); return 0; }
        ok = ml_copytree(s, tmp, err, n);
    } else {
        char *d = strrchr(id, '.');
        if (d) *d = 0;
        ok = !mkdir(tmp, 0755) && unzip(s, tmp, id, idn);
        if (!ok && !err[0]) snprintf(err, n, "can't write %s", tmp);
    }
    if (ok) {
        id[idn > 64 ? 63 : idn - 1] = 0;
        for (char *c = id; *c; c++) if (!isalnum((unsigned char)*c) && !strchr("_.-", *c)) *c = '_';
        if (!id[strspn(id, ".")]) snprintf(id, idn, "mod");
        snprintf(to, sizeof to, "%s/%s", md, id);
        if (!lstat(to, &sb)) {
            if (!replace) { snprintf(err, n, "a mod named '%s' is already installed", id); ok = -1; }
            else ml_rmtree(to);
        }
        if (ok == 1 && rename(tmp, to)) { snprintf(err, n, "can't write %s", to); ok = 0; }
    }
    ml_rmtree(tmp);
    return ok;
}
/* i: a mod of the list; its folder is deleted and it leaves [mods] enabled */
int ml_remove(int i) {
    char p[1300], l[4096] = "";
    if (i < 0 || i >= n_mods || !valid_id(mods[i].id) || mods[i].id[0] == '.') return 0;
    snprintf(p, sizeof p, "%s/%s", mod_dir, mods[i].id);
    if (ml_rmtree(p)) return 0;
    for (int k = 0; k < n_mods; k++) if (k != i && mods[k].enabled) {
        size_t z = strlen(l);
        snprintf(l + z, sizeof l - z, "%s%s", z ? "," : "", mods[k].id);
    }
    return !mods[i].enabled || save_ids(l);
}
int ml_textures(const char *game, const char *id) {   /* pictures in a pack we made; half-written ones are dropped */
    char d[1300], p[1600];
    int n = 0;
    snprintf(d, sizeof d, "%s/mods/%s/textures", game, id);
    DIR *h = opendir(d);
    for (struct dirent *e; h && (e = readdir(h));) {
        size_t k = strlen(e->d_name);
        n += is_tex_name(e->d_name);
        if (k > 5 && !strcmp(e->d_name + k - 5, ".part")) { snprintf(p, sizeof p, "%s/%s", d, e->d_name); remove(p); }
    }
    if (h) closedir(h);
    return n;
}

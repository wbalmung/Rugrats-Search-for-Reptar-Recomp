/* What the launcher does besides building and starting the game (included by installer.c), as launcher.py does it:
   settings file, control names, RetroAchievements login, shortcut, Steam, a moved disc image, HD textures, uninstall.
   No drawing here: a function returns 1, or 0 with the reason in its err / the job's msg. */
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/utsname.h>
#include "cJSON.h"
#include "miniz.h"
#include "modlist.h"

#define GAME_NAME "Rugrats: Search for Reptar"

/* ---- rugrats.ini ---- */
static char *ini_path(void) { static char p[PMAX]; return pj(p, game, "rugrats.ini"); }
static int ini_has(const char *f, const char *sec, const char *key) {
    char v[8];
    plat_ini_get(f, sec, key, "\x01", v, sizeof v);
    return v[0] != 1;
}
static int ini_num(const char *f, const char *sec, const char *key, int def) {
    char v[64];
    plat_ini_get(f, sec, key, "", v, sizeof v);
    return v[0] ? atoi(v) : def;
}
static int ini_put(const char *f, const char *sec, const char *key, int n) {
    char v[16];
    snprintf(v, sizeof v, "%d", n);
    return plat_ini_set(f, sec, key, v);
}
static void ini_del(const char *path, const char *sec, const char *key) {
    if (!ini_has(path, sec, key)) return;
    char tmp[PMAX + 8], l[4096], s[256], *b;
    int in = 0;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *a = fopen(path, "r"), *o = a ? fopen(tmp, "w") : NULL;
    while (o && fgets(l, sizeof l, a)) {
        b = l + strspn(l, " \t");
        if (*b == '[') { snprintf(s, sizeof s, "%.*s", (int)strcspn(b + 1, "]"), b + 1); in = !strcasecmp(s, sec); }
        size_t k = strlen(key);
        if (in && !strncasecmp(b, key, k) && b[k + strspn(b + k, " \t")] == '=') continue;
        fputs(l, o);
    }
    if (a) fclose(a);
    if (o && !fclose(o)) plat_replace_file(tmp, path);
}

/* ---- one longer job at a time, with a result the window shows ---- */
static struct { int on, done, ok; char what[80], msg[1600]; } bg;   /* under mu */
static int bgsay(int ok, const char *fmt, ...) {
    va_list ap;
    SDL_LockMutex(mu);
    va_start(ap, fmt); vsnprintf(bg.msg, sizeof bg.msg, fmt, ap); va_end(ap);
    SDL_UnlockMutex(mu);
    return ok;
}
static void bg_what(const char *s) { SDL_LockMutex(mu); snprintf(bg.what, sizeof bg.what, "%s", s); SDL_UnlockMutex(mu); }
static int SDLCALL bg_thread(void *fn) {
    int ok = ((int (*)(void))fn)();
    SDL_LockMutex(mu);
    bg.ok = ok; bg.done = 1;
    SDL_UnlockMutex(mu);
    return 0;
}
static void bg_start(int (*fn)(void), const char *what) {
    memset(&bg, 0, sizeof bg);
    bg.on = 1;
    bg_what(what);
    SDL_DetachThread(SDL_CreateThread(bg_thread, "job", (void *)fn));
}

/* ---- control bindings: rugrats.ini keeps Windows key codes on every system (host_sdl.c vk_to_sc) ---- */
#define BINDS 14
static SDL_Scancode vk_to_sc(int vk) {   /* = host_sdl.c's */
    static const struct { short vk, sc; } t[] = {
        { 0x60, SDL_SCANCODE_KP_0 }, { 0x26, SDL_SCANCODE_UP }, { 0x28, SDL_SCANCODE_DOWN }, { 0x25, SDL_SCANCODE_LEFT },
        { 0x27, SDL_SCANCODE_RIGHT }, { 0x0D, SDL_SCANCODE_RETURN }, { 0x08, SDL_SCANCODE_BACKSPACE }, { 0x20, SDL_SCANCODE_SPACE },
        { 0x10, SDL_SCANCODE_LSHIFT }, { 0x11, SDL_SCANCODE_LCTRL }, { 0x12, SDL_SCANCODE_LALT }, { 0x2D, SDL_SCANCODE_INSERT },
        { 0x2E, SDL_SCANCODE_DELETE }, { 0x24, SDL_SCANCODE_HOME }, { 0x23, SDL_SCANCODE_END }, { 0x21, SDL_SCANCODE_PAGEUP },
        { 0x22, SDL_SCANCODE_PAGEDOWN }, { 0x14, SDL_SCANCODE_CAPSLOCK }, { 0x13, SDL_SCANCODE_PAUSE }, { 0xBA, SDL_SCANCODE_SEMICOLON },
        { 0xBB, SDL_SCANCODE_EQUALS }, { 0xBC, SDL_SCANCODE_COMMA }, { 0xBD, SDL_SCANCODE_MINUS }, { 0xBE, SDL_SCANCODE_PERIOD },
        { 0xBF, SDL_SCANCODE_SLASH }, { 0xC0, SDL_SCANCODE_GRAVE }, { 0xDB, SDL_SCANCODE_LEFTBRACKET }, { 0xDC, SDL_SCANCODE_BACKSLASH },
        { 0xDD, SDL_SCANCODE_RIGHTBRACKET }, { 0xDE, SDL_SCANCODE_APOSTROPHE } };
    if (vk >= 'A' && vk <= 'Z') return (SDL_Scancode)(SDL_SCANCODE_A + (vk - 'A'));
    if (vk >= '1' && vk <= '9') return (SDL_Scancode)(SDL_SCANCODE_1 + (vk - '1'));
    if (vk == '0') return SDL_SCANCODE_0;
    if (vk >= 0x61 && vk <= 0x69) return (SDL_Scancode)(SDL_SCANCODE_KP_1 + (vk - 0x61));
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (t[i].vk == vk) return (SDL_Scancode)t[i].sc;
    return SDL_SCANCODE_UNKNOWN;
}
static int key_reserved(int vk) {
    return vk <= 0 || vk >= 255 || vk == 0x1B || vk == 9 || (vk >= 0x70 && vk <= 0x7B) || vk == 'J' || vk == 'L' || vk == 'I' || vk == 'K';
}
static const char *key_label(int vk) {
    static const struct { int vk; const char *n; } t[] = {
        { 0x26, "Up arrow" }, { 0x28, "Down arrow" }, { 0x25, "Left arrow" }, { 0x27, "Right arrow" }, { 0x0D, "Enter" },
        { 0x08, "Backspace" }, { 0x20, "Space" }, { 0x10, "Shift" }, { 0x11, "Ctrl" }, { 0x12, "Alt" }, { 0x2D, "Insert" },
        { 0x2E, "Delete" }, { 0x24, "Home" }, { 0x23, "End" }, { 0x21, "Page Up" }, { 0x22, "Page Down" }, { 0x14, "Caps Lock" },
        { 0x13, "Pause" } };
    static char b[16];
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (t[i].vk == vk) return t[i].n;
    if (vk >= 0x60 && vk <= 0x69) snprintf(b, sizeof b, "Num %d", vk - 0x60);
    else if (vk_to_sc(vk) != SDL_SCANCODE_UNKNOWN) return SDL_GetScancodeName(vk_to_sc(vk));
    else snprintf(b, sizeof b, "Key %d", vk);
    return b;
}
static void bind_swap(int *l, int i, int v) {   /* a row that had v gets row i's old value */
    for (int o = 0; o < BINDS; o++) if (o != i && l[o] == v) l[o] = l[i];
    l[i] = v;
}

/* ---- RetroAchievements (casual mode only; runtime/ra.c reads the file written here) ---- */
#define RA "retroachievements"
static char *ra_file(void) { static char p[PMAX]; return pj(p, game, RA ".json"); }
static void ra_state(char *user, size_t n, int *logged, int *on) {
    char tok[256] = "";
    const char *ini = ini_path();
    size_t z = 0;
    user[0] = 0;
    char *t = SDL_LoadFile(ra_file(), &z);
    cJSON *j = t ? cJSON_Parse(t) : NULL;
    const char *u = cJSON_GetStringValue(cJSON_GetObjectItem(j, "user")), *k = cJSON_GetStringValue(cJSON_GetObjectItem(j, "token"));
    if (k && *k) { snprintf(tok, sizeof tok, "%s", k); snprintf(user, n, "%s", u ? u : ""); }
    else plat_ini_get(ini, RA, "token", "", tok, sizeof tok);   /* an older build's login */
    cJSON_Delete(j);
    SDL_free(t);
    if (!user[0]) plat_ini_get(ini, RA, "user", "", user, n);
    *logged = tok[0] != 0;
    *on = ini_num(ini, RA, "enabled", 0) != 0;
}
static int ra_logout(void) {
    const char *ini = ini_path();
    if (remove(ra_file()) && errno != ENOENT) return 0;
    ini_del(ini, RA, "token");
    ini_del(ini, RA, "password");
    return ini_put(ini, RA, "enabled", 0);
}
static char ra_user[128], ra_pass[256], ra_msg[600];   /* the thread's: read by the window when ra_busy is 0 again */
static SDL_AtomicInt ra_busy;
static size_t ra_write(char *p, size_t s, size_t n, void *ud) {
    char *b = ud;
    size_t l = strlen(b), k = s * n;
    if (l + k > 65535) return 0;
    memcpy(b + l, p, k);
    b[l + k] = 0;
    return k;
}
static void url_add(char *o, size_t n, const char *s) {
    size_t l = strlen(o);
    for (; *s && l + 4 < n; s++)
        if (SDL_isalnum((unsigned char)*s) || strchr("-_.~", *s)) { o[l++] = *s; o[l] = 0; }
        else l += (size_t)snprintf(o + l, n - l, "%%%02X", (unsigned char)*s);
}
static void ra_try(void) {
    static const char *const so_name[] = { "libcurl.so.4", "libcurl-gnutls.so.4", "libcurl-nss.so.4", "libcurl.so" };
    static void *so;
    char post[1400] = "r=login2&u=", url[512], ua[256];
    const char *host = getenv("RUGRATS_RA_HOST");
    struct utsname un;
    for (int i = 0; i < 4 && !so; i++) so = dlopen(so_name[i], RTLD_NOW | RTLD_LOCAL);
    int (*global)(long) = so ? (int (*)(long))dlsym(so, "curl_global_init") : NULL;
    void *(*init)(void) = so ? (void *(*)(void))dlsym(so, "curl_easy_init") : NULL;
    int (*opt)(void *, int, ...) = so ? (int (*)(void *, int, ...))dlsym(so, "curl_easy_setopt") : NULL;
    int (*perform)(void *) = so ? (int (*)(void *))dlsym(so, "curl_easy_perform") : NULL;
    const char *(*why)(int) = so ? (const char *(*)(int))dlsym(so, "curl_easy_strerror") : NULL;
    void (*done)(void *) = so ? (void (*)(void *))dlsym(so, "curl_easy_cleanup") : NULL;
    if (!global || !init || !opt || !perform || !why || !done) {
        snprintf(ra_msg, sizeof ra_msg, "Logging in needs libcurl, which this system doesn't have. Install it (package libcurl4 or curl).");
        return;
    }
    url_add(post, sizeof post, ra_user);
    strcat(post, "&p=");
    url_add(post, sizeof post, ra_pass);
    snprintf(url, sizeof url, "%s/dorequest.php", host && *host ? host : "https://retroachievements.org");
    uname(&un);
    snprintf(ua, sizeof ua, "RugratsRecomp/1.0 (%s %s; launcher)", un.sysname, un.release);
    global(3);
    void *h = init();
    char *b = calloc(1, 65536);
    opt(h, 10002, url);          /* CURLOPT_URL; the numbers are ra.c's */
    opt(h, 10018, ua);
    opt(h, 99, 1L);              /* no signals: we are a thread */
    opt(h, 78, 10L);
    opt(h, 13, 20L);
    opt(h, 60, (long)strlen(post));
    opt(h, 10015, post);
    opt(h, 20011, ra_write);
    opt(h, 10001, b);
    int rc = perform(h);
    done(h);
    SDL_memset(post, 0, sizeof post);
    cJSON *j = cJSON_Parse(b);
    const char *u = cJSON_GetStringValue(cJSON_GetObjectItem(j, "User")), *t = cJSON_GetStringValue(cJSON_GetObjectItem(j, "Token"));
    const char *e = cJSON_GetStringValue(cJSON_GetObjectItem(j, "Error"));
    if (rc) snprintf(ra_msg, sizeof ra_msg, "Could not reach RetroAchievements: %s", why(rc));
    else if (!cJSON_IsObject(j)) snprintf(ra_msg, sizeof ra_msg, "RetroAchievements sent an unexpected reply. Try again later.");
    else if (!cJSON_IsTrue(cJSON_GetObjectItem(j, "Success")) || !t || !*t) snprintf(ra_msg, sizeof ra_msg, "%s", e && *e ? e : "Login failed.");
    else {
        char tmp[PMAX + 8];
        const char *ini = ini_path();
        cJSON *o = cJSON_CreateObject();
        if (!u || !*u) u = ra_user;
        cJSON_AddStringToObject(o, "user", u);
        cJSON_AddStringToObject(o, "token", t);
        char *s = cJSON_Print(o);
        snprintf(tmp, sizeof tmp, "%s.tmp", ra_file());
        remove(tmp);
        mode_t um = umask(077);   /* 0600, as the game's library writes it */
        FILE *f = fopen(tmp, "w");
        umask(um);
        int ok = f && fputs(s, f) >= 0;
        if (f && fclose(f)) ok = 0;
        ok = ok && !rename(tmp, ra_file()) && plat_ini_set(ini, RA, "user", u);
        if (ok) { ini_del(ini, RA, "token"); ini_del(ini, RA, "password"); ok = ini_put(ini, RA, "enabled", 1); }
        if (ok) snprintf(ra_msg, sizeof ra_msg, "Logged in as %s. Achievements are on; the game connects when it starts.", u);
        else snprintf(ra_msg, sizeof ra_msg, "Can't write %s.", ra_file());
        free(s);
        cJSON_Delete(o);
    }
    cJSON_Delete(j);
    SDL_memset(b, 0, 65536);
    free(b);
}
static int SDLCALL ra_thread(void *u) {
    (void)u;
    ra_try();
    SDL_memset(ra_pass, 0, sizeof ra_pass);
    SDL_SetAtomicInt(&ra_busy, 0);
    return 0;
}

/* ---- shortcut: a .desktop file that starts the game itself ---- */
static void desk_exec(FILE *f, const char *s) {   /* the spec's two rounds of escaping, for a quoted argument */
    fputs("Exec=\"", f);
    for (; *s; s++) {
        if (*s == '\\') fputs("\\\\\\\\", f);
        else if (strchr("\"`$", *s)) fprintf(f, "\\\\%c", *s);
        else if (*s == '%') fputs("%%", f);
        else fputc(*s, f);
    }
    fputs("\"\n", f);
}
static void desk_path(FILE *f, const char *key, const char *s) {
    fprintf(f, "%s=", key);
    for (; *s; s++) { if (*s == '\\') fputc('\\', f); fputc(*s, f); }
    fputc('\n', f);
}
static int write_icon(void) {   /* the picture for the shortcut and Steam */
    char p[PMAX];
    FILE *f = fopen(pj(p, game, "rugrats.png"), "wb");
    int ok = f && fwrite(icon_png, 1, sizeof icon_png, f) == sizeof icon_png;
    return f && !fclose(f) && ok;
}
static int write_desktop(const char *to) {   /* 0: errno says why */
    char p[PMAX];
    write_icon();
    FILE *f = fopen(to, "w");
    if (!f) return 0;
    fputs("[Desktop Entry]\nType=Application\nName=" GAME_NAME "\nComment=Native PC port\n", f);
    desk_exec(f, pj(p, game, "rugrats"));
    desk_path(f, "Path", game);
    desk_path(f, "Icon", pj(p, game, "rugrats.png"));
    fputs("Categories=Game;\nTerminal=false\n", f);
    return !fclose(f) && !chmod(to, 0755);
}
static int make_shortcut(const char *to, char *err, size_t n) {
    char k[8], old[PMAX];
    if (!write_desktop(to)) { snprintf(err, n, "Can't make the shortcut: %s: %s", to, strerror(errno)); return 0; }
    char *av[] = { "gio", "set", (char *)to, "metadata::trusted", "true", NULL };   /* GNOME's desktop asks for it */
    SDL_Process *pr = SDL_CreateProcess((const char *const *)av, false);
    if (pr) { SDL_WaitProcess(pr, true, NULL); SDL_DestroyProcess(pr); }
    for (int i = 1; cfg[0] && i <= 32; i++) {   /* remembered, so uninstalling can remove it */
        snprintf(k, sizeof k, "%d", i);
        plat_ini_get(cfg, "shortcuts", k, "", old, sizeof old);
        if (!strcmp(old, to)) break;
        if (!old[0]) { plat_ini_set(cfg, "shortcuts", k, to); break; }
    }
    return 1;
}

/* ---- Steam: the game as a "non-Steam game" (userdata/<id>/config/shortcuts.vdf, binary KeyValues) ---- */
enum { V_MAP, V_STR, V_INT, V_END = 8 };
typedef struct Vdf { int t; char *k, *s; unsigned char raw[8]; struct Vdf *kid, *next; } Vdf;
static int vdf_raw(int t) { return t == V_INT || t == 3 ? 4 : t == 7 || t == 10 ? 8 : 0; }
static void vdf_free(Vdf *v) { while (v) { Vdf *n = v->next; vdf_free(v->kid); free(v->k); free(v->s); free(v); v = n; } }
static const char *vdf_parse(const unsigned char *b, size_t n, size_t *i, Vdf **out, int deep) {
    if (deep > 16) return "shortcuts.vdf is not what Steam writes";
    for (;;) {
        if (*i >= n) return "shortcuts.vdf is cut short";
        int t = b[(*i)++];
        if (t == V_END) return NULL;
        if (t != V_MAP && t != V_STR && !vdf_raw(t)) return "shortcuts.vdf has an unknown field type";
        Vdf *v = *out = calloc(1, sizeof *v);
        out = &v->next;
        v->t = t;
        for (int j = 0; j < 1 + (t == V_STR); j++) {
            const unsigned char *z = *i < n ? memchr(b + *i, 0, n - *i) : NULL;
            if (!z) return "shortcuts.vdf is cut short";
            *(j ? &v->s : &v->k) = strdup((const char *)b + *i);
            *i = (size_t)(z - b) + 1;
        }
        if (t == V_MAP) { const char *e = vdf_parse(b, n, i, &v->kid, deep + 1); if (e) return e; }
        else if (t != V_STR) {
            size_t k = (size_t)vdf_raw(t);
            if (*i + k > n) return "shortcuts.vdf is cut short";
            memcpy(v->raw, b + *i, k);
            *i += k;
        }
    }
}
static void vdf_dump(const Vdf *v, FILE *f) {
    for (; v; v = v->next) {
        fputc(v->t, f);
        fwrite(v->k, 1, strlen(v->k) + 1, f);
        if (v->t == V_MAP) vdf_dump(v->kid, f);
        else if (v->t == V_STR) fwrite(v->s, 1, strlen(v->s) + 1, f);
        else fwrite(v->raw, 1, (size_t)vdf_raw(v->t), f);
    }
    fputc(V_END, f);
}
static Vdf *vdf_get(Vdf *m, const char *k) { for (; m; m = m->next) if (!strcasecmp(m->k, k)) return m; return NULL; }
static Vdf *vdf_put(Vdf **m, int t, const char *k, const char *s, unsigned v) {   /* sets a field, adds it when missing */
    Vdf *x = vdf_get(*m, k);
    if (!x) {
        while (*m) m = &(*m)->next;
        x = *m = calloc(1, sizeof *x);
        x->k = strdup(k);
    }
    x->t = t;
    free(x->s);
    x->s = t == V_STR ? strdup(s) : NULL;
    memset(x->raw, 0, sizeof x->raw);
    for (int i = 0; i < 4; i++) x->raw[i] = (unsigned char)(v >> (8 * i));
    return x;
}
static int steam_config(char *out) {   /* the config folder of the account used last; 0 with the reason in bg.msg */
    static const char *const at[] = { ".steam/steam", ".steam/root", ".local/share/Steam", ".steam/debian-installation" };
    const char *t = getenv("RUGRATS_LAUNCHER_STEAM"), *home = getenv("HOME");   /* testing: a config folder of our own */
    char ud[PMAX], p[PMAX + 300];
    struct stat s;
    time_t best = -1;
    if (t && *t) { snprintf(out, PMAX, "%s", t); return 1; }
    out[0] = ud[0] = 0;
    for (int i = 0; i < 4 && home; i++) {
        snprintf(ud, sizeof ud, "%s/%s/userdata", home, at[i]);
        if (!stat(ud, &s)) break;
        ud[0] = 0;
    }
    if (!ud[0]) return bgsay(0, "Steam isn't installed (or has never been started) on this PC.");
    int n = 0;
    char **g = SDL_GlobDirectory(ud, "*", 0, &n);
    for (int i = 0; i < n; i++) {
        if (strspn(g[i], "0123456789") != strlen(g[i]) || !strcmp(g[i], "0")) continue;
        snprintf(p, sizeof p, "%s/%s/config/localconfig.vdf", ud, g[i]);
        time_t m = stat(p, &s) ? 0 : s.st_mtime;
        if (m > best) { best = m; snprintf(out, PMAX, "%s/%s/config", ud, g[i]); }
    }
    SDL_free(g);
    return out[0] ? 1 : bgsay(0, "No Steam account found. Start Steam and log in once, then try again.");
}
static int steam_running(void) {
    char p[PMAX], l[64];
    if (getenv("RUGRATS_LAUNCHER_STEAM") || !getenv("HOME")) return 0;
    if (!read_line(pj(p, getenv("HOME"), ".steam/steam.pid"), l, sizeof l) || atoi(l) <= 0) return 0;
    snprintf(p, sizeof p, "/proc/%d/comm", atoi(l));
    return read_line(p, l, sizeof l) && !strcmp(l, "steam");
}
static int in_gamescope(void) {   /* the Deck's Gaming Mode: closing Steam would end the whole session */
    const char *d = getenv("XDG_CURRENT_DESKTOP");
    return getenv("GAMESCOPE_WAYLAND_DISPLAY") || (d && !strcasecmp(d, "gamescope"));
}
static int steam_start(const char *arg) {   /* on its own: it outlives the launcher */
    const char *av[] = { "steam", arg, NULL };
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)av);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Environment *env = SDL_CreateEnvironment(true);   /* started from Steam ourselves: not with the game's overlay and libraries */
    SDL_UnsetEnvironmentVariable(env, "LD_LIBRARY_PATH");
    SDL_UnsetEnvironmentVariable(env, "LD_PRELOAD");
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
    SDL_Process *pr = SDL_CreateProcessWithProperties(p);
    SDL_DestroyProperties(p);
    SDL_DestroyEnvironment(env);
    SDL_DestroyProcess(pr);   /* doesn't stop it */
    return pr != NULL;
}
static int steam_add(int restarted) {
    char dir[PMAX], vdf[PMAX], bak[PMAX + 32], exe[PMAX], q[PMAX + 8], start[PMAX + 8], icon[PMAX], num[16];
    size_t n = 0, i = 0;
    if (!steam_config(dir)) return 0;
    pj(vdf, dir, "shortcuts.vdf");
    pj(exe, game, "rugrats");
    pj(icon, game, "rugrats.png");
    write_icon();
    snprintf(q, sizeof q, "\"%s\"", exe);
    snprintf(start, sizeof start, "\"%s\"", game);
    Vdf *top = NULL, *sc, *hit = NULL;
    unsigned char *raw = fsize(vdf) >= 0 ? SDL_LoadFile(vdf, &n) : NULL;
    if (fsize(vdf) >= 0 && !raw) return bgsay(0, "Can't read %s.", vdf);
    const char *e = raw ? vdf_parse(raw, n, &i, &top, 0) : NULL;
    if (!e && raw && i != n) e = "shortcuts.vdf has extra bytes at the end; not touching it";
    if (e) { SDL_free(raw); vdf_free(top); return bgsay(0, "%s.", e); }
    if (!(sc = vdf_get(top, "shortcuts")) || sc->t != V_MAP) sc = vdf_put(&top, V_MAP, "shortcuts", NULL, 0);
    int max = -1;
    for (Vdf *x = sc->kid; x; x = x->next) {
        Vdf *a = vdf_get(x->kid, "Exe"), *b = vdf_get(x->kid, "AppName");
        if (x->t != V_MAP) continue;
        if (atoi(x->k) > max) max = atoi(x->k);
        if (!hit && ((a && a->s && (!strcmp(a->s, q) || !strcmp(a->s, exe))) || (b && b->s && !strcmp(b->s, GAME_NAME)))) hit = x;
    }
    const int added = !hit;
    if (added) { snprintf(num, sizeof num, "%d", max + 1); hit = vdf_put(&sc->kid, V_MAP, num, NULL, 0); }
    char idsrc[PMAX + 80];
    snprintf(idsrc, sizeof idsrc, "%s%s", q, GAME_NAME);
    unsigned id = (unsigned)mz_crc32(0, (const unsigned char *)idsrc, strlen(idsrc)) | 0x80000000u;
    vdf_put(&hit->kid, V_INT, "appid", NULL, id);
    vdf_put(&hit->kid, V_STR, "AppName", GAME_NAME, 0);
    vdf_put(&hit->kid, V_STR, "Exe", q, 0);
    vdf_put(&hit->kid, V_STR, "StartDir", start, 0);
    vdf_put(&hit->kid, V_STR, "icon", icon, 0);
    if (added) {   /* an entry that was there keeps the player's own choices */
        static const struct { int t; const char *k; unsigned v; } f[] = {
            { V_STR, "ShortcutPath", 0 }, { V_STR, "LaunchOptions", 0 }, { V_INT, "IsHidden", 0 }, { V_INT, "AllowDesktopConfig", 1 },
            { V_INT, "AllowOverlay", 1 }, { V_INT, "openvr", 0 }, { V_INT, "Devkit", 0 }, { V_STR, "DevkitGameID", 0 },
            { V_INT, "DevkitOverrideAppID", 0 }, { V_INT, "LastPlayTime", 0 }, { V_STR, "FlatpakAppID", 0 }, { V_STR, "sortas", 0 },
            { V_MAP, "tags", 0 } };
        for (size_t k = 0; k < sizeof f / sizeof *f; k++) vdf_put(&hit->kid, f[k].t, f[k].k, "", f[k].v);
    }
    SDL_CreateDirectory(dir);
    int ok = 1;
    FILE *f;
    if (raw) {   /* Steam's list as it was before our last change */
        snprintf(bak, sizeof bak, "%s.rugrats-backup", vdf);
        f = fopen(bak, "wb");
        ok = f && fwrite(raw, 1, n, f) == n;
        if (f && fclose(f)) ok = 0;
    }
    snprintf(bak, sizeof bak, "%s.tmp", vdf);
    f = ok ? fopen(bak, "wb") : NULL;
    if (f) vdf_dump(top, f);
    ok = f && !ferror(f);
    if (f && fclose(f)) ok = 0;
    ok = ok && !rename(bak, vdf);
    SDL_free(raw);
    vdf_free(top);
    if (!ok) return bgsay(0, "Can't write %s: %s", vdf, strerror(errno));
    logs("Steam: %s '%s' in %s", added ? "added" : "updated", GAME_NAME, vdf);
    return bgsay(1, "'%s' %s in your Steam library (non-Steam games).%s", GAME_NAME, added ? "added" : "updated",
                 restarted ? "" : "\n\nIt shows up the next time Steam starts.");
}
static int steam_job(void) { return steam_add(0); }
/* is the game in the list on disk: 2 = with this path, 1 = only an entry of that name (an older folder), 0 = no */
static int steam_has(void) {
    char dir[PMAX], vdf[PMAX], exe[PMAX], q[PMAX + 8];
    size_t n = 0, i = 0;
    int has = 0;
    if (!steam_config(dir)) return 0;
    unsigned char *raw = SDL_LoadFile(pj(vdf, dir, "shortcuts.vdf"), &n);
    Vdf *top = NULL, *sc;
    snprintf(q, sizeof q, "\"%s\"", pj(exe, game, "rugrats"));
    if (raw && !vdf_parse(raw, n, &i, &top, 0) && (sc = vdf_get(top, "shortcuts")) && sc->t == V_MAP)
        for (Vdf *x = sc->kid; x; x = x->next) {
            Vdf *a = vdf_get(x->kid, "Exe"), *b = vdf_get(x->kid, "AppName");
            if (a && a->s && (!strcmp(a->s, q) || !strcmp(a->s, exe))) has = 2;
            else if (!has && b && b->s && !strcmp(b->s, GAME_NAME)) has = 1;
        }
    SDL_free(raw);
    vdf_free(top);
    return has;
}
/* Steam is running: it adds the game itself, at once, in Gaming Mode too. As SteamOS's own "Add to Steam"
   (steamos-add-to-steam) does it: a .desktop file by a steam:// address, and a marker file in /tmp. 0 = Steam's list on
   disk doesn't show it after a while */
#define STEAM_MARK "/tmp/addnonsteamgamefile"
static int steam_live_job(void) {
    char d[PMAX], u[PMAX * 3 + 64] = "steam://addnonsteamgame/";
    if (!write_desktop(pj(d, game, "rugrats-steam.desktop"))) return bgsay(0, "Can't write %s: %s", d, strerror(errno));
    url_add(u, sizeof u, d);
    FILE *f = fopen(STEAM_MARK, "a");
    if (f) fclose(f);
    utimensat(AT_FDCWD, STEAM_MARK, NULL, 0);
    int has = 0;
    if (steam_start(u)) for (int i = 0; i < 150 && (has = steam_has()) != 2; i++) SDL_Delay(100);
    remove(d);
    logs("Steam: %s", has == 2 ? "added while it was running" : "didn't add the game while it was running");
    if (has != 2) return bgsay(0, "Steam didn't confirm that it added the game.");
    return bgsay(1, "'%s' is in your Steam library now (non-Steam games).\n\nIn the Steam Deck's Gaming Mode: Library, then the "
                    "Non-Steam tab.", GAME_NAME);
}
static int steam_restart_job(void) {
    if (!steam_start("-shutdown")) return bgsay(0, "Can't close Steam: %s", SDL_GetError());
    for (int i = 0; i < 600 && steam_running(); i++) SDL_Delay(100);
    if (steam_running()) return bgsay(0, "Steam didn't close. Close it yourself (Steam menu > Exit), then press Add to Steam again.");
    SDL_Delay(1500);   /* let it finish writing its files */
    bg_what("Adding the game to Steam...");
    int ok = steam_add(1);
    steam_start(NULL);
    return ok;
}

/* ---- the disc image has moved ---- */
static int file_sha1(const char *path, char *hex) {
    unsigned h[5] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 }, w[80];
    unsigned char *b = malloc((1 << 20) + 128);
    unsigned long long total = 0;
    FILE *f = fopen(path, "rb");
    int last = !f || !b;
    if (last) { if (f) fclose(f); free(b); return 0; }
    while (!last) {
        size_t n = fread(b, 1, 1 << 20, f);
        total += n;
        if (n < 1 << 20) {
            if (ferror(f)) { fclose(f); free(b); return 0; }
            last = 1;
            b[n++] = 0x80;
            while (n % 64 != 56) b[n++] = 0;
            for (int i = 7; i >= 0; i--) b[n++] = (unsigned char)(total * 8 >> (8 * i));
        }
        for (size_t o = 0; o < n; o += 64) {
#define ROL(x, k) ((x) << (k) | (x) >> (32 - (k)))
            for (int i = 0; i < 16; i++) w[i] = (unsigned)b[o + (size_t)i * 4] << 24 | (unsigned)b[o + (size_t)i * 4 + 1] << 16 | (unsigned)b[o + (size_t)i * 4 + 2] << 8 | b[o + (size_t)i * 4 + 3];
            for (int i = 16; i < 80; i++) w[i] = ROL(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
            unsigned a = h[0], c1 = h[1], c = h[2], d = h[3], e = h[4];
            for (int i = 0; i < 80; i++) {
                unsigned k = i < 20 ? ((c1 & c) | (~c1 & d)) + 0x5a827999 : i < 40 ? (c1 ^ c ^ d) + 0x6ed9eba1 :
                             i < 60 ? ((c1 & c) | (c1 & d) | (c & d)) + 0x8f1bbcdc : (c1 ^ c ^ d) + 0xca62c1d6;
                unsigned t = ROL(a, 5) + k + e + w[i];
                e = d; d = c; c = ROL(c1, 30); c1 = a; a = t;
            }
            h[0] += a; h[1] += c1; h[2] += c; h[3] += d; h[4] += e;
#undef ROL
        }
    }
    fclose(f);
    free(b);
    for (int i = 0; i < 5; i++) snprintf(hex + i * 8, 9, "%08x", h[i]);
    return 1;
}
static char moved[PMAX];   /* in: the file the player picked */
static int relocate_job(void) {
    char hex[48], full[PMAX];
    if (has_ext(moved, ".chd")) return bgsay(0, "Pick the .bin or .cue here. To use a .chd, use it in Install / update: it is unpacked into the install folder.");
    if (has_ext(moved, ".cue") && !resolve_cue(moved)) { SDL_LockMutex(mu); st.wrong_disc = 0; SDL_UnlockMutex(mu); return bgsay(0, "%s", st.err); }
    int r = disc_of_size(fsize(moved)), was = built_region();
    if (r >= 0 && !file_sha1(moved, hex)) return bgsay(0, "Your disc image can't be read: %s", moved);
    if (r < 0 || strcasecmp(hex, disc_sha1[r])) return bgsay(0, "This isn't a supported disc image. It may be another game, or a changed or bad copy.\n\n%s", moved);
    if (was >= 0 && was != r)
        return bgsay(0, "This is the %s disc, and the installed game was built from the %s one.\n\nTo change the game's language, pick this disc in "
                        "Install / update.", disc_name[r], disc_name[was]);
    if (!realpath(moved, full) || !plat_ini_set(ini_path(), "game", "disc", full)) return bgsay(0, "Couldn't write %s.", ini_path());
    return 1;
}

/* ---- HD textures (tools/hd/quickpack.py, run with the system's Python) ---- */
#define HD_QUICK "hd_quick"
static struct { int on, done, ok; float frac; char msg[700]; } hd;   /* under mu */
static SDL_AtomicInt hd_stop;
static void hd_line(const char *l) {
    int a, b;
    char c;
    SDL_LockMutex(mu);
    if (sscanf(l, " %d/%d %c", &a, &b, &c) == 2 && b > 0) hd.frac = (float)a / (float)b;
    else if (l[strspn(l, " \t")]) snprintf(hd.msg, sizeof hd.msg, "%s", l + strspn(l, " \t"));
    SDL_UnlockMutex(mu);
}
static int hd_make(void) {
    char disc[PMAX], script[PMAX], up[PMAX], mod[PMAX], dump[PMAX], *out = NULL;
    struct stat s;
    saved_disc(disc);
    if (fsize(disc) < 0) { hd_line("The game's disc image is missing (moved or deleted?). Start the game once from Play to point at it."); return 0; }
    char *av[] = { "python3", "-I", "-B", pj(script, pkg, "tools/hd/quickpack.py"), pj(mod, game, "mods/" HD_QUICK), "--disc", disc,
                   "--upscaler", pj(up, pkg, "tools/upscale"), "--extra", pj(dump, game, "textures_dump"), NULL };
    if (stat(dump, &s)) av[9] = NULL;
    int rc = run_stop(av, &out, hd_line, &hd_stop);
    ml_textures(game, HD_QUICK);   /* drops half-written pictures */
    if (rc == -1 && !SDL_GetAtomicInt(&hd_stop)) hd_line("Making HD textures needs Python 3, which this system doesn't have. Install the package python3.");
    else if (rc && !SDL_GetAtomicInt(&hd_stop)) {
        size_t l = strlen(out);
        SDL_LockMutex(mu);
        snprintf(hd.msg, sizeof hd.msg, "It stopped with an error:\n%s", out + (l > 500 ? l - 500 : 0));
        SDL_UnlockMutex(mu);
    }
    free(out);
    if (rc) return 0;
    if (ml_switch_on(ini_path(), HD_QUICK, "hd_ai")) return 1;
    hd_line("Couldn't write rugrats.ini.");
    return 0;
}
static int SDLCALL hd_thread(void *u) {
    (void)u;
    int ok = hd_make();
    SDL_LockMutex(mu);
    hd.ok = ok; hd.done = 1;
    SDL_UnlockMutex(mu);
    return 0;
}

/* ---- uninstall: only names we made. Settings and saves stay unless purge is set ---- */
static int uninstall(int purge, char *err, size_t n) {
    static const char *const f[] = { "rugrats", "libSDL3.so.0", MARK, "rugrats.png", "rugrats.log", "rugrats.1.log", "rugrats.2.log",
                                     "disc/rugrats.bin", "rugrats-steam.desktop", "rugrats.ini", RA ".json" };
    char p[PMAX], k[8], l[PMAX * 2], exec[PMAX];
    for (size_t i = 0; i < sizeof f / sizeof *f - (purge ? 0 : 2); i++) {
        if (remove(pj(p, game, f[i])) && errno != ENOENT) { snprintf(err, n, "Can't delete %s: %s", p, strerror(errno)); return 0; }
    }
    rm_build();
    if (purge) ml_rmtree(pj(p, game, "saves"));
    for (int i = 1; cfg[0] && i <= 32; i++) {
        snprintf(k, sizeof k, "%d", i);
        plat_ini_get(cfg, "shortcuts", k, "", p, sizeof p);
        FILE *d = p[0] ? fopen(p, "r") : NULL;
        int ours = 0;
        snprintf(exec, sizeof exec, "Name=%s", GAME_NAME);
        while (d && fgets(l, sizeof l, d)) if (!strncmp(l, exec, strlen(exec))) ours = 1;   /* still the file we wrote */
        if (d) fclose(d);
        if (ours) remove(p);
        ini_del(cfg, "shortcuts", k);
    }
    rmdir(pj(p, game, "disc"));   /* these go only when empty */
    if (!rmdir(game) || purge) { if (cfg[0]) ini_del(cfg, "launcher", "install_dir"); }
    logs(purge ? "Uninstalled." : "Uninstalled. Settings and saves are kept in %s", game);
    return 1;
}
/* our example mods, off, without touching any that are there */
static void copy_example_mods(void) {
    char from[PMAX], a[PMAX], b[PMAX], to[PMAX], err[300];
    struct stat s;
    int n = 0;
    char **g = SDL_GlobDirectory(pj(from, pkg, "mods"), "*", 0, &n);
    if (n) SDL_CreateDirectory(pj(to, game, "mods"));
    for (int i = 0; i < n; i++) {
        if (strchr(g[i], '/')) continue;
        pj(a, from, g[i]);
        pj(to, game, "mods");
        pj(b, to, g[i]);
        if (stat(b, &s) && ml_copytree(a, b, err, sizeof err)) logs("Example mod added (off): %s", g[i]);
    }
    SDL_free(g);
}

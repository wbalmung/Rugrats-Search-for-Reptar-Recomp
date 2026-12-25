/* The launcher's window (included by installer.c): launcher.py's window drawn with SDL. Same places, colours and texts;
   when launcher.py's page changes, change it here too. Mouse, keyboard or controller.
   Everything is drawn new each time from the state below (no widget objects). Sizes are launcher.py's, for 100% display
   scaling; K = dots per unit. Letters: installer_font.h, pictures: installer_brand.h, settings: installer_settings.h.
   Layers, lowest first: the page, a dialog, the built-in file list, a message, a drop-down. Only the top one reacts. */
#define APP_NAME "Babygames: Rugrats Recomps"
#define C_BG 0x17151c
#define C_FIELD 0x25222d
#define C_HOVER 0x312d3b
#define C_LINE 0x322e3b
#define C_EDGE 0x6d6580
#define C_TEXT 0xf0edf6
#define C_MUTED 0xaba5b8
#define C_OFF 0x777085
#define C_ACC 0x7a48e6
#define C_ACC_HI 0x8655ee
#define C_ACC_LO 0x6636cc
#define C_SOFT 0xbda6ff
#define C_SEL 0x3d2a70
#define C_BAD 0xff9aa8
#define C_RAIL 0x2a1c4c
#define C_RAIL_HI 0x35245f
#define C_RAIL_SEL 0x46307f
#define C_RAIL_TEXT 0xd6caf2
#define C_RAIL_MUTED 0xab9bd3
#define C_WHITE 0xffffff
#define RAIL 236

static SDL_Window *win;
static SDL_Renderer *ren;
static float K = 1, LW, LH;   /* dots per unit, the window's size in units */

/* ---- drawing ---- */
static float dots(float v) { return SDL_roundf(v * K); }
static void col(unsigned c) { SDL_SetRenderDrawColor(ren, (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, 255); }
static SDL_FRect rect(float x, float y, float w, float h) {
    SDL_FRect r = { dots(x), dots(y), 0, 0 };
    r.w = dots(x + w) - r.x;
    r.h = dots(y + h) - r.y;
    return r;
}
static SDL_Texture *mask(int w, int h) {   /* white, see-through where mask_a says */
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}
static SDL_Texture *circle(int r) {   /* kept per radius in dots */
    static SDL_Texture *t[128];
    if (r > 127) r = 127;
    if (t[r]) return t[r];
    Uint8 *b = SDL_malloc((size_t)(r * r * 16));
    for (int y = 0; y < 2 * r; y++) for (int x = 0; x < 2 * r; x++) {
        float dx = (float)(x - r) + 0.5f, dy = (float)(y - r) + 0.5f, a = (float)r - SDL_sqrtf(dx * dx + dy * dy) + 0.5f;
        Uint8 *p = b + (y * 2 * r + x) * 4;
        p[0] = p[1] = p[2] = 255;
        p[3] = (Uint8)(255 * SDL_clamp(a, 0.0f, 1.0f));
    }
    if ((t[r] = mask(2 * r, 2 * r))) SDL_UpdateTexture(t[r], NULL, b, 8 * r);
    SDL_free(b);
    return t[r];
}
static void box(float x, float y, float w, float h, float rad, unsigned c) {
    SDL_FRect d = rect(x, y, w, h);
    int r = (int)SDL_min(dots(rad), SDL_floorf(SDL_min(d.w, d.h) / 2));
    if (d.w <= 0 || d.h <= 0) return;
    if (r < 1) { col(c); SDL_RenderFillRect(ren, &d); return; }
    SDL_Texture *t = circle(r);
    SDL_SetTextureColorMod(t, (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c);
    SDL_RenderTexture9Grid(ren, t, NULL, (float)r, (float)r, (float)r, (float)r, 1, &d);
}
static void edged(float x, float y, float w, float h, float r, float wide, unsigned edge, unsigned c) {
    box(x, y, w, h, r, edge);
    box(x + wide, y + wide, w - 2 * wide, h - 2 * wide, r - wide, c);
}
static void dot(float cx, float cy, float r, unsigned c) { box(cx - r, cy - r, 2 * r, 2 * r, r, c); }
static void chevron(float x, float y, int down) {   /* 14 x 14 units, launcher.py's 1.6 wide line */
    static SDL_Texture *t[2];
    static float made;
    static const float p[2][3][2] = { { { 5, 3 }, { 9, 7 }, { 5, 11 } }, { { 3, 5 }, { 7, 9 }, { 11, 5 } } };
    int n = (int)SDL_ceilf(14 * K);
    if (made != K) {
        for (int i = 0; i < 2; i++) {
            if (t[i]) SDL_DestroyTexture(t[i]);
            Uint8 *b = SDL_malloc((size_t)(n * n * 4));
            for (int q = 0; q < n * n; q++) {
                float best = 99, fx = ((float)(q % n) + 0.5f) / K, fy = ((float)(q / n) + 0.5f) / K;
                for (int s = 0; s < 2; s++) {
                    float dx = p[i][s + 1][0] - p[i][s][0], dy = p[i][s + 1][1] - p[i][s][1];
                    float u = SDL_clamp(((fx - p[i][s][0]) * dx + (fy - p[i][s][1]) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
                    float ex = fx - p[i][s][0] - u * dx, ey = fy - p[i][s][1] - u * dy;
                    best = SDL_min(best, SDL_sqrtf(ex * ex + ey * ey));
                }
                b[q * 4] = 0xab; b[q * 4 + 1] = 0xa5; b[q * 4 + 2] = 0xb8;   /* C_MUTED */
                b[q * 4 + 3] = (Uint8)(255 * SDL_clamp((0.8f - best) * K + 0.5f, 0.0f, 1.0f));
            }
            if ((t[i] = mask(n, n))) SDL_UpdateTexture(t[i], NULL, b, n * 4);
            SDL_free(b);
        }
        made = K;
    }
    SDL_FRect d = { dots(x), dots(y), (float)n, (float)n };
    if (t[down]) SDL_RenderTexture(ren, t[down], NULL, &d);
}
static void picture(int i, float x, float y) {   /* installer_brand.h's, baked at twice their size */
    static SDL_Texture *t[2];
    static const struct { const unsigned char *p; size_t n; float w, h; } a[2] = { { rail_png, sizeof rail_png, rail_w, rail_h }, { soon_png, sizeof soon_png, soon_w, soon_h } };
    if (!t[i]) {
        SDL_Surface *s = SDL_LoadPNG_IO(SDL_IOFromConstMem(a[i].p, a[i].n), true);
        if (s) t[i] = SDL_CreateTextureFromSurface(ren, s);
        SDL_DestroySurface(s);
    }
    SDL_FRect d = { dots(x), dots(y), a[i].w * K, a[i].h * K };
    if (t[i]) SDL_RenderTexture(ren, t[i], NULL, &d);
}

/* ---- text: fonts F_SMALL .. F_TITLE. At K = 1 the letters drawn for that size are copied dot for dot, else the double
   sized ones are scaled ---- */
#define GLYPHS ((int)(sizeof font_glyph[0] / sizeof font_glyph[0][0]))
#define FTEX_W 2048
#define FTEX_H 1024
static SDL_Texture *ftex;
static short fpos[2 * F_N][256][2];
static void font_init(void) {   /* all letters in one white picture */
    SDL_Surface *s = SDL_CreateSurface(FTEX_W, FTEX_H, SDL_PIXELFORMAT_RGBA32);
    int x = 1, y = 1, row = 0;
    if (!s) return;
    SDL_FillSurfaceRect(s, NULL, SDL_MapSurfaceRGBA(s, 255, 255, 255, 0));
    for (int f = 0; f < 2 * F_N; f++) for (int c = 0; c < GLYPHS; c++) {
        int w = font_glyph[f][c].w, h = font_glyph[f][c].h;
        if (x + w + 2 > FTEX_W) { x = 1; y += row + 2; row = 0; }
        if (y + h + 2 > FTEX_H) { fprintf(stderr, "font picture too small\n"); break; }
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++)
            ((Uint8 *)s->pixels)[(y + j) * s->pitch + (x + i) * 4 + 3] = font_px[font_glyph[f][c].off + (unsigned)(j * w + i)];
        fpos[f][c][0] = (short)x; fpos[f][c][1] = (short)y;
        x += w + 2;
        if (h > row) row = h;
    }
    ftex = SDL_CreateTextureFromSurface(ren, s);
    SDL_DestroySurface(s);
}
static int font_index(Uint32 c) { return c >= 32 && c < 127 ? (int)c - 32 : c >= 160 && c < 256 ? (int)c - 160 + 95 : c == 0x2022 ? 191 : '?' - 32; }
static float line_h(int f) { return SDL_roundf((float)font_em[f] * 1.36f); }
/* the first n bytes of t: their width; drawn with the top of the line at y when show is set */
static float text_n(float x, float y, int f, unsigned c, const char *t, size_t n, int show) {
    const int s = K == 1 ? f : f + F_N;
    const float m = K == 1 ? 1 : 0.5f, x0 = x, base = dots(y + SDL_roundf((float)font_em[f] * 1.06f));
    const char *end = t + SDL_strnlen(t, n);
    if (show) SDL_SetTextureColorMod(ftex, (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c);
    while (t < end) {
        size_t left = (size_t)(end - t);
        int g = font_index(SDL_StepUTF8(&t, &left));
        SDL_FRect a = { fpos[s][g][0], fpos[s][g][1], font_glyph[s][g].w, font_glyph[s][g].h };
        SDL_FRect b = { x * K + (float)font_glyph[s][g].x * m * K, base - (float)font_glyph[s][g].y * m * K, a.w * m * K, a.h * m * K };
        if (K == 1) b.x = SDL_roundf(b.x);
        b.w = SDL_max(b.w, 1);   /* a hyphen: SDL's software renderer drops what is less than a dot high */
        b.h = SDL_max(b.h, 1);
        if (show && a.w > 0) SDL_RenderTexture(ren, ftex, &a, &b);
        x += (float)font_glyph[s][g].adv * m;
    }
    return x - x0;
}
static float text_w(int f, const char *t) { return text_n(0, 0, f, 0, t, SIZE_MAX, 0); }
static float text(float x, float y, int f, unsigned c, const char *t) { return text_n(x, y, f, c, t, SIZE_MAX, 1); }
static void text_fit(float x, float y, int f, unsigned c, const char *t, float w) {   /* one line, shortened to fit */
    size_t n = strlen(t);
    if (text_w(f, t) <= w) { text(x, y, f, c, t); return; }
    float d = text_w(f, "...");
    while (n && text_n(0, 0, f, 0, t, n, 0) > w - d) do n--; while (n && (t[n] & 0xc0) == 0x80);
    text(x + text_n(x, y, f, c, t, n, 1), y, f, c, "...");
}
static float para(float x, float y, int f, float w, unsigned c, const char *t, int show) {   /* word wrap; its height */
    float y0 = y;
    if (w < 40) w = 40;
    while (*t) {
        size_t end = strcspn(t, "\n"), k = 0, i = 0;
        while (i < end) {   /* k = the last word end that fits */
            i++;
            i += strcspn(t + i, " \n");
            if (i > end) i = end;
            if (text_n(0, 0, f, 0, t, i, 0) > w) break;
            k = i;
        }
        if (!k) while (k < end) {   /* one long word (a path) */
            size_t j = k + 1;
            while ((t[j] & 0xc0) == 0x80) j++;
            if (k && text_n(0, 0, f, 0, t, j, 0) > w) break;
            k = j;
        }
        if (show) text_n(x, y, f, c, t, k, 1);
        y += line_h(f);
        t += k;
        if (*t == '\n') t++; else while (*t == ' ') t++;
    }
    return y - y0;
}

/* ---- input: every control registers its place while it is drawn; keys move the focus between last frame's places ---- */
typedef unsigned Id;
enum { L_PAGE, L_DIALOG, L_FILES, L_MSG, L_DROP, LAYERS };
enum { W_PLAIN, W_SLIDER, W_FIELD };
enum { HOT = 1, FOC = 2, HIT = 4, DOWN = 8 };
typedef struct { Id id; float x, y, w, h; int kind; } Place;
typedef struct { float y, full, view; } Scroll;
static Place now[400], last[400];
static int nnow, nlast, layer, top_layer, seed;
static Id focus_of[LAYERS], first_of[LAYERS], held;   /* first_of: where the keys start */
#define focus (focus_of[top_layer])
static float mx = -1, my = -1, wheel;
static int mdown, mup, clicks, kbd, activate, adjust, see_focus, quit, frames = 3;   /* frames: still to draw */
static Scroll *area;   /* the scrolling part being drawn */
static SDL_FRect clip;

static Id id_of(const char *s) {
    Id h = 2166136261u ^ (Id)seed * 16777619u;
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    return h ? h : 1;
}
static int inside(float x, float y, float w, float h) {
    return layer == top_layer && mx >= x && mx < x + w && my >= y && my < y + h &&
           (!area || (mx >= clip.x && mx < clip.x + clip.w && my >= clip.y && my < clip.y + clip.h));
}
static int place(Id id, float x, float y, float w, float h, int kind) {
    if (layer != top_layer || nnow == (int)SDL_arraysize(now)) return 0;
    now[nnow++] = (Place){ id, x, y, w, h, kind };
    int in = inside(x, y, w, h), f = in ? HOT : 0;
    if (in && mdown) { held = focus = id; kbd = 0; }
    if (held == id) f |= in && mup ? DOWN | HIT : DOWN;
    if (focus == id) {
        if (kbd) f |= FOC;
        if (activate) { activate = 0; f |= HIT; }
        if (area && see_focus) {
            if (y - 24 < clip.y) area->y -= clip.y - y + 24;
            else if (y + h + 24 > clip.y + clip.h) area->y += y + h + 24 - clip.y - clip.h;
            see_focus = 0;
            frames = 3;
        }
    }
    return f;
}
static const Place *last_place(Id id) { for (int i = 0; i < nlast; i++) if (last[i].id == id) return &last[i]; return NULL; }
static void go(int dx, int dy) {   /* the nearest control that way */
    const Place *c = last_place(focus), *best = NULL, *any = NULL;   /* any: sideways, when nothing is in the same row */
    float score = 1e9f, score_any = 1e9f;
    kbd = see_focus = 1;
    if (!c) { focus = last_place(first_of[top_layer]) ? first_of[top_layer] : nlast ? last[0].id : 0; return; }
    for (int i = 0; i < nlast; i++) {
        const Place *p = &last[i];
        float along = dx ? (dx > 0 ? p->x - c->x - c->w : c->x - p->x - p->w) : dy > 0 ? p->y - c->y - c->h : c->y - p->y - p->h;
        float side = dx ? SDL_max(p->y - c->y - c->h, c->y - p->y - p->h) : SDL_max(p->x - c->x - c->w, c->x - p->x - p->w);
        float off = dx ? SDL_fabsf(p->y + p->h / 2 - c->y - c->h / 2) : SDL_fabsf(p->x - c->x);
        if (p == c || along < -4) continue;
        float s = SDL_max(along, 0) + SDL_max(side, 0) * 2 + off * 0.1f;
        if (dx && side > 0) { if (s < score_any) { score_any = s; any = p; } continue; }
        if (s < score) { score = s; best = p; }
    }
    if (!best) best = any;
    if (best) focus = best->id;
}
static void step_focus(int d) {   /* Tab */
    int i = -1;
    kbd = see_focus = 1;
    if (!nlast) return;
    for (int k = 0; k < nlast; k++) if (last[k].id == focus) i = k;
    focus = last[i < 0 ? 0 : (i + d + nlast) % nlast].id;
}

/* A part that scrolls when its content is taller; the bar shows only then */
static float scroll_begin(Scroll *s, float x, float y, float w, float h) {   /* returns the content's y */
    s->view = h;
    if (inside(x, y, w, h) && wheel != 0) { s->y -= wheel * 48; wheel = 0; frames = 3; }
    s->y = SDL_clamp(s->y, 0, SDL_max(0, s->full - h));
    clip = (SDL_FRect){ x, y, w, h };
    if (s->full > h + 1) {
        float len = SDL_max(24, h * h / s->full), by = y + (h - len) * s->y / (s->full - h);
        int f = inside(x + w - 12, y, 12, h);
        if (f && mdown) held = id_of("bar") ^ (Id)(uintptr_t)s;
        if (held == (id_of("bar") ^ (Id)(uintptr_t)s)) { s->y = SDL_clamp((my - y - len / 2) / (h - len), 0, 1) * (s->full - h); f = 1; }
        box(x + w - 8, by, 6, len, 3, f ? C_MUTED : C_EDGE);
    }
    area = s;
    SDL_FRect d = rect(x, y, w, h);
    SDL_Rect r = { (int)d.x, (int)d.y, (int)d.w, (int)d.h };
    SDL_SetRenderClipRect(ren, &r);
    return y - SDL_roundf(s->y * K) / K;
}
static void scroll_end(float y_end) {
    float full = y_end - clip.y + area->y;
    if (SDL_fabsf(full - area->full) > 1) frames = SDL_max(frames, 2);
    area->full = full;
    area = NULL;
    SDL_SetRenderClipRect(ren, NULL);
}

/* ---- controls ---- */
enum { B_NORMAL, B_GO, B_PLAY, B_QUIET, B_FOLD };
static const struct { int font; float px, py; } blook[] = { { F_BODY, 16, 8 }, { F_BOLD, 22, 8 }, { F_PLAY, 56, 13 }, { F_BODY, 14, 8 }, { F_HEAD, 2, 5 } };
static size_t label_n(const char *l) { const char *h = strstr(l, "##"); return h ? (size_t)(h - l) : strlen(l); }   /* "Text##which one" */
static float button_w(const char *l, int look) { return SDL_ceilf(text_n(0, 0, blook[look].font, 0, l, label_n(l), 0)) + 2 * blook[look].px; }
static float button_h(int look) { return line_h(blook[look].font) + 2 * blook[look].py; }
static int button_at(float x, float y, float w, const char *l, int look, int on) {
    const float h = button_h(look), tw = text_n(0, 0, blook[look].font, 0, l, label_n(l), 0);
    const int go_ = look == B_GO || look == B_PLAY, bare = look == B_QUIET || look == B_FOLD;
    int f = on ? place(id_of(l), x, y, w, h, W_PLAIN) : 0;
    unsigned c = go_ ? C_ACC : bare ? C_BG : C_FIELD, t = go_ ? C_WHITE : look == B_QUIET ? C_MUTED : C_TEXT;
    if (look == B_PLAY && on && layer == top_layer) first_of[layer] = id_of(l);
    if (!on) { c = go_ ? C_FIELD : C_BG; t = C_OFF; }
    else if ((f & DOWN) && (f & HOT)) c = go_ ? C_ACC_LO : C_LINE;
    else if (f & (HOT | FOC)) c = go_ ? C_ACC_HI : bare ? C_FIELD : C_HOVER;
    if (look == B_QUIET && (f & HOT)) t = C_TEXT;
    if (f & FOC) edged(x, y, w, h, 5, 2, go_ ? C_WHITE : C_SOFT, c);
    else if (!bare || c != C_BG) box(x, y, w, h, 5, c);
    text_n(look == B_FOLD ? x + blook[look].px + 20 : SDL_roundf(x + (w - tw) / 2), y + blook[look].py, blook[look].font, t, l, label_n(l), 1);
    return (f & HIT) != 0;
}
static int button(float *x, float y, const char *l, int look, int on, float gap) {   /* in a row: moves x on */
    float w = button_w(l, look), at = *x;
    *x += w + gap;
    return button_at(at, y, w, l, look, on);
}
static int button_r(float *x, float y, const char *l, int look, int on, float gap) {   /* the same from the right */
    float w = button_w(l, look);
    *x -= w;
    int hit = button_at(*x, y, w, l, look, on);
    *x -= gap;
    return hit;
}
static void draw_switch(float x, float y, int on, int foc, int dim) {
    if (foc) { box(x, y, 40, 24, 12, C_SOFT); box(x + 1.5f, y + 1.5f, 37, 21, 10.5f, C_BG); }
    box(x + 3, y + 3, 34, 18, 9, on ? C_ACC : dim ? C_OFF : C_EDGE);
    dot(x + (on ? 28 : 12), y + 12, 6, C_WHITE);
}
static int toggle(const char *id, float x, float y, int on, const char *label, int enabled) {   /* 24 high; 1 = flipped */
    int f = enabled ? place(id_of(id), x, y, 48 + text_w(F_BODY, label), 24, W_PLAIN) : 0;
    draw_switch(x, y, on, f & FOC, !enabled);
    text(x + 48, y + 3, F_BODY, enabled ? C_TEXT : C_OFF, label);
    return (f & HIT) != 0;
}
static int slider(const char *id, float x, float y, int v) {   /* 170 x 24, 0..100 in tens; the new value */
    int f = place(id_of(id), x, y, 170, 24, W_SLIDER);
    if (f & DOWN) v = SDL_clamp((int)SDL_roundf((mx - x - 9) / 152 * 10) * 10, 0, 100);
    if ((f & FOC) && adjust) { v = SDL_clamp(adjust > 0 ? (v + 10) / 10 * 10 : (v - 1) / 10 * 10, 0, 100); adjust = 0; }
    float at = 152 * (float)SDL_clamp(v, 0, 100) / 100;
    box(x + 7, y + 10, 156, 4, 2, C_EDGE);
    if (v > 0) box(x + 7, y + 10, at + 2, 4, 2, C_ACC_HI);
    dot(x + 9 + at, y + 12, 9, (f & FOC) ? C_SOFT : C_BG);
    dot(x + 9 + at, y + 12, 7, C_WHITE);
    return v;
}
static int tab_like(const char *l, float x, float y, float w, float h, int sel) { (void)sel; return place(id_of(l), x, y, w, h, W_PLAIN); }

/* drop-down: the list is drawn last, over everything; its answer reaches the control in the next frame */
static struct { Id id, got; int n, cur, val; float x, y, w, h; Scroll sc; char name[16][64]; } drop;
static int dropdown(Id id, float x, float y, float w, const char *const *name, int n, int cur, const char *shown) {   /* the pick or -1 */
    int f = place(id, x, y, w, 34, W_PLAIN), r = -1;
    if (drop.id == id) box(x, y, w, 34, 5, C_FIELD);
    if ((f & FOC) || drop.id == id) edged(x, y, w, 34, 5, 2, C_SOFT, C_FIELD);
    else box(x, y, w, 34, 5, (f & HOT) ? C_HOVER : C_FIELD);
    text_fit(x + 12, y + 8, F_BODY, C_TEXT, cur >= 0 ? name[cur] : shown, w - 40);
    chevron(x + w - 24, y + 10, 1);
    if (drop.got == id) { drop.got = 0; r = drop.val; }
    if (f & HIT) {
        memset(&drop, 0, sizeof drop);
        drop.id = id; drop.cur = cur; drop.x = x; drop.y = y; drop.w = w; drop.h = 34;
        for (int i = 0; i < n && i < 16; i++) snprintf(drop.name[drop.n++], sizeof drop.name[0], "%s", name[i]);
        focus_of[L_DROP] = 0;
        frames = 3;
    }
    return r;
}
static void draw_drop(void) {
    float need = (float)drop.n * 28 + 8, h = SDL_min(need, LH - 16), y = drop.y + drop.h + 2;
    if (y + h > LH - 8) y = drop.y - h - 2 >= 8 ? drop.y - h - 2 : LH - 8 - h;
    int out = mdown && !inside(drop.x, y, drop.w, h);
    edged(drop.x, y, drop.w, h, 4, 1, C_EDGE, C_FIELD);
    float iy = scroll_begin(&drop.sc, drop.x + 1, y + 4, drop.w - 2, h - 8);
    for (int i = 0; i < drop.n; i++, iy += 28) {
        char k[8];
        snprintf(k, sizeof k, "%d", i);
        if (!focus && i == SDL_max(drop.cur, 0)) { focus = id_of(k); see_focus = 1; }
        int f = place(id_of(k), drop.x + 1, iy, drop.w - 2, 28, W_PLAIN);
        if ((f & HOT) && !kbd) focus = id_of(k);
        if (focus == id_of(k)) box(drop.x + 1, iy, drop.w - 2, 28, 0, C_ACC);
        text_fit(drop.x + 12, iy + 5, F_BODY, focus == id_of(k) ? C_WHITE : C_TEXT, drop.name[i], drop.w - 24);
        if (f & HIT) { drop.got = drop.id; drop.val = i; out = 1; }
    }
    scroll_end(iy);
    if (out) { drop.id = 0; frames = 3; }
}

/* text field */
typedef struct { char b[PMAX]; int cur; } Field;
static Field *typing;   /* the one with the focus */
static void field_set(Field *f, const char *s) { snprintf(f->b, sizeof f->b, "%s", s); f->cur = (int)strlen(f->b); }
static void field_add(Field *f, const char *s) {
    size_t n = strcspn(s, "\r\n"), l = strlen(f->b);
    if (l + n >= sizeof f->b) return;
    memmove(f->b + f->cur + n, f->b + f->cur, l - (size_t)f->cur + 1);
    memcpy(f->b + f->cur, s, n);
    f->cur += (int)n;
}
static int field_key(Field *f, SDL_Keycode k, SDL_Keymod m) {   /* 1 = it was for the field */
    int a = f->cur, b = f->cur;
    while (a > 0 && (f->b[--a] & 0xc0) == 0x80) {}
    if (f->b[b]) do b++; while ((f->b[b] & 0xc0) == 0x80);
    if (k == SDLK_LEFT) f->cur = a;
    else if (k == SDLK_RIGHT) f->cur = b;
    else if (k == SDLK_HOME) f->cur = 0;
    else if (k == SDLK_END) f->cur = (int)strlen(f->b);
    else if (k == SDLK_BACKSPACE) { memmove(f->b + a, f->b + f->cur, strlen(f->b + f->cur) + 1); f->cur = a; }
    else if (k == SDLK_DELETE) memmove(f->b + f->cur, f->b + b, strlen(f->b + b) + 1);
    else if (k == SDLK_U && (m & SDL_KMOD_CTRL)) field_set(f, "");
    else if ((k == SDLK_V && (m & SDL_KMOD_CTRL)) || (k == SDLK_INSERT && (m & SDL_KMOD_SHIFT))) {
        char *t = SDL_GetClipboardText();
        if (t) field_add(f, t);
        SDL_free(t);
    } else return k == SDLK_SPACE;
    return 1;
}
static int field(const char *id, Field *f, float x, float y, float w, int secret) {   /* 34 high; 1 = Enter */
    int p = place(id_of(id), x, y, w, 34, W_FIELD), on = layer == top_layer && focus == id_of(id);
    char dotsb[PMAX];
    const char *t = f->b;
    size_t cur = (size_t)f->cur;
    if (secret) {   /* a bullet for each letter */
        size_t n = 0;
        cur = 0;
        for (int i = 0; f->b[i] && n + 4 < sizeof dotsb; i++) if ((f->b[i] & 0xc0) != 0x80) {
            if (i < f->cur) cur = n + 3;
            memcpy(dotsb + n, "\xe2\x80\xa2", 3);
            n += 3;
        }
        dotsb[n] = 0;
        t = dotsb;
    }
    if (on) typing = f;
    if (on) edged(x, y, w, 34, 5, 2, C_SOFT, C_FIELD); else edged(x, y, w, 34, 5, 1, C_EDGE, C_BG);
    if ((p & HOT) && mdown) {   /* the letter under the pointer */
        size_t i = 0;
        while (t[i] && text_n(0, 0, F_BODY, 0, t, i, 0) < mx - x - 10) do i++; while ((t[i] & 0xc0) == 0x80);
        if (!secret) f->cur = (int)i;
    }
    float room = w - 20, cx = text_n(0, 0, F_BODY, 0, t, cur, 0), off = on && cx > room ? cx - room : 0;
    if (area || !off) { if (off) { while (off > 0 && *t) { const char *u = t; do u++; while ((*u & 0xc0) == 0x80); float d = text_n(0, 0, F_BODY, 0, t, (size_t)(u - t), 0); off -= d; cx -= d; t = u; } } }
    size_t n = strlen(t);
    while (n && text_n(0, 0, F_BODY, 0, t, n, 0) > room + 2) do n--; while (n && (t[n] & 0xc0) == 0x80);
    text_n(x + 10, y + 8, F_BODY, C_TEXT, t, n, 1);
    if (on && SDL_GetTicks() / 500 % 2 == 0) box(x + 10 + SDL_min(cx, room), y + 8, 1, 18, 0, C_TEXT);
    return (p & HIT) && !mup;
}

/* ---- messages: what the player is told or asked; the answer goes to fn: 0, 1, 2 = the button, -1 = closed ---- */
static struct { int on, n, def; char text[2400]; const char *b[3]; void (*fn)(int); } msg;
static void ask(const char *text_, const char *a, const char *b, const char *c, int def, void (*fn)(int)) {
    memset(&msg, 0, sizeof msg);
    msg.on = 1; msg.fn = fn; msg.def = def;
    snprintf(msg.text, sizeof msg.text, "%s", text_);
    msg.b[msg.n++] = a;
    if (b) msg.b[msg.n++] = b;
    if (c) msg.b[msg.n++] = c;
    focus_of[L_MSG] = 0;
    frames = 3;
}
static void tell(const char *t) { ask(t, "OK", NULL, NULL, 0, NULL); }
static void tellf(const char *fmt, ...) {
    char b[2400];
    va_list ap;
    va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    tell(b);
}
static void answer(int i) {
    void (*fn)(int) = msg.fn;
    msg.on = 0;   /* fn may ask the next thing */
    frames = 3;
    if (fn) fn(i);
}
static void shade(void) {
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 140);
    SDL_RenderFillRect(ren, NULL);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}
static void draw_msg(void) {
    float bw = 0, w = 480;
    for (int i = 0; i < msg.n; i++) bw += button_w(msg.b[i], i == msg.def ? B_GO : B_NORMAL) + 8;
    w = SDL_max(w, bw + 40);
    float th = para(0, 0, F_BODY, w - 48, 0, msg.text, 0), h = th + 20 + 30 + 20 + 34 + 20;
    float x = SDL_roundf((LW - w) / 2), y = SDL_max(8, SDL_roundf((LH - h) / 2)), bx = x + w - 24;
    shade();
    edged(x, y, w, h, 8, 1, C_EDGE, C_BG);
    text(x + 24, y + 20, F_HEAD, C_TEXT, GAME_NAME);
    para(x + 24, y + 50, F_BODY, w - 48, C_TEXT, msg.text, 1);
    if (!focus) focus = id_of(msg.b[msg.def]);
    for (int i = msg.n - 1; i >= 0; i--)
        if (button_r(&bx, y + h - 54, msg.b[i], i == msg.def ? B_GO : B_NORMAL, 1, 8)) { answer(i); return; }
}

/* ---- choosing files: the system's dialog; where there is none (Gaming Mode), a list of our own ---- */
enum { P_DISC, P_MOVED, P_DEST, P_ZIP, P_MODDIR, P_LINK };
static const char *const pick_title[] = { "Your " GAME_NAME " disc image", "The disc image has moved. Where is it now?", "Install folder",
                                          "Mod (.zip)", "Mod folder (with mod.ini)", "Where should the shortcut go?" };
#define LINK_NAME "Rugrats - Search for Reptar.desktop"
static int pick_kind, pick_install;   /* pick_install: Install was pressed without a disc */
static char picked[PMAX], pick_err[200];
static SDL_AtomicInt pick_state;   /* 1 = a file was picked, 2 = no file dialog on this system */
static int pick_is_dir(void) { return pick_kind == P_DEST || pick_kind == P_MODDIR || pick_kind == P_LINK; }
static void SDLCALL on_pick(void *u, const char *const *files, int filter) {   /* may come from another thread */
    (void)u; (void)filter;
    if (!files) { snprintf(pick_err, sizeof pick_err, "%s", SDL_GetError()); SDL_SetAtomicInt(&pick_state, 2); return; }
    if (!files[0]) return;
    snprintf(picked, sizeof picked, "%s", files[0]);
    SDL_SetAtomicInt(&pick_state, 1);
}
static void pick(int kind) {
    static const SDL_DialogFileFilter disc[] = { { "PS1 disc image (.bin, .cue, .chd)", "bin;cue;chd;BIN;CUE;CHD" }, { "All files", "*" } };
    static const SDL_DialogFileFilter zip[] = { { "Mod (.zip)", "zip;ZIP" }, { "All files", "*" } };
    const char *t = getenv("RUGRATS_INSTALLER_PICK"), *home = getenv("HOME");   /* tests: the answer */
    pick_kind = kind;
    if (t) { snprintf(picked, sizeof picked, "%s", t); SDL_SetAtomicInt(&pick_state, 1); return; }
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetStringProperty(p, SDL_PROP_FILE_DIALOG_TITLE_STRING, pick_title[kind]);
    SDL_SetPointerProperty(p, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, win);
    if (home) SDL_SetStringProperty(p, SDL_PROP_FILE_DIALOG_LOCATION_STRING, home);
    if (!pick_is_dir()) {
        SDL_SetPointerProperty(p, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, (void *)(kind == P_ZIP ? zip : disc));
        SDL_SetNumberProperty(p, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, 2);
    }
    SDL_ShowFileDialogWithProperties(pick_is_dir() ? SDL_FILEDIALOG_OPENFOLDER : SDL_FILEDIALOG_OPENFILE, on_pick, NULL, p);
    SDL_DestroyProperties(p);
}
static char bdir[PMAX], (*bent)[256];
static int bn, files_on;
static Scroll bsc;
static int SDLCALL bcmp_(const void *a, const void *b) {
    const char *x = a, *y = b;
    int dx = x[strlen(x) - 1] == '/', dy = y[strlen(y) - 1] == '/';
    return dx != dy ? dy - dx : strcasecmp(x, y);
}
static SDL_EnumerationResult SDLCALL bone(void *u, const char *dir, const char *name) {
    char p[PMAX];
    SDL_PathInfo i;
    (void)u;
    if (name[0] == '.' || strlen(name) > 250 || snprintf(p, sizeof p, "%s%s", dir, name) >= PMAX || !SDL_GetPathInfo(p, &i))
        return SDL_ENUM_CONTINUE;
    int d = i.type == SDL_PATHTYPE_DIRECTORY;
    if (!d && (pick_is_dir() || !(pick_kind == P_ZIP ? has_ext(name, ".zip") : has_ext(name, ".bin") || has_ext(name, ".cue") || has_ext(name, ".chd"))))
        return SDL_ENUM_CONTINUE;
    bent = realloc(bent, sizeof *bent * (size_t)(bn + 1));
    snprintf(bent[bn++], sizeof *bent, "%s%s", name, d ? "/" : "");
    return SDL_ENUM_CONTINUE;
}
static void browse(const char *dir) {
    if (dir != bdir) snprintf(bdir, sizeof bdir, "%s", dir);
    bn = 1;
    bent = realloc(bent, sizeof *bent);
    strcpy(bent[0], "../");
    SDL_EnumerateDirectory(bdir, bone, NULL);
    SDL_qsort(bent + 1, (size_t)(bn - 1), sizeof *bent, bcmp_);
    files_on = 1;
    bsc.y = 0;
    focus_of[L_FILES] = 0;
    frames = 3;
}
static void draw_files(void) {
    const float w = SDL_min(760, LW - 40), h = SDL_min(600, LH - 40), x = SDL_roundf((LW - w) / 2), y = SDL_roundf((LH - h) / 2);
    float bx = x + w - 24;
    int open = -1;
    shade();
    edged(x, y, w, h, 8, 1, C_EDGE, C_BG);
    text(x + 24, y + 20, F_HEAD, C_TEXT, pick_title[pick_kind]);
    text_fit(x + 24, y + 46, F_BODY, C_MUTED, bdir, w - 48);
    float iy = scroll_begin(&bsc, x + 16, y + 74, w - 32, h - 74 - 74);
    for (int i = 0; i < bn; i++, iy += 28) {
        Id id = id_of(bent[i]);
        if (!focus && !i) focus = id;
        int f = place(id, x + 16, iy, w - 46, 28, W_PLAIN);
        if (focus == id || (f & HOT)) box(x + 16, iy, w - 46, 28, 5, focus == id ? C_SEL : C_FIELD);
        text_fit(x + 28, iy + 5, F_BODY, C_TEXT, bent[i], w - 70);
        if ((f & HIT) && (!mup || clicks >= 2 || bent[i][strlen(bent[i]) - 1] == '/')) open = i;
    }
    scroll_end(iy);
    if (button_r(&bx, y + h - 54, "Cancel", B_NORMAL, 1, 8)) { files_on = pick_install = 0; frames = 3; return; }
    if (pick_is_dir() && button_r(&bx, y + h - 54, "Use this folder", B_GO, 1, 8)) {
        snprintf(picked, sizeof picked, "%s", bdir);
        files_on = 0;
        SDL_SetAtomicInt(&pick_state, 1);
    }
    if (!open) {
        char *s = strrchr(bdir, '/');
        if (s) s[s == bdir] = 0;
        browse(bdir);
    } else if (open > 0) {
        char p[PMAX];
        if (snprintf(p, sizeof p, "%s%s%s", bdir, strcmp(bdir, "/") ? "/" : "", bent[open]) >= PMAX) return;
        size_t n = strlen(p);
        if (p[n - 1] == '/') { p[n - 1] = 0; browse(p); return; }
        strcpy(picked, p);
        files_on = 0;
        SDL_SetAtomicInt(&pick_state, 1);
    }
}

/* ---- the state of the pages ---- */
static int game_id, tab, cat;   /* rail row; 0 play, 1 settings, 2 mods; settings category */
static Field f_disc, f_dest, f_user, f_pass;
static int copy_disc, fold_open, installed, current, found, region;   /* installed..: refresh() */
static char disc_now[PMAX], game_was[PMAX];
static SDL_Process *playing;
enum { NSET = (int)SDL_arraysize(set_row), NTAB = (int)SDL_arraysize(set_tab) };
static int sval[NSET], sbase[NSET], explained = -3;   /* -1, -2: the two rows after the table */
static char said[80];   /* "Saved." and the like, until said_end */
static Uint64 said_end;
static int mod_sel, nmods;
static char mod_warn[2000];
static void press_play(void);

static int busy(void) { return st.running || bg.on || hd.on || playing; }
static void mods_refresh(const char *keep) {
    char k[64] = "";
    if (keep) snprintf(k, sizeof k, "%s", keep);   /* it may be a name ml_load() frees */
    nmods = installed ? ml_load(game, ini_path(), found ? disc_now : NULL) : 0;
    mod_sel = 0;
    for (int i = 0; i < nmods; i++) if (!strcmp(ml_get(i)->id, k)) mod_sel = i;
    mod_warn[0] = 0;
    if (nmods) ml_conflicts(mod_warn, sizeof mod_warn);
    frames = 3;
}
static void settings_load(void) {
    for (int i = 0; i < NSET; i++) sval[i] = sbase[i] = installed ? ini_num(ini_path(), set_row[i].sec, set_row[i].key, set_row[i].def) : set_row[i].def;
}
static void refresh(void) {   /* after anything that changed the game folder */
    installed = built();
    current = up_to_date();
    region = installed ? built_region() : -1;
    disc_now[0] = 0;
    if (installed) saved_disc(disc_now);
    found = disc_now[0] && fsize(disc_now) >= 0;
    if (installed && found && !f_disc.b[0]) field_set(&f_disc, disc_now);
    settings_load();
    mods_refresh(nmods ? ml_get(mod_sel)->id : NULL);
    if (!hd.on) {
        int n = installed ? ml_textures(game, HD_QUICK) : 0;
        if (n) snprintf(hd.msg, sizeof hd.msg, "Made so far: quick: %d textures", n); else hd.msg[0] = 0;
    }
}
static int dirty(void) {
    int n = 0;
    for (int i = 0; i < NSET; i++) n += sval[i] != sbase[i];
    return installed ? n : 0;
}
static void say(const char *s) { snprintf(said, sizeof said, "%s", s); said_end = SDL_GetTicks() + 2500; }
static int settings_save(void) {
    const char *ini = ini_path();
    for (int i = 0; i < NSET; i++) {
        const SetRow *r = &set_row[i];
        int has = ini_has(ini, r->sec, r->key);
        if ((has ? ini_num(ini, r->sec, r->key, r->def) != sval[i] : sval[i] != r->def) && !ini_put(ini, r->sec, r->key, sval[i])) {
            tellf("Couldn't write %s.", ini);
            return 0;
        }
        sbase[i] = sval[i];
    }
    say("Saved.");
    return 1;
}
static void (*after_ask)(void);
static void on_save_ask(int a) {
    if (a == 0 && !settings_save()) return;
    if (a == 1) settings_load();
    if (a == 0 || a == 1) after_ask();
}
static int settings_ask(const char *before, void (*then)(void)) {   /* 0 = asked: then() follows on Yes or No */
    char b[200];
    if (!dirty()) return 1;
    snprintf(b, sizeof b, "You changed settings and did not save them.\n\nSave them before %s?", before);
    after_ask = then;
    ask(b, "Yes", "No", "Cancel", 0, on_save_ask);
    return 0;
}
static void do_quit(void) { quit = 1; }

static void start_install(const char *disc, const char *dest, int copy) {
    char d[PMAX];
    if (busy()) return;
    if (dest[0] == '~' && (dest[1] == '/' || !dest[1]) && getenv("HOME")) snprintf(d, sizeof d, "%s%s", getenv("HOME"), dest + 1);
    else snprintf(d, sizeof d, "%s", *dest ? dest : dflt_game);
    for (size_t n = strlen(d); n > 1 && d[n - 1] == '/';) d[--n] = 0;
    if (d[0] != '/' || !d[1]) { tell("The install folder must be a full path, like ~/Games/Rugrats."); return; }
    strcpy(game_was, game);
    strcpy(game, d);
    snprintf(job_disc, sizeof job_disc, "%s", disc);
    job_copy = copy;
    memset(&st, 0, sizeof st);
    st.running = 1;
    logn = 0;
    SDL_SetAtomicInt(&cancel, 0);
    game_id = tab = 0;
    SDL_DetachThread(SDL_CreateThread(worker, "build", NULL));
}
static void press_install(void) {
    if (!f_disc.b[strspn(f_disc.b, " ")]) { pick_install = 1; pick(P_DISC); return; }
    if (installed && dirty() && !settings_ask("installing", press_install)) return;
    start_install(f_disc.b, f_dest.b, copy_disc);
}
static void install_over(void) {   /* the worker is done */
    int stopped = SDL_GetAtomicInt(&cancel);
    st.done = 0;
    if (st.ok) {
        if (cfg[0]) {
            char d[PMAX];
            snprintf(d, sizeof d, "%s", cfg);
            *strrchr(d, '/') = 0;
            SDL_CreateDirectory(d);
            plat_ini_set(cfg, "launcher", "install_dir", game);
        }
        field_set(&f_dest, game);
        fold_open = 0;
    } else strcpy(game, game_was);
    refresh();
    if (st.ok) tell("Installed. Press Play to start the game.");
    else if (stopped) logs("Stopped. Nothing was changed.");
    else { logs("FAILED: %s", st.err); tell(st.err); }
}

static void play_start(void) {
    char exe[PMAX];
    const char *av[] = { pj(exe, game, "rugrats"), NULL };
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);   /* the controller is the game's now */
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)av);
    SDL_SetStringProperty(p, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, game);
    playing = SDL_CreateProcessWithProperties(p);
    SDL_DestroyProperties(p);
    if (!playing) { SDL_InitSubSystem(SDL_INIT_GAMEPAD); tellf("Can't start the game: %s", SDL_GetError()); return; }
    SDL_HideWindow(win);
}
static void play_over(void) {
    SDL_DestroyProcess(playing);
    playing = NULL;
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    SDL_ShowWindow(win);
    SDL_RaiseWindow(win);
    refresh();   /* the game's F1 menu may have changed settings */
}
static void press_play(void) {
    if (busy()) return;
    if (!installed) { press_install(); return; }
    if (!settings_ask("playing", press_play)) return;
    if (!found) pick(P_MOVED);
    else if (!current) start_install(disc_now, game, 0);
    else play_start();
}
static void (*bg_over)(int);   /* what follows the longer job */
static void after_moved(int ok) { refresh(); if (ok) press_play(); else tell(bg.msg); }
static void after_tell(int ok) { (void)ok; tell(bg.msg); }

/* mods */
static char mod_src[PMAX], mod_id[64], mod_err[400];
static int mod_replace, mod_got;
static int mod_job(void) { mod_got = ml_add(game, mod_src, mod_replace, mod_id, sizeof mod_id, mod_err, sizeof mod_err); return 1; }
static void mod_add(int replace);
static void on_replace(int a) { if (!a) mod_add(1); else if (mod_err[0]) tellf("Can't add the mod:\n%s", mod_err); }
static void after_mod(int ok) {
    char b[600];
    (void)ok;
    if (mod_got < 0) { snprintf(b, sizeof b, "%s.\n\nReplace it?", mod_err); ask(b, "Yes", "No", NULL, 0, on_replace); return; }
    if (!mod_got) { tellf("Can't add the mod:\n%s", mod_err); return; }
    mods_refresh(mod_id);
    if (nmods && !strcmp(ml_get(mod_sel)->id, mod_id) && ml_get(mod_sel)->err[0])
        tellf("Added '%s', but the game will not load it:\n%s", mod_id, ml_get(mod_sel)->err);
}
static void mod_add(int replace) { mod_replace = replace; mod_err[0] = 0; bg_over = after_mod; bg_start(mod_job, "Adding the mod..."); }
static void mod_write(int *order, int *on, int sel) {
    char keep[64];
    snprintf(keep, sizeof keep, "%s", ml_get(sel)->id);
    if (!ml_save(order, on, nmods)) tellf("Couldn't write %s.", ini_path());
    mods_refresh(keep);
}
static void mod_toggle(int i) {   /* on: last of the enabled ones; off: first among the rest */
    int order[512], on[512], n = 0, k = 0;
    const MlMod *m = ml_get(i);
    if (!m || nmods > 512) return;
    if (m->err[0]) { tellf("%s can't be turned on:\n%s", m->id, m->err); return; }
    for (int j = 0; j < nmods; j++) if (j != i) n += ml_get(j)->on;
    for (int j = 0; j < nmods; j++) {
        if (k == n) { order[k] = i; on[k++] = !m->on; }
        if (j != i) { order[k] = j; on[k++] = ml_get(j)->on; }
    }
    if (k < nmods) { order[k] = i; on[k] = !m->on; }
    mod_write(order, on, i);
}
static void mod_move(int i, int d) {
    int order[512], on[512];
    if (nmods > 512) return;
    for (int j = 0; j < nmods; j++) { order[j] = j; on[j] = ml_get(j)->on; }
    order[i] = i + d;
    order[i + d] = i;
    mod_write(order, on, i);
}
static void on_mod_remove(int a) {
    if (a != 0) return;
    if (!ml_remove(mod_sel)) tell("Couldn't delete all of the mod's files.");
    mods_refresh(NULL);
}

static void on_dialog_pick(void) {   /* a file or folder was chosen */
    char err[600], to[PMAX];
    if (pick_kind == P_DISC) {
        field_set(&f_disc, picked);
        if (pick_install) { pick_install = 0; press_install(); }
    } else if (pick_kind == P_DEST) field_set(&f_dest, picked);
    else if (pick_kind == P_MOVED) { strcpy(moved, picked); bg_over = after_moved; bg_start(relocate_job, "Checking your disc image..."); }
    else if (pick_kind == P_LINK) {
        if (make_shortcut(pj(to, picked, LINK_NAME), err, sizeof err)) tellf("Shortcut made:\n%s\n\nIt starts the game directly (no launcher).", to);
        else tell(err);
    } else { strcpy(mod_src, picked); mod_add(0); }
}
static void on_shortcut(int a) {
    char err[600], d[PMAX], to[PMAX];
    const char *x = getenv("XDG_DATA_HOME"), *h = getenv("HOME");
    if (a == 1) pick(P_LINK);
    if (a != 0) return;
    if (x && *x == '/') pj(d, x, "applications"); else pj(d, h ? h : "/tmp", ".local/share/applications");
    SDL_CreateDirectory(d);
    if (make_shortcut(pj(to, d, LINK_NAME), err, sizeof err)) tell("The game is in your application menu now, as '" GAME_NAME "'.\n\nIt starts directly (no launcher).");
    else tell(err);
}
static void on_steam(int a) { if (!a) { bg_over = after_tell; bg_start(steam_restart_job, "Closing Steam..."); } }
static void ask_steam_restart(const char *why) {
    char b[600];
    if (in_gamescope()) {   /* closing Steam would end the session */
        tellf("%s\n\nLook in your library under Non-Steam. If it isn't there, switch to Desktop Mode, start this launcher there and press Add to Steam.", why);
        return;
    }
    snprintf(b, sizeof b, "%s Its list can be changed while Steam is closed.\n\n"
             "OK = close Steam, add the game, then start Steam again\nCancel = do nothing", why);
    ask(b, "OK", "Cancel", NULL, 0, on_steam);
}
static void after_live(int ok) { if (ok) tell(bg.msg); else ask_steam_restart(bg.msg); }
static void press_steam(void) {
    char d[PMAX];
    if (!steam_config(d)) { tell(bg.msg); return; }
    if (!steam_running()) { bg_over = after_tell; bg_start(steam_job, "Adding the game to Steam..."); return; }
    const int has = steam_has();
    if (has == 2) { tell("'" GAME_NAME "' is in your Steam library already (non-Steam games).\n\nIf you don't see it, restart Steam."); return; }
    if (has == 1) { ask_steam_restart("Your Steam library has the game from another folder."); return; }   /* Steam would add a second one */
    bg_over = after_live;
    bg_start(steam_live_job, "Adding the game to Steam...");
}
static void run_uninstall(int purge) {
    char err[600];
    if (!uninstall(purge, err, sizeof err)) tell(err);
    field_set(&f_disc, "");
    refresh();
    if (!installed) tab = 0;
}
static void on_purge(int a) { if (!a) run_uninstall(1); }
static void on_uninstall(int a) {
    char b[PMAX + 200];
    if (a == 0) run_uninstall(0);
    if (a != 1) return;
    snprintf(b, sizeof b, "Delete rugrats.ini and every save in\n%s/saves ?\n\nThis can't be undone.", game);
    ask(b, "Delete them", "Cancel", NULL, 1, on_purge);
}
static void open_folder(const char *sub) {
    char p[PMAX], u[PMAX * 3 + 8] = "file://";
    size_t l = 7;
    if (*sub) SDL_CreateDirectory(pj(p, game, sub)); else strcpy(p, game);
    for (const char *s = p; *s && l + 4 < sizeof u; s++) {
        if (SDL_isalnum((unsigned char)*s) || strchr("/-_.~", *s)) { u[l++] = *s; u[l] = 0; }
        else l += (size_t)snprintf(u + l, sizeof u - l, "%%%02X", (unsigned char)*s);
    }
    if (!SDL_OpenURL(u)) tellf("Can't open the folder: %s\n\n%s", SDL_GetError(), p);
}

/* ---- dialogs ---- */
enum { D_NONE, D_KEYS, D_RA };
static int dialog, waiting = -1;   /* waiting: the row that takes the next key */
static int dkey[BINDS], dpad[BINDS], ra_logged, ra_on, ra_sent;   /* ra_sent: a login was started, its answer not shown yet */
static char dmsg[600], ra_name[128];
static Scroll dsc;
static void ra_show(void) { ra_state(ra_name, sizeof ra_name, &ra_logged, &ra_on); }
static void open_dialog(int d) {
    if (!installed) { tell("Install the game first."); return; }
    dialog = d;
    dmsg[0] = 0;
    waiting = -1;
    focus_of[L_DIALOG] = 0;
    dsc.y = 0;
    frames = 3;
    if (d == D_RA) {
        ra_show();
        field_set(&f_user, ra_name);
        field_set(&f_pass, "");
        seed = L_DIALOG;
        focus_of[L_DIALOG] = id_of(ra_name[0] ? "pass" : "user");
        return;
    }
    for (int i = 0; i < BINDS; i++) { dkey[i] = bind_row[i].vk; dpad[i] = bind_row[i].pad; }
    for (int i = 0; i < BINDS; i++) {   /* the game's rules: bad values ignored, doubles swapped away */
        char k[32], v[32];
        snprintf(k, sizeof k, "key_%s", bind_row[i].ini);
        int vk = ini_num(ini_path(), "bindings", k, bind_row[i].vk);
        if (!key_reserved(vk)) bind_swap(dkey, i, vk);
        snprintf(k, sizeof k, "pad_%s", bind_row[i].ini);
        plat_ini_get(ini_path(), "bindings", k, "", v, sizeof v);
        for (int p = 0; p < BINDS; p++) if (!strcasecmp(v, pad_id[p])) { bind_swap(dpad, i, p); break; }
    }
}
static void take_key(SDL_Scancode sc) {
    int vk = 0;
    if (sc == SDL_SCANCODE_ESCAPE) { waiting = -1; return; }
    if (sc == SDL_SCANCODE_RSHIFT || sc == SDL_SCANCODE_RCTRL || sc == SDL_SCANCODE_RALT) sc = (SDL_Scancode)(sc - 4);
    if (sc == SDL_SCANCODE_KP_ENTER) sc = SDL_SCANCODE_RETURN;
    for (int v = 1; v < 255 && !vk; v++) if (vk_to_sc(v) == sc) vk = v;
    if ((sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) || sc == SDL_SCANCODE_TAB || (vk && key_reserved(vk)))
        snprintf(dmsg, sizeof dmsg, "That key is reserved (Esc, Tab, F1-F12, J/L/I/K). Try another.");
    else if (!vk) snprintf(dmsg, sizeof dmsg, "The game doesn't know that key. Try another.");
    else { bind_swap(dkey, waiting, vk); waiting = -1; dmsg[0] = 0; }
}
static float dialog_box(float w, float h, const char *title, float *x) {   /* returns the y below the title */
    *x = SDL_roundf((LW - w) / 2);
    float y = SDL_max(8, SDL_roundf((LH - h) / 2));
    shade();
    edged(*x, y, w, h, 8, 1, C_EDGE, C_BG);
    text(*x + 24, y + 18, F_HEAD, C_TEXT, title);
    return y + 48;
}
static void draw_keys(void) {
    static const char T[] = "One keyboard key and one controller button per PS1 button. Click a key to change it, then press the new key (Esc cancels). "
        "Taking a key or button that is already used swaps the two. Reserved: Esc, Tab, F1-F12, J/L/I/K; L3 / R3 / PS and the right stick can't be "
        "bound. The game's F1 menu has the same page (there you can press the controller button too).";
    const float w = 568, iw = w - 48, th = para(0, 0, F_BODY, iw, 0, T, 0), rest = 48 + th + 12 + 24 + 34 + 34 + 34, rows = BINDS * 38;
    const float h = SDL_min(LH - 16, rest + rows);
    float x, y = dialog_box(w, h, "Control Bindings", &x);
    x += 24;
    para(x, y, F_BODY, iw, C_MUTED, T, 1);
    y += th + 12;
    text(x, y, F_BOLD, C_MUTED, "PS1 button");
    text(x + 100, y, F_BOLD, C_MUTED, "Keyboard");
    text(x + 300, y, F_BOLD, C_MUTED, "Controller");
    y += 24;
    float vh = h - rest, iy = scroll_begin(&dsc, x, y, iw + 12, vh);
    for (int i = 0; i < BINDS; i++, iy += 38) {
        char l[80];
        text(x, iy + 10, F_BODY, C_TEXT, bind_row[i].label);
        snprintf(l, sizeof l, "%s##%d", waiting == i ? "Press a key..." : key_label(dkey[i]), i);
        seed = L_DIALOG + 10 * (i + 1);   /* the same control whatever its label is */
        const char *full = l;
        Id id = id_of("key");
        int f = place(id, x + 100, iy + 2, 180, 34, W_PLAIN);
        unsigned c = waiting == i ? C_ACC : (f & (HOT | FOC)) ? C_HOVER : C_FIELD;
        if (f & FOC) edged(x + 100, iy + 2, 180, 34, 5, 2, C_SOFT, c); else box(x + 100, iy + 2, 180, 34, 5, c);
        text_n(SDL_roundf(x + 190 - text_n(0, 0, F_BODY, 0, full, label_n(full), 0) / 2), iy + 10, F_BODY, C_TEXT, full, label_n(full), 1);
        if (f & HIT) { waiting = i; dmsg[0] = 0; frames = 3; }
        int p = dropdown(id_of("pad"), x + 300, iy + 2, 190, pad_name, BINDS, dpad[i], "");
        if (p >= 0) bind_swap(dpad, i, p);
        seed = L_DIALOG;
    }
    scroll_end(iy);
    y += vh + 8;
    text(x, y, F_BODY, C_SOFT, dmsg);
    y += 26;
    float l = x, r = x + iw;
    if (button(&l, y, "Reset to defaults", B_QUIET, 1, 0)) {
        for (int i = 0; i < BINDS; i++) { dkey[i] = bind_row[i].vk; dpad[i] = bind_row[i].pad; }
        waiting = -1;
    }
    if (button_r(&r, y, "Save", B_GO, 1, 8)) {
        int ok = 1;
        for (int i = 0; i < BINDS && ok; i++) {
            char k[32];
            snprintf(k, sizeof k, "key_%s", bind_row[i].ini);
            ok = ini_put(ini_path(), "bindings", k, dkey[i]);
            snprintf(k, sizeof k, "pad_%s", bind_row[i].ini);
            ok = ok && plat_ini_set(ini_path(), "bindings", k, pad_id[dpad[i]]);
        }
        if (ok) { dialog = D_NONE; say("Control bindings saved."); } else tellf("Couldn't write %s.", ini_path());
    }
    if (button_r(&r, y, "Cancel", B_NORMAL, 1, 0)) dialog = D_NONE;
}
static void draw_ra(void) {
    static const char T[] = "Earn the RetroAchievements set for Rugrats: Search for Reptar while you play. RetroAchievements allows PC ports like this one in "
        "casual (softcore) mode only, so unlocks count as casual. You need a free account from retroachievements.org.\n\nYour password is sent only to "
        "RetroAchievements and is not saved: the game keeps a login token in retroachievements.json.\n\nPowered by RetroAchievements (retroachievements.org).";
    const float w = 508, iw = w - 48, th = para(0, 0, F_BODY, iw, 0, T, 0), mh = SDL_max(18, para(0, 0, F_BODY, iw, 0, dmsg, 0));
    const int sending = SDL_GetAtomicInt(&ra_busy);
    float x, y = dialog_box(w, 48 + th + 12 + 30 + 42 + 42 + 34 + 8 + mh + 12 + 34 + 20, "RetroAchievements", &x), l, r;
    char b[200];
    x += 24;
    para(x, y, F_BODY, iw, C_MUTED, T, 1);
    y += th + 12;
    if (ra_logged) snprintf(b, sizeof b, "Logged in as %s", ra_name);
    text_fit(x, y, F_HEAD, C_TEXT, ra_logged ? b : "Not logged in", iw);
    y += 30;
    text(x, y + 8, F_BODY, C_TEXT, "User name");
    int enter = field("user", &f_user, x + 90, y, iw - 90, 0);
    y += 42;
    text(x, y + 8, F_BODY, C_TEXT, "Password");
    enter |= field("pass", &f_pass, x + 90, y, iw - 90, 1);
    y += 42;
    if (toggle("ra_on", x, y + 5, ra_logged && ra_on, "Earn achievements while playing", ra_logged && !sending)) {
        ra_on = !ra_on;
        if (!ini_put(ini_path(), RA, "enabled", ra_on)) tellf("Couldn't write %s.", ini_path());
        snprintf(dmsg, sizeof dmsg, "%s", ra_on ? "Achievements on." : "Achievements off (you stay logged in).");
    }
    y += 34 + 8;
    para(x, y, F_BODY, iw, C_SOFT, dmsg, 1);
    y += mh + 12;
    l = x;
    r = x + iw;
    if (button(&l, y, "Log out", B_QUIET, ra_logged && !sending, 0)) {
        if (!ra_logout()) tellf("Couldn't write %s.", ini_path());
        snprintf(dmsg, sizeof dmsg, "Logged out. The login token was removed.");
        ra_show();
    }
    if (button_r(&r, y, "Log in", B_GO, !sending, 8) || (enter && !sending)) {
        const char *u = f_user.b + strspn(f_user.b, " ");
        if (!*u || !f_pass.b[0]) snprintf(dmsg, sizeof dmsg, "Enter your RetroAchievements user name and password.");
        else {
            snprintf(ra_user, sizeof ra_user, "%.*s", (int)strcspn(u, " "), u);
            snprintf(ra_pass, sizeof ra_pass, "%s", f_pass.b);
            SDL_memset(f_pass.b, 0, sizeof f_pass.b);
            f_pass.cur = 0;
            snprintf(dmsg, sizeof dmsg, "Logging in...");
            SDL_SetAtomicInt(&ra_busy, ra_sent = 1);
            SDL_DetachThread(SDL_CreateThread(ra_thread, "login", NULL));
        }
    }
    if (button_r(&r, y, "Close", B_NORMAL, !sending, 0)) dialog = D_NONE;   /* a login writes the files this window writes too */
}

/* ---- pages. x, w: the page's place; y0: below the tabs ---- */
static void line(float x, float y, float w) { box(x, y, w, 1, 0, C_LINE); }
static void progress(float x, float y, float w, float f) {
    box(x, y, w, 6, 0, C_FIELD);
    box(x, y, w * SDL_clamp(f, 0, 1), 6, 0, C_ACC_HI);
}
static void draw_play(float x, float y0, float w) {
    static Scroll sc;
    static const char *const keyrow[] = { "F1", "options", "F5 / F7", "quick save / load", "F11", "fullscreen", "Esc", "quit" };
    const char *head, *more, *big = !installed ? "Install" : found && !current ? "Update" : "Play";
    char step_[160], what[80];
    const int work = busy();
    float bottom = LH, y = scroll_begin(&sc, x, y0, w, LH - y0), bx, iw = w - 12;
    SDL_LockMutex(mu);
    strcpy(step_, st.step);
    strcpy(what, bg.what);
    float frac = st.frac;
    int lines = SDL_min(logn, 200);
    SDL_UnlockMutex(mu);
    if (st.running) { head = "Installing"; more = SDL_GetAtomicInt(&cancel) ? "Stopping..." : step_[0] ? step_ : "Checking your disc, then building the game from it. This takes a few minutes."; }
    else if (playing) { head = "The game is running"; more = "The launcher comes back when you quit it."; }
    else if (bg.on) { head = what; more = "This takes a moment."; }
    else if (!installed) { head = "Not installed yet"; more = "Pick your own disc image of the game below, then press Install."; }
    else if (!found) { head = "The disc image is missing"; more = "It was moved or deleted. Play will ask you where it is now."; }
    else if (!current) { head = "Update ready"; more = "This version has a newer game. Building it again keeps your saves and settings."; }
    else { head = "Ready to play"; more = "The launcher comes back when you quit the game."; }
    y += 24;
    bx = x;
    if (button(&bx, y, big, B_PLAY, !work, 20)) press_play();
    float tw = x + iw - bx - (st.running ? 100 : 0);
    text_fit(bx, y + 5, F_HEAD, C_TEXT, head, tw);
    para(bx, y + 28, F_BODY, tw, C_MUTED, more, 1);
    if (st.running) {
        float rx = x + iw;
        if (button_r(&rx, y + 10, "Cancel", B_NORMAL, !SDL_GetAtomicInt(&cancel), 0)) SDL_SetAtomicInt(&cancel, 1);
    }
    y += button_h(B_PLAY);
    if (st.running) { progress(x, y + 18, iw, frac); y += 24; }
    if (installed) {
        char b[PMAX + 20];
        y += 22;
        const float fx = x + 112;
        if (region >= 0) { text(x, y + 3, F_BODY, C_MUTED, "Game version"); text(fx, y + 3, F_BODY, C_TEXT, disc_name[region]); y += 24; }
        text(x, y + 3, F_BODY, C_MUTED, "Disc image");
        snprintf(b, sizeof b, "%s%s", disc_now[0] ? disc_now : "None", found ? "" : "  (not found)");
        y += para(fx, y + 3, F_BODY, x + iw - fx, found ? C_TEXT : C_BAD, b, 1) + 6;
        text(x, y + 3, F_BODY, C_MUTED, "Installed in");
        y += para(fx, y + 3, F_BODY, x + iw - fx, C_TEXT, game, 1) + 6;
        y += 18;
        bx = x;
        float rx = x + iw;
        if (button(&bx, y, "Open game folder", B_NORMAL, 1, 8)) open_folder("");
        if (button(&bx, y, "Create shortcut...", B_NORMAL, 1, 8))
            ask("Where should the shortcut go?", "Application menu", "Choose a folder...", "Cancel", 0, on_shortcut);
        if (button(&bx, y, "Add to Steam", B_NORMAL, !work, 8)) press_steam();
        if (button_r(&rx, y, "Uninstall...", B_QUIET, !work, 0)) {
            char q[PMAX + 400];
            snprintf(q, sizeof q, "Uninstall the game from\n%s ?\n\nYour disc image is not touched (only a copy made by the installer is removed).\n\n"
                     "Yes = uninstall, keep my settings and saves\nNo = uninstall and DELETE my settings and saves too\nCancel = do nothing", game);
            ask(q, "Yes", "No", "Cancel", 2, on_uninstall);
        }
        y += 34;
    }
    y += 26;
    if (installed) {
        if (button_at(x, y, button_w("Reinstall or update", B_FOLD) + 20, "Reinstall or update", B_FOLD, 1)) fold_open = !fold_open;
        chevron(x + 4, y + 9, fold_open);
        y += button_h(B_FOLD);
    } else { text(x, y + 2, F_HEAD, C_TEXT, "Install options"); y += 26; }
    if (fold_open || !installed) {
        const float fx = x + 200, bw = button_w("Browse...", B_NORMAL), fw = x + iw - 4 - bw - 8 - fx;
        y += 8;
        y += para(x, y, F_BODY, iw, C_MUTED, DISC_TEXT, 1) + 12;
        text(x, y + 12, F_BODY, C_TEXT, "Disc image (.bin, .cue, .chd)");
        if (field("disc", &f_disc, fx, y + 4, fw, 0) && !work) press_install();
        if (button_at(fx + fw + 8, y + 4, bw, "Browse...##disc", B_NORMAL, !work)) pick(P_DISC);
        y += 42;
        text(x, y + 12, F_BODY, C_TEXT, "Install folder");
        field("dest", &f_dest, fx, y + 4, fw, 0);
        if (button_at(fx + fw + 8, y + 4, bw, "Browse...##dest", B_NORMAL, !work)) pick(P_DEST);
        y += 42 + 8;
        if (toggle("copy", fx, y, copy_disc, "Copy the disc image into the install folder", 1)) copy_disc = !copy_disc;
        y += 26;
        y += para(fx, y, F_BODY, x + iw - fx, C_MUTED, "About 600 MB. Otherwise the image must stay where it is. A .chd is always unpacked there.", 1);
        if (installed) {
            y += 12;
            bx = fx;
            if (button(&bx, y, "Check disc and reinstall / update", B_NORMAL, !work, 0)) press_install();
            y += 34;
        }
    }
    float keys_h = 16 + 18 + 18, room = bottom - keys_h - y - 16;
    if (lines) {   /* the last lines that fit */
        float h = SDL_max(room, 7 * 16 + 16);
        int n = SDL_min((int)((h - 16) / 16), lines);
        y += 16;
        box(x, y, iw, h, 0, C_FIELD);
        SDL_LockMutex(mu);
        for (int i = 0; i < n; i++) text_fit(x + 10, y + 8 + (float)i * 16, F_SMALL, C_MUTED, logl[(logn - n + i) % 200], iw - 20);
        SDL_UnlockMutex(mu);
        y += h;
    }
    y = SDL_max(y, y0 + sc.view - keys_h - sc.y) + 16;
    bx = x + text(x, y, F_BOLD, C_MUTED, "In game") + 18;
    for (int i = 0; i < 8; i += 2) {
        bx += text(bx, y, F_BODY, C_TEXT, keyrow[i]) + 5;
        bx += text(bx, y, F_BODY, C_MUTED, keyrow[i + 1]) + 20;
    }
    scroll_end(y + 36);
}

static const char *row_text(int i, char *b, size_t n, int v) {
    for (int k = 0; k < set_row[i].n; k++) if (set_row[i].val[k] == v) return set_row[i].name[k];
    snprintf(b, n, set_row[i].kind == K_SLIDER ? "%d%%" : "%d", v);   /* a value from a hand-edited ini */
    return b;
}
static void draw_settings(float x, float y0, float w) {
    static Scroll sc[NTAB];
    static const char *const xname[2] = { "Control bindings", "RetroAchievements" };
    static const char *const xhint[2] = { "Choose the keyboard key and controller button for each PS1 button.",
                                          "Log in to RetroAchievements to earn achievements while you play (casual mode)." };
    const float bar = LH - 63, cw = 116, ax = x + w - 224, sx = x + cw + 24, sw = ax - 16 - sx;
    char b[64];
    float y = y0 + 18;
    for (int i = 0; i < NTAB; i++, y += 36) {
        int f = tab_like(set_tab[i], x, y, cw, 34, cat == i);
        unsigned c = cat == i ? C_SEL : (f & (HOT | FOC)) ? C_FIELD : C_BG;
        if (f & FOC) edged(x, y, cw, 34, 5, 2, C_SOFT, c); else box(x, y, cw, 34, 5, c);
        text(x + 12, y + 8, F_BODY, cat == i || (f & HOT) ? C_WHITE : C_MUTED, set_tab[i]);
        if (f & HIT) cat = i;
    }
    y = scroll_begin(&sc[cat], sx, y0, sw, bar - y0);
    int first = 1;
    for (int k = 0; k < NSET + 2; k++) {
        const int i = k < NSET ? k : NSET - 1 - k;   /* -1, -2: the two buttons at the end of Game/Input */
        const SetRow *r = i >= 0 ? &set_row[i] : NULL;
        if (r ? r->tab != cat : strcmp(set_tab[cat], "Game/Input") != 0) continue;
        if (r && r->section[0]) { y += first ? 18 : 22; text(sx, y, F_BOLD, C_MUTED, r->section); y += 22; }
        else if (first) y += 14;
        first = 0;
        const char *name = r ? r->label : xname[-1 - i];
        const float cx = sx + 196;
        const Id was = focus;
        const int from = nnow;
        if (inside(sx, y, sw - 12, 38)) { if (!kbd) explained = i; }
        text_fit(sx, y + 10, F_BODY, explained == i ? C_SOFT : C_TEXT, name, 190);
        if (!r) {
            if (button_at(cx, y + 2, button_w(i == -1 ? "Change..." : "Account...", B_NORMAL), i == -1 ? "Change..." : "Account...", B_NORMAL, 1)) open_dialog(i == -1 ? D_KEYS : D_RA);
            if (i == -2) {
                char u[160];
                snprintf(u, sizeof u, "%s, %s", ra_name, ra_on ? "on" : "off");
                text_fit(cx + 12 + button_w("Account...", B_NORMAL), y + 10, F_BODY, C_MUTED, ra_logged ? u : "Not logged in", sw - 330);
            }
        } else if (r->kind == K_SWITCH) {
            if (toggle(r->key, cx, y + 7, sval[i] != 0, row_text(i, b, sizeof b, sval[i]), 1)) sval[i] = !sval[i];
        } else if (r->kind == K_SLIDER) {
            sval[i] = slider(r->key, cx, y + 7, sval[i]);
            const char *t = row_text(i, b, sizeof b, sval[i]);
            text(cx + 210 - text_w(F_BODY, t), y + 10, F_BODY, C_TEXT, t);
        } else {
            int cur = -1;
            for (int j = 0; j < r->n; j++) if (r->val[j] == sval[i]) cur = j;
            int p = dropdown(id_of(r->key), cx, y + 2, 190, r->name, r->n, cur, row_text(i, b, sizeof b, sval[i]));
            if (p >= 0) sval[i] = r->val[p];
        }
        if (kbd && nnow > from && now[from].id == was) explained = i;
        y += 38;
    }
    scroll_end(y + 16);
    y = y0 + 24;   /* what the row under the pointer does */
    if (explained < -2) {
        y += para(ax, y, F_HEAD, 224, C_TEXT, "About a setting", 1) + 6;
        para(ax, y, F_BODY, 224, C_MUTED, "Point at a setting to see what it does.", 1);
    } else {
        const int i = explained;
        y += para(ax, y, F_HEAD, 224, C_TEXT, i >= 0 ? set_row[i].label : xname[-1 - i], 1) + 6;
        y += para(ax, y, F_BODY, 224, C_MUTED, i >= 0 ? set_row[i].hint : xhint[-1 - i], 1) + 12;
        if (i >= 0) {
            char d[90];
            snprintf(d, sizeof d, "Default: %s", row_text(i, b, sizeof b, set_row[i].def));
            para(ax, y, F_BODY, 224, C_TEXT, d, 1);
        }
    }
    box(x - 4, bar, w + 4, LH - bar, 0, C_BG);   /* a long explanation ends at the bar */
    line(x, bar, w);
    int n = 0;
    for (int i = 0; i < NSET; i++) n += sval[i] != sbase[i];
    if (!installed) snprintf(b, sizeof b, "Install the game first.");
    else if (SDL_GetTicks() < said_end) snprintf(b, sizeof b, "%s", said);
    else if (n) snprintf(b, sizeof b, n > 1 ? "%d changes not saved" : "%d change not saved", n);
    else b[0] = 0;
    text(x, bar + 21, F_BODY, C_SOFT, b);
    float r = x + w;
    if (button_r(&r, bar + 13, "Save", B_GO, installed && n, 8)) settings_save();
    if (button_r(&r, bar + 13, "Undo changes", B_NORMAL, n > 0, 8)) settings_load();
    if (button_r(&r, bar + 13, "Defaults", B_QUIET, 1, 0)) for (int i = 0; i < NSET; i++) sval[i] = set_row[i].def;
}

static void draw_mods(float x, float y0, float w) {
    static Scroll sc;
    static const char T[] = "Mods change the game: cheats, memory patches, replaced game files and texture packs. Turn one on with its switch, a double-click or "
        "Space; mods lower in the list win over the ones above. Changes to mods with files apply at the next game start. In game: F1 > Game/Input > Mods.";
    static const char HD[] = "Every texture of the game at 4 times the detail, made from your own disc. Ready in a minute or two, nothing to download. The pack is added to "
        "the list above and switched on (GPU renderer). Textures you dumped (Settings > Game/Input > Dump textures) are included too. The sharper AI version "
        "can only be made with the Windows launcher; its pack works here too (Add folder).";
    const MlMod *m = nmods ? ml_get(mod_sel) : NULL;
    const int free_ = !busy();
    char b[900], hmsg[700];
    float y = y0 + 18, bx;
    y += para(x, y, F_BODY, w, C_MUTED, T, 1) + 10;
    /* from the bottom up: the list gets what is left */
    SDL_LockMutex(mu);
    strcpy(hmsg, hd.msg);
    float hf = hd.frac;
    SDL_UnlockMutex(mu);
    const float hh = para(0, 0, F_BODY, w, 0, HD, 0);
    float yb = LH - 16 - 34 - (hd.on ? 18 : 0);
    if (hd.on) progress(x, LH - 16 - 6, w, hf);
    bx = x;
    if (button(&bx, yb, "Make HD textures (quick)", B_NORMAL, installed && free_, 8)) {
        memset(&hd, 0, sizeof hd);
        hd.on = 1;
        snprintf(hd.msg, sizeof hd.msg, "Reading your disc...");
        SDL_SetAtomicInt(&hd_stop, 0);
        SDL_DetachThread(SDL_CreateThread(hd_thread, "hd", NULL));
    }
    if (hd.on && button(&bx, yb, "Stop", B_NORMAL, !SDL_GetAtomicInt(&hd_stop), 8)) SDL_SetAtomicInt(&hd_stop, 1);
    text_fit(bx + 8, yb + 8, F_BODY, C_MUTED, hmsg, x + w - bx - 8);
    yb -= 10 + hh;
    para(x, yb, F_BODY, w, C_MUTED, HD, 1);
    yb -= 26;
    text(x, yb, F_HEAD, C_TEXT, "HD textures");
    yb -= 15;
    line(x, yb, w);
    yb -= 14;
    if (m) snprintf(b, sizeof b, "%s%s", m->err[0] ? "Not loaded: " : "", m->err[0] ? m->err : m->desc);
    else snprintf(b, sizeof b, "%s", installed ? "Add one from a .zip or a folder." : "Install it on the Play page first.");
    yb -= SDL_max(18, para(0, 0, F_BODY, w, 0, b, 0));
    para(x, yb, F_BODY, w, C_MUTED, b, 1);
    yb -= 20;
    if (m) snprintf(b, sizeof b, "%s%s%s%s%s", m->name, m->version[0] ? " " : "", m->version, m->author[0] ? "  by " : "", m->author);
    else snprintf(b, sizeof b, "%s", bg.on ? bg.what : installed ? "No mods installed" : "The game is not installed");
    text_fit(x, yb, F_BODY, C_TEXT, b, w);
    if (mod_warn[0]) {
        yb -= 8 + para(0, 0, F_BODY, w, 0, mod_warn, 0);
        para(x, yb, F_BODY, w, C_BAD, mod_warn, 1);
    }
    yb -= 12 + 34;
    const int ed = m && free_;
    int act = 0;
    bx = x;
    if (button(&bx, yb, m && m->on ? "Turn off##on" : "Turn on##on", B_NORMAL, ed, 6)) act = 1;
    if (button(&bx, yb, "Move up", B_NORMAL, ed && m->on && mod_sel > 0, 6)) act = 2;
    if (button(&bx, yb, "Move down", B_NORMAL, ed && m->on && mod_sel + 1 < nmods && ml_get(mod_sel + 1)->on, 6)) act = 3;
    if (button(&bx, yb, "Remove...", B_QUIET, ed, 6)) act = 4;
    bx = x + w;
    if (button_r(&bx, yb, "Add folder...", B_NORMAL, installed && free_, 6)) pick(P_MODDIR);
    if (button_r(&bx, yb, "Add .zip...", B_NORMAL, installed && free_, 6)) pick(P_ZIP);
    if (button_r(&bx, yb, "Open folder", B_QUIET, installed, 6)) open_folder("mods");
    yb -= 10;
    /* the list */
    const float extra = SDL_max(0, (w - 12 - 64 - 70 - 220 - 150 - 190) / 3);
    const float c1 = x + 64, c2 = c1 + 220 + extra, c3 = c2 + 70, c4 = c3 + 150 + extra, end = x + w - 12;
    text(c1 + 4, y + 5, F_SMALL, C_MUTED, "Mod");
    text(c2 + 4, y + 5, F_SMALL, C_MUTED, "Version");
    text(c3 + 4, y + 5, F_SMALL, C_MUTED, "Author");
    text(c4 + 4, y + 5, F_SMALL, C_MUTED, "Contents");
    y += 26;
    float iy = scroll_begin(&sc, x, y, w, SDL_max(34, yb - y));
    int flip = -1;
    for (int i = 0; i < nmods; i++, iy += 34) {
        const MlMod *r = ml_get(i);
        char k[80];
        snprintf(k, sizeof k, "mod %s", r->id);
        const Id id = id_of(k);
        int f = place(id, x, iy, w - 12, 34, W_PLAIN);
        if (((f & HOT) && mdown) || (kbd && focus == id && layer == top_layer)) mod_sel = i;
        if ((f & HIT) && free_ && (!mup || clicks == 2 || mx < c1)) flip = i;
        const unsigned c = i == mod_sel ? C_WHITE : r->err[0] ? C_BAD : r->on ? C_TEXT : C_MUTED;
        if (f & FOC) edged(x, iy, w - 12, 34, 5, 2, C_SOFT, C_SEL);
        else if (i == mod_sel) box(x, iy, w - 12, 34, 0, C_SEL);
        if (r->err[0]) text(x + 10, iy + 8, F_BODY, c, "Error"); else draw_switch(x + 8, iy + 5, r->on, 0, 0);
        text_fit(c1 + 4, iy + 8, F_BODY, c, r->name, c2 - c1 - 8);
        text_fit(c2 + 4, iy + 8, F_BODY, c, r->version, c3 - c2 - 8);
        text_fit(c3 + 4, iy + 8, F_BODY, c, r->author, c4 - c3 - 8);
        text_fit(c4 + 4, iy + 8, F_BODY, c, r->what, end - c4 - 8);
    }
    scroll_end(iy);
    if (flip >= 0) mod_toggle(flip);   /* these change the list: only now */
    else if (act == 1) mod_toggle(mod_sel);
    else if (act == 2 || act == 3) mod_move(mod_sel, act == 2 ? -1 : 1);
    else if (act == 4) {
        snprintf(b, sizeof b, "Delete the mod '%s'?\n\n%s/mods/%s\n\nThis deletes its folder and can't be undone.", m->name, game, m->id);
        ask(b, "Delete it", "Cancel", NULL, 1, on_mod_remove);
    }
}

static const struct { const char *name; unsigned disc; } games[] = { { "Search for Reptar", 0x6fae45 }, { "Studio Tour", 0xd9822b },
                                                                    { "Totally Angelica", 0xb565c9 }, { "Rugrats in Paris", 0x4a90d9 } };
static const char *const pages[] = { "Play", "Settings", "Mods" };
static void draw_page(void) {
    const float x = RAIL + 28, w = LW - RAIL - 28 - 16;
    float y = 20 + rail_h + 28;
    box(0, 0, RAIL, LH, 0, C_RAIL);
    picture(0, (RAIL - rail_w) / 2.0f, 20);
    text(20, y, F_SMALL, C_RAIL_MUTED, "Games");
    y += 16 + 6;
    for (int i = 0; i < 4; i++, y += 46) {
        int f = tab_like(games[i].name, 10, y, RAIL - 20, 42, game_id == i);
        unsigned c = game_id == i ? C_RAIL_SEL : (f & (HOT | FOC)) ? C_RAIL_HI : C_RAIL;
        if (f & FOC) edged(10, y, RAIL - 20, 42, 5, 2, C_SOFT, c); else box(10, y, RAIL - 20, 42, 5, c);
        dot(34, y + 21, 13, 0xded8ec);
        dot(34, y + 21, 10.9f, games[i].disc);
        dot(34, y + 21, 4.7f, 0xded8ec);
        dot(34, y + 21, 2.2f, C_RAIL);
        text(55, y + 11, F_TAB, game_id == i || (f & HOT) ? C_WHITE : C_RAIL_TEXT, games[i].name);
        if (f & HIT) game_id = i;
    }
    if (game_id >= 2) { picture(1, x + (w - soon_w) / 2, (LH - soon_h) / 2); return; }
    text(x, 20, F_TITLE, C_TEXT, games[game_id].name);
    y = 20 + line_h(F_TITLE) + 10;
    if (game_id == 1) {
        line(x, y, w);
        text(x, y + 24, F_HEAD, C_TEXT, "Not on Linux yet");
        para(x, y + 50, F_BODY, w, C_MUTED, "Rugrats: Studio Tour is only in the Windows version of this launcher so far.", 1);
        return;
    }
    float tx = x;
    for (int i = 0; i < 3; i++) {
        float tw = SDL_ceilf(text_w(F_TAB, pages[i])) + 4;
        int f = tab_like(pages[i], tx, y, tw, 40, tab == i);
        if (f & FOC) edged(tx - 4, y + 4, tw + 8, 32, 5, 1.5f, C_SOFT, C_BG);
        text(tx + 2, y + 10, F_TAB, tab == i || (f & HOT) ? C_TEXT : C_MUTED, pages[i]);
        if (tab == i || (f & HOT)) box(tx, y + 37, tw, 3, 0, tab == i ? C_ACC_HI : C_EDGE);
        if (f & HIT) tab = i;
        if (tab == i && layer == top_layer) first_of[layer] = id_of(pages[i]);   /* a big button on the page wins */
        tx += tw + 22;
    }
    y += 40;
    line(x, y, w);
    y += 1;
    if (tab == 0) draw_play(x, y, w);
    else if (tab == 1) draw_settings(x, y, w);
    else draw_mods(x, y, w);
}

static int layer_now(void) { return drop.id ? L_DROP : msg.on ? L_MSG : files_on ? L_FILES : dialog ? L_DIALOG : L_PAGE; }
static void draw(void) {
    static void (*const f[])(void) = { NULL, draw_keys, draw_ra };
    int pw, ph;
    SDL_GetRenderOutputSize(ren, &pw, &ph);
    K = SDL_GetWindowDisplayScale(win);
    if (K <= 0) K = 1;
    K = SDL_min(K, SDL_min((float)pw / 1064, (float)ph / 640));   /* the smallest layout always fits */
    K = SDL_clamp(K, 0.5f, 4.0f);
    LW = (float)pw / K;
    LH = (float)ph / K;
    top_layer = layer_now();
    for (int i = top_layer + 1; i < LAYERS; i++) focus_of[i] = i == L_DIALOG && dialog ? focus_of[i] : 0;
    nnow = 0;
    typing = NULL;
    first_of[top_layer] = 0;
    col(C_BG);
    SDL_RenderClear(ren);
    seed = layer = L_PAGE;
    draw_page();
    if (dialog) { seed = layer = L_DIALOG; f[dialog](); }
    if (files_on) { seed = layer = L_FILES; draw_files(); }
    if (msg.on) { seed = layer = L_MSG; draw_msg(); }
    if (drop.id && top_layer == L_DROP) { seed = layer = L_DROP; draw_drop(); }
    memcpy(last, now, sizeof *now * (size_t)nnow);
    nlast = nnow;
    if (mup) held = 0;
    mdown = mup = activate = adjust = 0;
    wheel = 0;
}

/* ---- events ---- */
static void back(void) {   /* Esc, B */
    frames = 3;
    if (drop.id) drop.id = 0;
    else if (msg.on) answer(-1);
    else if (files_on) files_on = pick_install = 0;
    else if (dialog && !SDL_GetAtomicInt(&ra_busy)) dialog = D_NONE;
}
static void arrow(int dx, int dy) {
    const Place *p = last_place(focus);
    if (dx && kbd && p && p->kind == W_SLIDER) adjust = dx; else go(dx, dy);
}
static void next_tab(int d) { if (layer_now() == L_PAGE && !game_id) { tab = (tab + d + 3) % 3; focus = 0; } }
/* Steam's desktop layout sends a controller's d-pad, stick, A and B a second time as arrow keys, Enter and Esc (and Y as
   Space): host_sdl.c nav_twin, the same rule. n: 0..5 = up, down, left, right, accept, back */
static int pad_dir = -1;   /* the direction held on a controller, repeated */
static int pad_down(int b) {
    int n = 0, on = 0;
    SDL_JoystickID *l = SDL_GetGamepads(&n);
    for (int i = 0; i < n && !on; i++) { SDL_Gamepad *g = SDL_GetGamepadFromID(l[i]); on = g && SDL_GetGamepadButton(g, (SDL_GamepadButton)b); }
    SDL_free(l);
    return on;
}
static int twin(int pad, int n) {
    static struct { int pad; Uint64 t; } by[6];
    static const int btn[6] = { SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
                                SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST };
    static const SDL_Scancode key[6] = { SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_RETURN, SDL_SCANCODE_ESCAPE };
    const Uint64 t = SDL_GetTicks();
    if (by[n].t && by[n].pad != pad &&
        ((pad ? SDL_GetKeyboardState(NULL)[key[n]] : pad_down(btn[n]) || pad_dir == btn[n]) || t - by[n].t < 150)) return 1;
    by[n].pad = pad;
    by[n].t = t;
    return 0;
}
static void press_key(SDL_Keycode k, SDL_Scancode sc, SDL_Keymod m, int repeat) {
    const int n = k == SDLK_UP ? 0 : k == SDLK_DOWN ? 1 : k == SDLK_LEFT ? 2 : k == SDLK_RIGHT ? 3 : k == SDLK_RETURN ? 4 : k == SDLK_ESCAPE ? 5 : -1;
    top_layer = layer_now();
    if ((n >= 0 && twin(0, n)) || (k == SDLK_SPACE && pad_down(SDL_GAMEPAD_BUTTON_NORTH))) return;
    if (dialog == D_KEYS && waiting >= 0 && !msg.on) { if (!repeat) take_key(sc); return; }
    if (typing && field_key(typing, k, m)) return;
    if (k == SDLK_DOWN) arrow(0, 1);
    else if (k == SDLK_UP) arrow(0, -1);
    else if (k == SDLK_RIGHT) arrow(1, 0);
    else if (k == SDLK_LEFT) arrow(-1, 0);
    else if (k == SDLK_TAB && (m & SDL_KMOD_CTRL)) next_tab(m & SDL_KMOD_SHIFT ? -1 : 1);
    else if (k == SDLK_TAB) step_focus(m & SDL_KMOD_SHIFT ? -1 : 1);
    else if ((k == SDLK_RETURN || k == SDLK_SPACE || k == SDLK_KP_ENTER) && !repeat) activate = 1;
    else if (k == SDLK_ESCAPE) back();
}
static void press_pad(int b) {
    const int n = b == SDL_GAMEPAD_BUTTON_SOUTH ? 4 : b == SDL_GAMEPAD_BUTTON_EAST ? 5 :
                  b >= SDL_GAMEPAD_BUTTON_DPAD_UP && b <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT ? b - SDL_GAMEPAD_BUTTON_DPAD_UP : -1;
    top_layer = layer_now();
    if (n >= 0 && twin(1, n)) return;
    if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) arrow(0, 1);
    else if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) arrow(0, -1);
    else if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) arrow(1, 0);
    else if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) arrow(-1, 0);
    else if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) next_tab(-1);
    else if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) next_tab(1);
    else if (b == SDL_GAMEPAD_BUTTON_EAST) { if (waiting >= 0) waiting = -1; else back(); }
    else if (b == SDL_GAMEPAD_BUTTON_SOUTH) {
        if (last_place(focus) && kbd) activate = 1; else go(0, 1);   /* first shows where the focus is */
    }
}
static Uint64 pad_next;
static void pad_hold(int b) {
    if (b == pad_dir) return;
    pad_dir = b;
    pad_next = SDL_GetTicks() + 400;
    if (b >= 0) press_pad(b);
}
static void close_window(void) {
    if (msg.on && msg.fn) return;   /* a question waits for its answer */
    msg.on = 0;
    if (settings_ask("closing", do_quit)) quit = 1;
}
static void event(const SDL_Event *ev) {
    SDL_Event e = *ev;
    SDL_ConvertEventToRenderCoordinates(ren, &e);
    frames = 3;
    switch (e.type) {
    case SDL_EVENT_QUIT: case SDL_EVENT_WINDOW_CLOSE_REQUESTED: if (!playing && !quit) close_window(); break;
    case SDL_EVENT_MOUSE_MOTION: mx = e.motion.x / K; my = e.motion.y / K; if (e.motion.xrel != 0 || e.motion.yrel != 0) kbd = 0; break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE: mx = my = -1; break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button != 1) break;
        if (mdown || mup) draw();   /* a click within one frame: its press first */
        mx = e.button.x / K; my = e.button.y / K;
        clicks = e.button.clicks;
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) { mdown = 1; if (waiting >= 0) waiting = -1; } else mup = 1;
        break;
    case SDL_EVENT_MOUSE_WHEEL: wheel += e.wheel.y; break;
    case SDL_EVENT_TEXT_INPUT: if (typing) field_add(typing, e.text.text); break;
    case SDL_EVENT_KEY_DOWN: press_key(e.key.key, e.key.scancode, e.key.mod, e.key.repeat); break;
    case SDL_EVENT_GAMEPAD_ADDED: SDL_OpenGamepad(e.gdevice.which); break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (e.gbutton.button >= SDL_GAMEPAD_BUTTON_DPAD_UP && e.gbutton.button <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT) pad_hold(e.gbutton.button);
        else press_pad(e.gbutton.button);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_UP: if (e.gbutton.button == pad_dir) pad_hold(-1); break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        static int ax, ay;   /* the left stick as a d-pad */
        int v = e.gaxis.value > 20000 ? 1 : e.gaxis.value < -20000 ? -1 : e.gaxis.value < 12000 && e.gaxis.value > -12000 ? 0 : 2;
        if (v == 2 || e.gaxis.axis > SDL_GAMEPAD_AXIS_LEFTY) break;
        int *a = e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX ? &ax : &ay;
        if (*a == v) break;
        *a = v;
        pad_hold(ay ? (ay > 0 ? SDL_GAMEPAD_BUTTON_DPAD_DOWN : SDL_GAMEPAD_BUTTON_DPAD_UP) :
                 ax ? (ax > 0 ? SDL_GAMEPAD_BUTTON_DPAD_RIGHT : SDL_GAMEPAD_BUTTON_DPAD_LEFT) : -1);
        break;
    }
    case SDL_EVENT_DROP_FILE:
        if (busy() || layer_now() != L_PAGE) break;
        if (has_ext(e.drop.data, ".zip")) { if (installed) { game_id = 0; tab = 2; snprintf(mod_src, sizeof mod_src, "%s", e.drop.data); mod_add(0); } break; }
        field_set(&f_disc, e.drop.data);
        game_id = tab = 0;
        fold_open = 1;
        if (!installed) press_install();
        break;
    default: break;
    }
}
/* tests (RUGRATS_INSTALLER_KEYS), one step every 5 frames: n p l r arrows, t Tab, e Enter, x Esc, < > the shoulder
   buttons, c<x>,<y>; a click, w<n>; the wheel, "text" typed, anything else waits */
static const char *test_key(const char *k) {
    char b[200];
    int x, y, n = 0;
    SDL_Keycode c = 0;
    switch (*k) {
    case 'n': c = SDLK_DOWN; break;
    case 'p': c = SDLK_UP; break;
    case 'l': c = SDLK_LEFT; break;
    case 'r': c = SDLK_RIGHT; break;
    case 't': c = SDLK_TAB; break;
    case 'e': c = SDLK_RETURN; break;
    case 'x': c = SDLK_ESCAPE; break;
    case '<': press_pad(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER); break;
    case '>': press_pad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER); break;
    case 'c': if (sscanf(k, "c%d,%d;%n", &x, &y, &n) == 2 && n) { mx = (float)x; my = (float)y; clicks = 1; kbd = 0; mdown = 1; draw(); mup = 1; draw(); return k + n; } break;
    case 'w': if (sscanf(k, "w%d;%n", &x, &n) == 1 && n) { wheel = (float)x; return k + n; } break;
    case '"':
        n = (int)strcspn(k + 1, "\"");
        snprintf(b, sizeof b, "%.*s", n, k + 1);
        if (typing) field_add(typing, b);
        return k + 1 + n + (k[1 + n] != 0);
    default: break;
    }
    if (c) press_key(c, SDL_GetScancodeFromKey(c, NULL), 0, 0);
    return k + 1;
}

static int window(void) {
    SDL_SetAppMetadata(APP_NAME, NULL, "recomp.rugrats");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) { fprintf(stderr, "no window: %s\n", SDL_GetError()); return 1; }
    float s = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    SDL_Rect u = { 0, 0, 0, 0 };
    if (s <= 0) s = 1;
    SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &u);
    if (u.h > 200) u.h -= 40;   /* the title bar */
    int w = (int)(1160 * s), h = (int)(780 * s), lw = (int)(1064 * s), lh = (int)(640 * s);
    if (u.w > 0 && u.h > 0) { w = SDL_min(w, u.w); h = SDL_min(h, u.h); lw = SDL_min(lw, u.w); lh = SDL_min(lh, u.h); }
    if (getenv("RUGRATS_INSTALLER_SIZE")) { sscanf(getenv("RUGRATS_INSTALLER_SIZE"), "%dx%d", &w, &h); lw = lh = 100; }   /* tests */
    if (!SDL_CreateWindowAndRenderer(APP_NAME, w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &win, &ren)) {
        fprintf(stderr, "no window: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(win, lw, lh);
    SDL_SetRenderVSync(ren, 1);
    SDL_Surface *ic = SDL_LoadPNG_IO(SDL_IOFromConstMem(icon_png, sizeof icon_png), true);
    if (ic) { SDL_SetWindowIcon(win, ic); SDL_DestroySurface(ic); }
    font_init();
    field_set(&f_dest, game);
    refresh();
    if (installed) ra_show();
    /* tests: build this disc at once / open the built-in list / save the window every 20 frames into this folder / keys / open
       on "tab" or "tab,category" */
    const char *tdisc = getenv("RUGRATS_INSTALLER_DISC"), *tdir = getenv("RUGRATS_INSTALLER_BROWSE"), *shot = getenv("RUGRATS_INSTALLER_SHOT");
    const char *keys = getenv("RUGRATS_INSTALLER_KEYS"), *ttab = getenv("RUGRATS_INSTALLER_TAB");
    int frame = 0, tick = 0, had_text = 0;
    if (ttab) { sscanf(ttab, "%d,%d", &tab, &cat); tab = SDL_clamp(tab, 0, 2); cat = SDL_clamp(cat, 0, NTAB - 1); }
    if (tdisc) { field_set(&f_disc, tdisc); start_install(tdisc, game, 1); }
    if (tdir) browse(tdir);
    while (!quit) {
        SDL_Event e;
        const int live = st.running || bg.on || hd.on || SDL_GetAtomicInt(&ra_busy) || SDL_GetTicks() < said_end || shot || keys;
        if (SDL_WaitEventTimeout(&e, playing ? 100 : frames > 0 ? 1 : 50)) do event(&e); while (!quit && SDL_PollEvent(&e));
        if (playing) {
            if (SDL_WaitProcess(playing, false, NULL)) play_over();
            continue;
        }
        if (pad_dir >= 0 && SDL_GetTicks() >= pad_next) { press_pad(pad_dir); pad_next = SDL_GetTicks() + 110; frames = 3; }
        if (keys && *keys && ++tick % 5 == 0) keys = test_key(keys);
        int ps = SDL_SetAtomicInt(&pick_state, 0);
        if (ps == 1) { frames = 3; on_dialog_pick(); }
        if (ps == 2) {
            fprintf(stderr, "no file dialog (%s): using the built-in list\n", pick_err);
            browse(getenv("HOME") ? getenv("HOME") : "/");
        }
        SDL_LockMutex(mu);
        const int built_ = st.done && !st.running, job = bg.done, hdone = hd.done;
        SDL_UnlockMutex(mu);
        if (built_) install_over();
        if (job) { bg.on = bg.done = 0; frames = 3; bg_over(bg.ok); }
        if (hdone) {
            hd.on = hd.done = 0;
            mods_refresh(hd.ok ? HD_QUICK : NULL);
            if (hd.ok) {
                snprintf(hd.msg, sizeof hd.msg, "Made so far: quick: %d textures", ml_textures(game, HD_QUICK));
                tell("HD textures are ready and switched on. They show at the next game start.");
            } else if (SDL_GetAtomicInt(&hd_stop)) snprintf(hd.msg, sizeof hd.msg, "Stopped. The pictures made so far are kept: press the button again to go on.");
            else { tell(hd.msg); hd.msg[0] = 0; }
        }
        if (ra_sent && !SDL_GetAtomicInt(&ra_busy)) { ra_sent = 0; snprintf(dmsg, sizeof dmsg, "%s", ra_msg); ra_show(); frames = 3; }
        if (typing && SDL_GetTicks() / 500 != (SDL_GetTicks() - 60) / 500) frames = SDL_max(frames, 1);   /* the cursor blinks */
        if (!live && frames <= 0) continue;
        if (frames > 0) frames--;
        draw();
        if ((typing != NULL) != had_text) { had_text = typing != NULL; if (had_text) SDL_StartTextInput(win); else SDL_StopTextInput(win); }
        if (shot && frame++ % 20 == 0) {
            char p[PMAX];
            SDL_Surface *b = SDL_RenderReadPixels(ren, NULL);
            snprintf(p, sizeof p, "%s/i%04d.bmp", shot, frame);
            if (b) { SDL_SaveBMP(b, p); SDL_DestroySurface(b); }
        }
        SDL_RenderPresent(ren);
    }
    SDL_SetAtomicInt(&hd_stop, 1);
    if (st.running || hd.on) {   /* closed while working: stop the programs and let the worker drop its files */
        SDL_SetAtomicInt(&cancel, 1);
        for (int i = 0; i < 200 && ((st.running && !st.done) || (hd.on && !hd.done)); i++) SDL_Delay(50);
    }
    for (int i = 0; i < 1300 && bg.on && !bg.done; i++) SDL_Delay(50);   /* never leave Steam's list half done */
    SDL_Quit();
    return 0;
}

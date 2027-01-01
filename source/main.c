/*
 * PhoneOS 3DS - turns a Nintendo 3DS into a phone-style home screen.
 * Top screen = the "phone display", bottom screen = touch UI.
 * Built with devkitARM + libctru + citro2d.
 */
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>

#define TOP_W 400
#define BOT_W 320
#define Z 0.5f
#define RGB(r, g, b) (0xFF000000u | ((u32)(b) << 16) | ((u32)(g) << 8) | (u32)(r))
#define RGBA(r, g, b, a) (((u32)(a) << 24) | ((u32)(b) << 16) | ((u32)(g) << 8) | (u32)(r))
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))
#define DIR_ "sdmc:/3ds/PhoneOS"

#define WHITE RGB(255, 255, 255)
#define BLACK RGB(0, 0, 0)
#define BG RGB(18, 20, 26)
#define CARD RGB(38, 42, 54)
#define DIM RGB(150, 156, 170)
#define GREEN RGB(48, 209, 88)
#define RED RGB(255, 69, 58)

enum { A_LOCK, A_HOME, A_PHONE, A_NOTES, A_CLOCK, A_SETTINGS, A_CALC, A_CONTACTS,
       A_FILES, A_PAINT, A_SNAKE, A_TORCH, A_INFO };
enum { AL, AC, AR };

/* ---------------------------------------------------------------- state */
static C3D_RenderTarget *topT, *botT;
static C2D_TextBuf tbuf;
static int app = A_LOCK, running = 1, frameNo = 0;
static u32 kD, kH;
static touchPosition tp;
static int tap, tx, ty;
static u8 batLvl = 5, batChg = 0;
static char toastMsg[64];
static int toastT;

static struct { u8 accent, wall, h24, secs; } S = {0, 0, 0, 0};
static const u32 ACC[6] = {RGB(10, 132, 255), RGB(48, 209, 88), RGB(255, 159, 10),
                           RGB(255, 55, 95), RGB(191, 90, 242), RGB(64, 200, 224)};
static const char *ACCN[6] = {"Blue", "Green", "Orange", "Pink", "Purple", "Teal"};
static const u32 WALL[5][2] = {{RGB(25, 40, 110), RGB(140, 60, 170)}, {RGB(10, 90, 110), RGB(30, 170, 140)},
                               {RGB(120, 30, 50), RGB(245, 150, 60)}, {RGB(12, 12, 18), RGB(55, 55, 80)},
                               {RGB(30, 110, 50), RGB(175, 215, 85)}};
static const char *WALLN[5] = {"Dusk", "Ocean", "Sunset", "Night", "Meadow"};
#define ACCENT ACC[S.accent]

typedef struct { const char *name, *glyph; u32 color; int id; } AppDef;
static const AppDef GRID[8] = {
    {"Calc", "=", RGB(255, 149, 0), A_CALC},     {"Contacts", "@", RGB(120, 120, 130), A_CONTACTS},
    {"Files", "F", RGB(90, 160, 255), A_FILES},  {"Paint", "P", RGB(255, 55, 95), A_PAINT},
    {"Snake", "S", RGB(48, 180, 80), A_SNAKE},   {"Torch", "*", RGB(60, 60, 70), A_TORCH},
    {"Info", "i", RGB(10, 132, 255), A_INFO},    {"Lock", "L", RGB(90, 90, 100), A_LOCK}};
static const AppDef DOCK[4] = {
    {"Phone", "Tel", RGB(48, 209, 88), A_PHONE}, {"Notes", "N", RGB(255, 204, 0), A_NOTES},
    {"Clock", "", RGB(30, 30, 36), A_CLOCK},     {"Settings", "Set", RGB(110, 110, 120), A_SETTINGS}};

/* -------------------------------------------------------------- helpers */
static u32 dimc(u32 c) {
    return RGBA((c & 255) * 3 / 4, ((c >> 8) & 255) * 3 / 4, ((c >> 16) & 255) * 3 / 4, c >> 24);
}

static void text(float x, float y, float s, u32 clr, int al, const char *str) {
    C2D_Text t;
    float w, h;
    C2D_TextParse(&t, tbuf, str);
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, s, s, &w, &h);
    if (al == AC) x -= w / 2;
    else if (al == AR) x -= w;
    C2D_DrawText(&t, C2D_WithColor, x, y, Z, s, s, clr);
}

static void textc(float cx, float cy, float s, u32 clr, const char *str) {
    C2D_Text t;
    float w, h;
    C2D_TextParse(&t, tbuf, str);
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, s, s, &w, &h);
    C2D_DrawText(&t, C2D_WithColor, cx - w / 2, cy - h / 2, Z, s, s, clr);
}

static void rrect(float x, float y, float w, float h, float r, u32 c) {
    if (r > h / 2) r = h / 2;
    if (r > w / 2) r = w / 2;
    C2D_DrawRectSolid(x + r, y, Z, w - 2 * r, h, c);
    C2D_DrawRectSolid(x, y + r, Z, r, h - 2 * r, c);
    C2D_DrawRectSolid(x + w - r, y + r, Z, r, h - 2 * r, c);
    C2D_DrawCircleSolid(x + r, y + r, Z, r, c);
    C2D_DrawCircleSolid(x + w - r, y + r, Z, r, c);
    C2D_DrawCircleSolid(x + r, y + h - r, Z, r, c);
    C2D_DrawCircleSolid(x + w - r, y + h - r, Z, r, c);
}

static int hit(float x, float y, float w, float h) {
    if (tap && tx >= x && tx < x + w && ty >= y && ty < y + h) {
        tap = 0;
        return 1;
    }
    return 0;
}

static int btn(float x, float y, float w, float h, const char *label, u32 clr) {
    int down = (kH & KEY_TOUCH) && tp.px >= x && tp.px < x + w && tp.py >= y && tp.py < y + h;
    rrect(x, y, w, h, 9, down ? dimc(clr) : clr);
    textc(x + w / 2, y + h / 2, 0.55f, WHITE, label);
    return hit(x, y, w, h);
}

static void toast(const char *m) {
    snprintf(toastMsg, sizeof toastMsg, "%s", m);
    toastT = 120;
}

static void wallpaper(float w) {
    C2D_DrawRectangle(0, 0, Z, w, 240, WALL[S.wall][0], WALL[S.wall][0], WALL[S.wall][1], WALL[S.wall][1]);
}

static void fmtTime(char *o, size_t n, int secs) {
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    int h = tm->tm_hour;
    if (S.h24) {
        if (secs) snprintf(o, n, "%02d:%02d:%02d", h, tm->tm_min, tm->tm_sec);
        else snprintf(o, n, "%02d:%02d", h, tm->tm_min);
    } else {
        const char *ap = h >= 12 ? "PM" : "AM";
        h %= 12;
        if (!h) h = 12;
        if (secs) snprintf(o, n, "%d:%02d:%02d %s", h, tm->tm_min, tm->tm_sec, ap);
        else snprintf(o, n, "%d:%02d %s", h, tm->tm_min, ap);
    }
}

static void fmtDate(char *o, size_t n) {
    time_t t = time(NULL);
    strftime(o, n, "%A, %B %d", localtime(&t));
}

static void statusbar(void) {
    char t[24];
    int i, bx = 370;
    u8 wifi = osGetWifiStrength();
    C2D_DrawRectSolid(0, 0, Z, TOP_W, 20, RGBA(0, 0, 0, 120));
    fmtTime(t, sizeof t, 0);
    text(8, 1, 0.45f, WHITE, AL, t);
    text(200, 1, 0.45f, WHITE, AC, "3DS Mobile");
    C2D_DrawRectSolid(bx, 5, Z, 22, 11, WHITE);
    C2D_DrawRectSolid(bx + 1, 6, Z, 20, 9, RGB(40, 40, 46));
    C2D_DrawRectSolid(bx + 22, 8, Z, 2, 5, WHITE);
    C2D_DrawRectSolid(bx + 1, 6, Z, 20.0f * batLvl / 5.0f, 9, batChg ? RGB(10, 132, 255) : (batLvl <= 1 ? RED : GREEN));
    for (i = 0; i < 3; i++)
        C2D_DrawRectSolid(338 + i * 6, 16 - (i + 1) * 3.5f, Z, 4, (i + 1) * 3.5f, i < wifi ? WHITE : RGB(90, 90, 96));
}

static void appTop(const char *title) {
    C2D_DrawRectSolid(0, 0, Z, TOP_W, 240, BG);
    statusbar();
    text(16, 26, 0.7f, ACCENT, AL, title);
}

static int homePill(void) {
    C2D_DrawRectSolid(0, 216, Z, BOT_W, 24, BG);
    rrect(110, 226, 100, 6, 3, RGB(200, 200, 210));
    return hit(60, 212, 200, 28);
}

/* ------------------------------------------------------------- settings */
static void ensureDir(void) {
    mkdir("sdmc:/3ds", 0777);
    mkdir(DIR_, 0777);
}

static void saveSettings(void) {
    FILE *f = fopen(DIR_ "/settings.bin", "wb");
    if (f) {
        fwrite(&S, sizeof S, 1, f);
        fclose(f);
    }
}

static void loadSettings(void) {
    FILE *f = fopen(DIR_ "/settings.bin", "rb");
    if (f) {
        fread(&S, sizeof S, 1, f);
        fclose(f);
    }
    if (S.accent >= 6) S.accent = 0;
    if (S.wall >= 5) S.wall = 0;
    S.h24 &= 1;
    S.secs &= 1;
}

/* ---------------------------------------------------------------- lists */
#define LMAX 40
#define LLEN 192
typedef struct { const char *file; char it[LMAX][LLEN]; int n, sel; } List;
static List notes = {"notes.txt"}, contacts = {"contacts.txt"};

static void listLoad(List *l) {
    char p[128], *s;
    FILE *f;
    size_t k;
    snprintf(p, sizeof p, DIR_ "/%s", l->file);
    l->n = 0;
    f = fopen(p, "r");
    if (!f) return;
    while (l->n < LMAX && fgets(l->it[l->n], LLEN, f)) {
        s = l->it[l->n];
        k = strlen(s);
        while (k && (s[k - 1] == '\n' || s[k - 1] == '\r')) s[--k] = 0;
        if (k) l->n++;
    }
    fclose(f);
}

static void listSave(List *l) {
    char p[128];
    int i;
    FILE *f;
    snprintf(p, sizeof p, DIR_ "/%s", l->file);
    f = fopen(p, "w");
    if (!f) return;
    for (i = 0; i < l->n; i++) fprintf(f, "%s\n", l->it[i]);
    fclose(f);
}

static void listDel(List *l) {
    int i;
    if (!l->n) return;
    for (i = l->sel; i < l->n - 1; i++) strcpy(l->it[i], l->it[i + 1]);
    l->n--;
    if (l->sel >= l->n) l->sel = l->n - 1;
    if (l->sel < 0) l->sel = 0;
    listSave(l);
}

static void listSet(List *l, int idx, const char *s) {
    char *d;
    if (idx < 0) {
        if (l->n >= LMAX) {
            toast("List is full");
            return;
        }
        idx = l->n++;
        l->sel = idx;
    }
    snprintf(l->it[idx], LLEN, "%s", s);
    for (d = l->it[idx]; *d; d++)
        if (*d == '\n' || *d == '\r') *d = ' ';
    listSave(l);
}

static int kbd(char *out, size_t n, SwkbdType type, const char *hint, const char *init) {
    SwkbdState s;
    swkbdInit(&s, type, 2, (int)n - 1);
    swkbdSetHintText(&s, hint);
    if (init) swkbdSetInitialText(&s, init);
    swkbdSetValidation(&s, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    return swkbdInputText(&s, out, n) == SWKBD_BUTTON_CONFIRM;
}

static void drawList(List *l, const char *title, int contact) {
    int i, first = CLAMP(l->sel - 3, 0, l->n > 7 ? l->n - 7 : 0);
    char tmp[LLEN];
    appTop(title);
    if (!l->n) text(200, 110, 0.55f, DIM, AC, contact ? "No contacts yet. Tap New." : "No notes yet. Tap New.");
    for (i = first; i < l->n && i < first + 7; i++) {
        float y = 50 + (i - first) * 25;
        char *bar;
        if (i == l->sel) rrect(10, y, 380, 23, 8, CARD);
        snprintf(tmp, sizeof tmp, "%s", l->it[i]);
        bar = strchr(tmp, '|');
        if (contact && bar) {
            *bar = 0;
            text(20, y + 2, 0.5f, WHITE, AL, tmp);
            text(380, y + 2, 0.5f, DIM, AR, bar + 1);
        } else {
            if (strlen(tmp) > 44) strcpy(tmp + 41, "...");
            text(20, y + 2, 0.5f, WHITE, AL, tmp);
        }
    }
}

/* ---------------------------------------------------------------- phone */
static char dial[20];
static int calling;
static u64 callStart;

static const char *lookupName(const char *num) {
    static char nm[LLEN];
    int i;
    for (i = 0; i < contacts.n; i++) {
        char *bar;
        snprintf(nm, sizeof nm, "%s", contacts.it[i]);
        bar = strchr(nm, '|');
        if (bar && !strcmp(bar + 1, num)) {
            *bar = 0;
            return nm;
        }
    }
    return NULL;
}

static void topPhone(void) {
    const char *nm = dial[0] ? lookupName(dial) : NULL;
    u64 el = osGetTime() - callStart;
    appTop("Phone");
    if (calling) {
        char b[48];
        textc(200, 90, 0.8f, WHITE, nm ? nm : dial);
        if (el < 3500) {
            int d = (int)(el / 400) % 4;
            snprintf(b, sizeof b, "Calling%s", d == 0 ? "" : d == 1 ? "." : d == 2 ? ".." : "...");
            textc(200, 135, 0.6f, GREEN, b);
        } else if (el < 6500) {
            textc(200, 135, 0.6f, RED, "Call failed");
            textc(200, 165, 0.45f, DIM, "A 3DS has no cellular modem.");
        } else calling = 0;
        return;
    }
    textc(200, 100, 1.1f, WHITE, dial[0] ? dial : "Enter number");
    if (nm) textc(200, 150, 0.6f, ACCENT, nm);
}

static void botPhone(void) {
    static const char *K[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "0", "#"};
    int i, len = (int)strlen(dial);
    if (homePill()) {
        app = A_HOME;
        return;
    }
    for (i = 0; i < 12; i++) {
        if (btn(8 + (i % 3) * 104, 4 + (i / 3) * 42, 98, 38, K[i], CARD) && len < 15) {
            dial[len] = K[i][0];
            dial[len + 1] = 0;
        }
    }
    if (btn(8, 176, 98, 34, "Save", ACCENT) && dial[0]) {
        char nm[48], rec[LLEN];
        if (kbd(nm, sizeof nm, SWKBD_TYPE_NORMAL, "Contact name", NULL)) {
            char *c;
            for (c = nm; *c; c++)
                if (*c == '|') *c = ' ';
            snprintf(rec, sizeof rec, "%s|%s", nm, dial);
            listSet(&contacts, -1, rec);
            toast("Contact saved");
        }
    }
    if (btn(112, 176, 98, 34, "Call", GREEN) && dial[0]) {
        calling = 1;
        callStart = osGetTime();
    }
    if (btn(216, 176, 96, 34, "Del", RED) && len) dial[len - 1] = 0;
}

/* ------------------------------------------------------------ list apps */
static void listButtons(List *l, int contact) {
    char a[48], b[48], rec[LLEN];
    if (btn(8, 6, 148, 42, "New", ACCENT)) {
        if (contact) {
            if (kbd(a, sizeof a, SWKBD_TYPE_NORMAL, "Name", NULL) && kbd(b, sizeof b, SWKBD_TYPE_NUMPAD, "Number", NULL)) {
                snprintf(rec, sizeof rec, "%s|%s", a, b);
                listSet(l, -1, rec);
            }
        } else {
            char nb[LLEN];
            if (kbd(nb, sizeof nb, SWKBD_TYPE_NORMAL, "Write a note", NULL)) listSet(l, -1, nb);
        }
    }
    if (btn(164, 6, 148, 42, "Edit", RGB(90, 90, 105)) && l->n) {
        if (contact) {
            char *bar;
            snprintf(rec, sizeof rec, "%s", l->it[l->sel]);
            bar = strchr(rec, '|');
            if (bar) *bar++ = 0;
            else bar = rec + strlen(rec);
            snprintf(a, sizeof a, "%s", rec);
            snprintf(b, sizeof b, "%s", bar);
            if (kbd(a, sizeof a, SWKBD_TYPE_NORMAL, "Name", a) && kbd(b, sizeof b, SWKBD_TYPE_NUMPAD, "Number", b)) {
                snprintf(rec, sizeof rec, "%s|%s", a, b);
                listSet(l, l->sel, rec);
            }
        } else {
            char nb[LLEN];
            snprintf(nb, sizeof nb, "%s", l->it[l->sel]);
            if (kbd(nb, sizeof nb, SWKBD_TYPE_NORMAL, "Edit note", nb)) listSet(l, l->sel, nb);
        }
    }
    if ((btn(8, 58, 148, 42, "Up", CARD) || (kD & KEY_DUP)) && l->sel > 0) l->sel--;
    if ((btn(164, 58, 148, 42, "Down", CARD) || (kD & KEY_DDOWN)) && l->sel < l->n - 1) l->sel++;
    if (btn(8, 110, 148, 42, "Delete", RED)) listDel(l);
    if (contact) {
        if (btn(164, 110, 148, 42, "Call", GREEN) && l->n) {
            char *bar = strchr(l->it[l->sel], '|');
            if (bar) {
                snprintf(dial, sizeof dial, "%s", bar + 1);
                calling = 1;
                callStart = osGetTime();
                app = A_PHONE;
            }
        }
    }
}

static void botList(List *l, int contact) {
    if (homePill()) {
        app = A_HOME;
        return;
    }
    listButtons(l, contact);
}

/* ---------------------------------------------------------------- clock */
static int swRun;
static u64 swStart, swAcc;

static u64 swElapsed(void) { return swAcc + (swRun ? osGetTime() - swStart : 0); }

static void topClock(void) {
    char t[32], d[48], sw[32];
    u64 e = swElapsed();
    appTop("Clock");
    fmtTime(t, sizeof t, 1);
    fmtDate(d, sizeof d);
    textc(200, 85, 1.7f, WHITE, t);
    textc(200, 128, 0.55f, DIM, d);
    snprintf(sw, sizeof sw, "%02d:%02d.%02d", (int)(e / 60000), (int)(e / 1000 % 60), (int)(e / 10 % 100));
    textc(200, 175, 0.6f, DIM, "Stopwatch");
    textc(200, 205, 0.9f, ACCENT, sw);
}

static void botClock(void) {
    if (homePill()) {
        app = A_HOME;
        return;
    }
    if (btn(16, 30, 288, 60, swRun ? "Stop" : "Start", swRun ? RED : GREEN)) {
        if (swRun) swAcc += osGetTime() - swStart;
        else swStart = osGetTime();
        swRun = !swRun;
    }
    if (btn(16, 110, 288, 60, "Reset", CARD)) {
        swRun = 0;
        swAcc = 0;
    }
}

/* ----------------------------------------------------------- calculator */
static char ent[32] = "0";
static double acc;
static char op;
static int fresh;

static double calcApply(char o, double a, double b, int *err) {
    switch (o) {
    case '+': return a + b;
    case '-': return a - b;
    case 'x': return a * b;
    case '/':
        if (b == 0) {
            *err = 1;
            return 0;
        }
        return a / b;
    }
    return b;
}

static void calcKey(const char *k) {
    int len = (int)strlen(ent), err = 0;
    double v = atof(ent);
    if (!strcmp(ent, "Error") && strcmp(k, "C")) return;
    if (k[0] >= '0' && k[0] <= '9') {
        if (fresh) {
            strcpy(ent, "0");
            fresh = 0;
            len = 1;
        }
        if (!strcmp(ent, "0")) len = 0;
        if (len < 12) {
            ent[len] = k[0];
            ent[len + 1] = 0;
        }
    } else if (!strcmp(k, ".")) {
        if (fresh) {
            strcpy(ent, "0");
            fresh = 0;
            len = 1;
        }
        if (!strchr(ent, '.') && len < 12) strcat(ent, ".");
    } else if (!strcmp(k, "<")) {
        if (!fresh) {
            ent[len - 1] = 0;
            if (!ent[0] || !strcmp(ent, "-")) strcpy(ent, "0");
        }
    } else if (!strcmp(k, "C")) {
        strcpy(ent, "0");
        acc = 0;
        op = 0;
        fresh = 0;
    } else if (!strcmp(k, "+/-")) {
        if (ent[0] == '-') memmove(ent, ent + 1, len);
        else if (strcmp(ent, "0") && len < 12) {
            memmove(ent + 1, ent, len + 1);
            ent[0] = '-';
        }
    } else if (!strcmp(k, "%")) {
        snprintf(ent, sizeof ent, "%.10g", v / 100.0);
    } else if (!strcmp(k, "=")) {
        if (op) {
            v = calcApply(op, acc, v, &err);
            if (err) strcpy(ent, "Error");
            else snprintf(ent, sizeof ent, "%.10g", v);
            op = 0;
            fresh = 1;
        }
    } else {
        if (op && !fresh) {
            v = calcApply(op, acc, v, &err);
            if (err) {
                strcpy(ent, "Error");
                op = 0;
                return;
            }
            snprintf(ent, sizeof ent, "%.10g", v);
        }
        acc = v;
        op = k[0];
        fresh = 1;
    }
}

static void topCalc(void) {
    char ex[48] = "";
    appTop("Calculator");
    if (op) snprintf(ex, sizeof ex, "%.10g %c", acc, op);
    text(385, 70, 0.6f, DIM, AR, ex);
    text(385, 100, 1.3f, WHITE, AR, ent);
}

static void botCalc(void) {
    static const char *K[20] = {"C", "+/-", "%", "/", "7", "8", "9", "x", "4", "5", "6", "-",
                                "1", "2", "3", "+", "0", ".", "<", "="};
    int i;
    if (homePill()) {
        app = A_HOME;
        return;
    }
    for (i = 0; i < 20; i++) {
        int c = i % 4;
        u32 col = (c == 3) ? RGB(255, 149, 0) : (i < 3 ? RGB(90, 90, 105) : CARD);
        if (btn(5 + c * 78, 4 + (i / 4) * 42, 72, 38, K[i], col)) calcKey(K[i]);
    }
}

/* ---------------------------------------------------------------- files */
typedef struct { char name[64]; int dir; u32 size; } FEnt;
static FEnt fe[256];
static int fn, fsel;
static char fpath[256] = "sdmc:/";

static int fcmp(const void *a, const void *b) {
    const FEnt *x = a, *y = b;
    if (x->dir != y->dir) return y->dir - x->dir;
    return strcasecmp(x->name, y->name);
}

static void filesLoad(void) {
    DIR *d = opendir(fpath);
    struct dirent *e;
    fn = 0;
    fsel = 0;
    if (!d) return;
    while ((e = readdir(d)) && fn < 256) {
        FEnt *f = &fe[fn];
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(f->name, sizeof f->name, "%s", e->d_name);
        f->dir = (e->d_type == DT_DIR);
        f->size = 0;
        if (!f->dir) {
            char p[400];
            struct stat st;
            snprintf(p, sizeof p, "%s%s", fpath, f->name);
            if (!stat(p, &st)) f->size = (u32)st.st_size;
        }
        fn++;
    }
    closedir(d);
    qsort(fe, fn, sizeof(FEnt), fcmp);
}

static void filesUp(void) {
    size_t l = strlen(fpath);
    if (l <= 6) return;
    fpath[l - 1] = 0;
    while (l > 6 && fpath[l - 2] != '/') l--, fpath[l - 1] = 0;
    filesLoad();
}

static void topFiles(void) {
    int i, first = CLAMP(fsel - 3, 0, fn > 7 ? fn - 7 : 0);
    appTop("Files");
    text(16, 48, 0.4f, DIM, AL, fpath);
    if (!fn) text(200, 120, 0.55f, DIM, AC, "Empty folder");
    for (i = first; i < fn && i < first + 7; i++) {
        float y = 66 + (i - first) * 23;
        char sz[24];
        if (i == fsel) rrect(10, y, 380, 21, 8, CARD);
        text(20, y + 1, 0.48f, fe[i].dir ? ACCENT : WHITE, AL, fe[i].name);
        if (!fe[i].dir) {
            if (fe[i].size > 1048576) snprintf(sz, sizeof sz, "%.1f MB", fe[i].size / 1048576.0);
            else snprintf(sz, sizeof sz, "%u KB", (unsigned)(fe[i].size / 1024 + 1));
            text(380, y + 1, 0.45f, DIM, AR, sz);
        }
    }
}

static void botFiles(void) {
    if (homePill()) {
        app = A_HOME;
        return;
    }
    if ((btn(8, 6, 148, 50, "Up", CARD) || (kD & KEY_DUP)) && fsel > 0) fsel--;
    if ((btn(164, 6, 148, 50, "Down", CARD) || (kD & KEY_DDOWN)) && fsel < fn - 1) fsel++;
    if ((btn(8, 66, 148, 50, "Open", ACCENT) || (kD & KEY_A)) && fn && fe[fsel].dir) {
        strncat(fpath, fe[fsel].name, sizeof fpath - strlen(fpath) - 2);
        strcat(fpath, "/");
        filesLoad();
    }
    if (btn(164, 66, 148, 50, "Back", RGB(90, 90, 105))) filesUp();
}

/* ---------------------------------------------------------------- paint */
typedef struct { s16 x0, y0, x1, y1; u8 c, r; } Seg;
static Seg seg[2500];
static int nseg, pv, pcol, psz = 3;
static s16 ppx, ppy;
static const u32 PC[6] = {RGB(0, 0, 0), RGB(235, 50, 50), RGB(40, 180, 70), RGB(40, 100, 240), RGB(250, 200, 20), RGB(150, 70, 200)};

static void topPaint(void) {
    char b[48];
    appTop("Paint");
    text(16, 56, 0.5f, DIM, AL, "Draw on the bottom screen.");
    rrect(16, 90, 60, 60, 12, PC[pcol]);
    snprintf(b, sizeof b, "Brush size: %d", psz);
    text(96, 96, 0.55f, WHITE, AL, b);
    snprintf(b, sizeof b, "Strokes: %d / 2500", nseg);
    text(96, 124, 0.5f, DIM, AL, b);
}

static void botPaint(void) {
    int i;
    if (homePill()) {
        app = A_HOME;
        return;
    }
    C2D_DrawRectSolid(0, 0, Z, BOT_W, 192, WHITE);
    for (i = 0; i < nseg; i++) {
        u32 c = PC[seg[i].c];
        float r = seg[i].r;
        C2D_DrawLine(seg[i].x0, seg[i].y0, c, seg[i].x1, seg[i].y1, c, r * 2, Z);
        C2D_DrawCircleSolid(seg[i].x1, seg[i].y1, Z, r, c);
    }
    if ((kH & KEY_TOUCH) && tp.py < 192 && nseg < 2500) {
        Seg *s = &seg[nseg++];
        s->x0 = pv ? ppx : tp.px;
        s->y0 = pv ? ppy : tp.py;
        s->x1 = tp.px;
        s->y1 = tp.py;
        s->c = pcol;
        s->r = psz;
        ppx = tp.px;
        ppy = tp.py;
        pv = 1;
    } else if (!(kH & KEY_TOUCH)) pv = 0;
    for (i = 0; i < 6; i++) {
        rrect(6 + i * 28, 196, 24, 20, 5, PC[i]);
        if (i == pcol) rrect(6 + i * 28 + 8, 203, 8, 6, 3, WHITE);
        if (hit(6 + i * 28, 196, 24, 20)) pcol = i;
    }
    if (btn(176, 196, 30, 20, "-", CARD) && psz > 1) psz--;
    if (btn(210, 196, 30, 20, "+", CARD) && psz < 12) psz++;
    if (btn(246, 196, 66, 20, "Clear", RED)) nseg = 0;
}

/* ---------------------------------------------------------------- snake */
#define SW 22
#define SH 13
#define CELL 14
static struct { int x[SW * SH], y[SW * SH], len, dx, dy, nx, ny, fx, fy, score, best, over, tick; } sn;

static void snakePlaceFood(void) {
    int i, ok;
    do {
        sn.fx = rand() % SW;
        sn.fy = rand() % SH;
        ok = 1;
        for (i = 0; i < sn.len; i++)
            if (sn.x[i] == sn.fx && sn.y[i] == sn.fy) ok = 0;
    } while (!ok);
}

static void snakeReset(void) {
    int i;
    sn.len = 3;
    for (i = 0; i < 3; i++) {
        sn.x[i] = 8 - i;
        sn.y[i] = 6;
    }
    sn.dx = sn.nx = 1;
    sn.dy = sn.ny = 0;
    sn.score = sn.over = sn.tick = 0;
    snakePlaceFood();
}

static void snakeDir(int dx, int dy) {
    if (dx == -sn.dx && dy == -sn.dy) return;
    sn.nx = dx;
    sn.ny = dy;
}

static void topSnake(void) {
    char b[48];
    appTop("Snake");
    snprintf(b, sizeof b, "Score: %d", sn.score);
    textc(200, 100, 0.9f, WHITE, b);
    snprintf(b, sizeof b, "Best: %d", sn.best);
    textc(200, 140, 0.6f, DIM, b);
    textc(200, 190, 0.45f, DIM, "D-Pad or tap toward a direction");
}

static void botSnake(void) {
    int i, ox = 6, oy = 8;
    if (homePill()) {
        app = A_HOME;
        return;
    }
    if (kD & KEY_DUP) snakeDir(0, -1);
    if (kD & KEY_DDOWN) snakeDir(0, 1);
    if (kD & KEY_DLEFT) snakeDir(-1, 0);
    if (kD & KEY_DRIGHT) snakeDir(1, 0);
    if (tap) {
        if (sn.over) snakeReset();
        else {
            int hx = ox + sn.x[0] * CELL + CELL / 2, hy = oy + sn.y[0] * CELL + CELL / 2;
            int ddx = tx - hx, ddy = ty - hy;
            if (abs(ddx) > abs(ddy)) snakeDir(ddx > 0 ? 1 : -1, 0);
            else snakeDir(0, ddy > 0 ? 1 : -1);
        }
        tap = 0;
    }
    if (!sn.over && ++sn.tick >= 7) {
        int nxp, nyp, grow;
        sn.tick = 0;
        sn.dx = sn.nx;
        sn.dy = sn.ny;
        nxp = sn.x[0] + sn.dx;
        nyp = sn.y[0] + sn.dy;
        if (nxp < 0 || nyp < 0 || nxp >= SW || nyp >= SH) sn.over = 1;
        for (i = 0; i < sn.len - 1; i++)
            if (sn.x[i] == nxp && sn.y[i] == nyp) sn.over = 1;
        if (!sn.over) {
            grow = (nxp == sn.fx && nyp == sn.fy);
            if (grow && sn.len < SW * SH) sn.len++;
            for (i = sn.len - 1; i > 0; i--) {
                sn.x[i] = sn.x[i - 1];
                sn.y[i] = sn.y[i - 1];
            }
            sn.x[0] = nxp;
            sn.y[0] = nyp;
            if (grow) {
                sn.score++;
                if (sn.score > sn.best) sn.best = sn.score;
                snakePlaceFood();
            }
        }
    }
    C2D_DrawRectSolid(ox - 2, oy - 2, Z, SW * CELL + 4, SH * CELL + 4, CARD);
    C2D_DrawRectSolid(ox, oy, Z, SW * CELL, SH * CELL, RGB(24, 28, 36));
    C2D_DrawCircleSolid(ox + sn.fx * CELL + CELL / 2, oy + sn.fy * CELL + CELL / 2, Z, CELL / 2 - 1, RED);
    for (i = sn.len - 1; i >= 0; i--)
        rrect(ox + sn.x[i] * CELL + 1, oy + sn.y[i] * CELL + 1, CELL - 2, CELL - 2, 4, i == 0 ? GREEN : RGB(30, 150, 70));
    if (sn.over) {
        rrect(60, 70, 200, 60, 14, RGBA(0, 0, 0, 215));
        textc(160, 90, 0.6f, WHITE, "Game over");
        textc(160, 114, 0.42f, DIM, "Tap to play again");
    }
}

/* ---------------------------------------------------------------- torch */
static int torchC;
static const u32 TC[3] = {RGB(255, 255, 255), RGB(255, 214, 150), RGB(255, 40, 40)};

static void topTorch(void) {
    C2D_DrawRectSolid(0, 0, Z, TOP_W, 240, TC[torchC]);
}

static void botTorch(void) {
    C2D_DrawRectSolid(0, 0, Z, BOT_W, 240, TC[torchC]);
    text(160, 110, 0.5f, RGB(90, 90, 90), AC, "A: change color    Tap / B: close");
    if (kD & KEY_A) torchC = (torchC + 1) % 3;
    if (tap) {
        tap = 0;
        app = A_HOME;
    }
}

/* ----------------------------------------------------------------- info */
static void topInfo(void) {
    static const char *MODEL[6] = {"Nintendo 3DS", "Nintendo 3DS XL", "New Nintendo 3DS", "Nintendo 2DS", "New Nintendo 3DS XL", "New Nintendo 2DS XL"};
    char b[96];
    u8 model = 0;
    FS_ArchiveResource r;
    u64 up = (osGetTime() - 0) / 1000;
    appTop("About this 3DS");
    if (R_SUCCEEDED(CFGU_GetSystemModel(&model)) && model < 6) snprintf(b, sizeof b, "Model: %s", MODEL[model]);
    else snprintf(b, sizeof b, "Model: unknown");
    text(20, 56, 0.55f, WHITE, AL, b);
    snprintf(b, sizeof b, "Battery: %d/5 bars%s", batLvl, batChg ? " (charging)" : "");
    text(20, 84, 0.55f, WHITE, AL, b);
    snprintf(b, sizeof b, "Wi-Fi signal: %d/3", (int)osGetWifiStrength());
    text(20, 112, 0.55f, WHITE, AL, b);
    if (R_SUCCEEDED(FSUSER_GetArchiveResource(&r, SYSTEM_MEDIATYPE_SD))) {
        double free_mb = (double)r.freeClusters * r.clusterSize / 1048576.0;
        snprintf(b, sizeof b, "SD card free: %.0f MB", free_mb);
    } else snprintf(b, sizeof b, "SD card: unavailable");
    text(20, 140, 0.55f, WHITE, AL, b);
    snprintf(b, sizeof b, "Frames drawn: %d", frameNo);
    text(20, 168, 0.55f, DIM, AL, b);
    (void)up;
    text(20, 200, 0.45f, DIM, AL, "PhoneOS 3DS v1.0");
}

static void botInfo(void) {
    if (homePill()) {
        app = A_HOME;
        return;
    }
    textc(160, 100, 0.5f, DIM, "System information");
    textc(160, 125, 0.42f, DIM, "is shown on the top screen.");
}

/* ------------------------------------------------------------- settings */
static void topSettings(void) {
    appTop("Settings");
    rrect(100, 60, 200, 120, 14, WHITE);
    C2D_DrawRectangle(104, 64, Z, 192, 112, WALL[S.wall][0], WALL[S.wall][0], WALL[S.wall][1], WALL[S.wall][1]);
    textc(200, 105, 0.9f, WHITE, "12:34");
    rrect(176, 140, 48, 20, 10, ACCENT);
}

static void botSettings(void) {
    char b[64];
    if (homePill()) {
        app = A_HOME;
        return;
    }
    snprintf(b, sizeof b, "Accent color: %s", ACCN[S.accent]);
    if (btn(8, 6, 304, 36, b, ACCENT)) S.accent = (S.accent + 1) % 6, saveSettings();
    snprintf(b, sizeof b, "Wallpaper: %s", WALLN[S.wall]);
    if (btn(8, 48, 304, 36, b, CARD)) S.wall = (S.wall + 1) % 5, saveSettings();
    snprintf(b, sizeof b, "24-hour clock: %s", S.h24 ? "On" : "Off");
    if (btn(8, 90, 304, 36, b, CARD)) S.h24 ^= 1, saveSettings();
    snprintf(b, sizeof b, "Show seconds on home: %s", S.secs ? "On" : "Off");
    if (btn(8, 132, 304, 36, b, CARD)) S.secs ^= 1, saveSettings();
    if (btn(8, 174, 304, 36, "Exit PhoneOS", RED)) running = 0;
}

/* ----------------------------------------------------------------- lock */
static int dragging;
static float slideX;

static void topLock(void) {
    char t[32], d[48];
    wallpaper(TOP_W);
    statusbar();
    fmtTime(t, sizeof t, 0);
    fmtDate(d, sizeof d);
    textc(200, 95, 2.0f, WHITE, t);
    textc(200, 150, 0.6f, RGBA(255, 255, 255, 220), d);
}

static void botLock(void) {
    if (tap && tx >= 20 && tx < 120 && ty >= 100 && ty < 170) dragging = 1;
    if (dragging) {
        if (kH & KEY_TOUCH) slideX = CLAMP(tp.px - 54, 0, 212);
        else {
            dragging = 0;
            if (slideX >= 200) {
                app = A_HOME;
                slideX = 0;
                return;
            }
            slideX = 0;
        }
    }
    if (kD & KEY_A) {
        app = A_HOME;
        return;
    }
    wallpaper(BOT_W);
    rrect(30, 110, 260, 50, 25, RGBA(255, 255, 255, 60));
    textc(176 + slideX * 0.1f, 135, 0.5f, RGBA(255, 255, 255, 230), "slide to unlock");
    C2D_DrawCircleSolid(54 + slideX, 135, Z, 21, WHITE);
    textc(54 + slideX, 135, 0.6f, ACCENT, ">");
    textc(160, 215, 0.4f, RGBA(255, 255, 255, 170), "START: exit PhoneOS");
}

/* ----------------------------------------------------------------- home */
static void drawIcon(float x, float y, float s, const AppDef *a) {
    float cx = x + s / 2, cy = y + s / 2;
    rrect(x, y, s, s, s * 0.24f, a->color);
    if (a->id == A_CLOCK) {
        C2D_DrawCircleSolid(cx, cy, Z, s * 0.33f, WHITE);
        C2D_DrawLine(cx, cy, BLACK, cx, cy - s * 0.22f, BLACK, 2, Z);
        C2D_DrawLine(cx, cy, RED, cx + s * 0.16f, cy + s * 0.05f, RED, 2, Z);
    } else if (a->id == A_TORCH) {
        C2D_DrawCircleSolid(cx, cy, Z, s * 0.28f, RGB(255, 230, 150));
        C2D_DrawCircleSolid(cx, cy, Z, s * 0.16f, WHITE);
    } else {
        textc(cx, cy, s > 48 ? 0.9f : 0.65f, WHITE, a->glyph);
    }
}

static void openApp(int id) {
    app = id;
    if (id == A_FILES) filesLoad();
    else if (id == A_SNAKE) snakeReset();
    else if (id == A_TORCH) torchC = 0;
    else if (id == A_CALC) {
        strcpy(ent, "0");
        acc = 0;
        op = 0;
        fresh = 0;
    }
}

static void topHome(void) {
    char t[32], d[48], b[64];
    wallpaper(TOP_W);
    statusbar();
    fmtTime(t, sizeof t, S.secs);
    fmtDate(d, sizeof d);
    textc(200, 75, 1.7f, WHITE, t);
    textc(200, 118, 0.55f, RGBA(255, 255, 255, 225), d);
    rrect(40, 150, 320, 66, 16, RGBA(0, 0, 0, 110));
    snprintf(b, sizeof b, "Notes: %d     Contacts: %d     Battery: %d/5", notes.n, contacts.n, batLvl);
    textc(200, 172, 0.45f, WHITE, b);
    textc(200, 196, 0.4f, RGBA(255, 255, 255, 170), "SELECT: lock     START: exit");
}

static void botHome(void) {
    int i;
    wallpaper(BOT_W);
    C2D_DrawRectSolid(0, 0, Z, BOT_W, 240, RGBA(0, 0, 0, 40));
    for (i = 0; i < 8; i++) {
        float ix = (i % 4) * 80 + 14, iy = 10 + (i / 4) * 82;
        drawIcon(ix, iy, 52, &GRID[i]);
        textc(ix + 26, iy + 62, 0.4f, WHITE, GRID[i].name);
        if (hit(ix, iy, 52, 62)) {
            if (GRID[i].id == A_LOCK) app = A_LOCK;
            else openApp(GRID[i].id);
            return;
        }
    }
    rrect(8, 172, 304, 58, 16, RGBA(255, 255, 255, 60));
    for (i = 0; i < 4; i++) {
        float ix = 8 + 76 * i + 16;
        drawIcon(ix, 179, 44, &DOCK[i]);
        if (hit(ix, 179, 44, 44)) {
            openApp(DOCK[i].id);
            return;
        }
    }
}

/* ----------------------------------------------------------------- main */
static void topDispatch(void) {
    switch (app) {
    case A_LOCK: topLock(); break;
    case A_HOME: topHome(); break;
    case A_PHONE: topPhone(); break;
    case A_NOTES: {
        drawList(&notes, "Notes", 0);
        break;
    }
    case A_CONTACTS: drawList(&contacts, "Contacts", 1); break;
    case A_CLOCK: topClock(); break;
    case A_SETTINGS: topSettings(); break;
    case A_CALC: topCalc(); break;
    case A_FILES: topFiles(); break;
    case A_PAINT: topPaint(); break;
    case A_SNAKE: topSnake(); break;
    case A_TORCH: topTorch(); break;
    case A_INFO: topInfo(); break;
    }
}

static void botDispatch(void) {
    switch (app) {
    case A_LOCK: botLock(); break;
    case A_HOME: botHome(); break;
    case A_PHONE: botPhone(); break;
    case A_NOTES: botList(&notes, 0); break;
    case A_CONTACTS: botList(&contacts, 1); break;
    case A_CLOCK: botClock(); break;
    case A_SETTINGS: botSettings(); break;
    case A_CALC: botCalc(); break;
    case A_FILES: botFiles(); break;
    case A_PAINT: botPaint(); break;
    case A_SNAKE: botSnake(); break;
    case A_TORCH: botTorch(); break;
    case A_INFO: botInfo(); break;
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(8192);
    C2D_Prepare();
    topT = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    botT = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    tbuf = C2D_TextBufNew(4096);
    ptmuInit();
    cfguInit();
    osSetSpeedupEnable(true);
    ensureDir();
    loadSettings();
    listLoad(&notes);
    listLoad(&contacts);
    srand((unsigned)time(NULL));
    snakeReset();

    while (aptMainLoop() && running) {
        hidScanInput();
        kD = hidKeysDown();
        kH = hidKeysHeld();
        if (kH & KEY_TOUCH) hidTouchRead(&tp);
        tap = (kD & KEY_TOUCH) != 0;
        tx = tp.px;
        ty = tp.py;

        if (frameNo % 120 == 0) {
            PTMU_GetBatteryLevel(&batLvl);
            PTMU_GetBatteryChargeState(&batChg);
            if (batLvl > 5) batLvl = 5;
        }
        if (kD & KEY_START && (app == A_HOME || app == A_LOCK)) running = 0;
        if ((kD & KEY_SELECT) && app != A_LOCK) app = A_LOCK;
        if ((kD & KEY_B) && app != A_HOME && app != A_LOCK) app = A_HOME;

        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TextBufClear(tbuf);
        C2D_TargetClear(topT, BG);
        C2D_TargetClear(botT, BG);

        C2D_SceneBegin(botT);
        botDispatch();
        C2D_SceneBegin(topT);
        topDispatch();
        if (toastT > 0) {
            rrect(90, 205, 220, 26, 13, RGBA(0, 0, 0, 210));
            textc(200, 218, 0.45f, WHITE, toastMsg);
            toastT--;
        }
        C3D_FrameEnd(0);
        frameNo++;
    }

    C2D_TextBufDelete(tbuf);
    C2D_Fini();
    C3D_Fini();
    cfguExit();
    ptmuExit();
    gfxExit();
    return 0;
}

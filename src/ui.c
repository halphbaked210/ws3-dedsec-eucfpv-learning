#include "ui.h"
#include "layout.h"
#include "theme.h"
#include "cfg.h"
#include "lcd.h"
#include "cal.h"
#include "fmt.h"
#include "chg.h"
#include "dbgscr.h"
#include "portset.h"
#include "version.h"
#include "version_build.h"
#include "sprites.h"
#include "stats.h"
#include "sup.h"
#include "eucfpv_splash.h"
#include "bolt.h"

uint8_t XD lcd_bold;                     /* set: lcd_text prints bold (lcd.h) */
#define FILL_NEW     0xFF                        /* fill_lvl: not read yet */
static uint8_t XD fill_lvl[NPORTS];      /* 0..7: how charged port p reads; it picks the bolt's colour */
static uint8_t XD fill_hold[NPORTS], fill_seen[NPORTS];   /* how long a different level has been read (fill_step) */
uint16_t XD lcd_cut;                     /* the colour bits the static leaves out (lcd.h) */
uint8_t XD lcd_green;                    /* set: lcd_noise draws dim green static (lcd.h) */

#define NELEM (3 + NPORTS * 3)           /* 3 header boxes, then per port: voltage, status text, dot */
#define NBOX  (3 + NPORTS)               /* the 3 header boxes, then the port cells */

/* What the screen shows, so that only changes are drawn.  An element is its text and colour (a dot or frame has no text: it is
 * its colour and a mark that it is drawn); a box is its colour.  Repainting a box wipes its elements, which box_draw() marks as
 * not drawn.  Marking an element not drawn (shown[e][0] = 0) is how anything is made to repaint. */
static char    XD shown[NELEM][8];
static uint16_t XD shown_fg[NELEM];
static uint16_t XD box_bg[NBOX];
static uint8_t XD next_el;
static uint16_t XD anim;
static uint8_t XD last_st[NPORTS];               /* ROT: each port's state at its last visit, 0xFF = not known yet */
static uint16_t XD last_cv[NPORTS];              /* ROT: the voltage last shown on a charging port, centivolts */
static uint8_t XD pulse[NPORTS];                 /* ROT: visits left with that voltage in green, after it rose */
static uint8_t XD look_p, look_n;                /* ROT: the port that just finished, faulted or got a cell, and rounds left that the eyes look at it */
static uint8_t XD badge_k[NPORTS];               /* ROT: the port number's colour on screen (BK_*), 0xFF = not drawn */
static uint8_t XD was_empty[NPORTS];             /* ROT: the port was empty at its last visit */
static uint8_t XD hdr_icon[3];                   /* the header icon on screen (sprite and colour), 0 = not drawn */
enum { BK_EMPTY = 0, BK_CELL, BK_FAULT };
#define UI_C_NOENTRY 0xF800                      /* its do-not-enter sign: red, with a white bar */
#define UI_C_BONE    0xFFFF                      /* ROT: the input skull (#e8dcc8) */

/* ROT screensaver: no battery anywhere, nothing running, no key changing anything for SAVER_AFTER control passes (about 3 min) */
#define SAVER_AFTER  40000u
#define SAVER_EMPTY  910                         /* below 1.0 V (vu) a port counts as empty */
static uint16_t XD quiet_n;
static uint8_t XD saver, saver_row, saver_iset, saver_volt;                        /* counts main-screen steps (one per control pass): the ROT eye animation clock */

/* The three colour themes (PREFERENCES, THEME).  What a theme changes is in thv, loaded when the main screen is laid out: the
 * accent, the top row's numbers, the field of a working port, of a finished one and of a faulted one, then the bolt's colours
 * (charging, close to done, nearly there; each dim to full for the breathing).  Red warnings and the orange STORE stay. */
#define THV_N 17
static uint16_t XD thv[THV_N];
#undef UI_C_NEON
#undef UI_C_WORK
#undef UI_C_DONE
#define UI_C_NEON    thv[0]
#define UI_C_NUM     thv[1]
#define UI_C_WORK    thv[2]
#define UI_C_DONE    thv[3]
#define UI_C_ERRBG   thv[4]
static uint8_t XD logo_th;                 /* the theme: 0 green, 1 gray, 2 red, 3 blue, 4 yellow */
static uint16_t XD idle_bg;                /* a port that is empty or not charging: the theme's box colour; GRAY keeps the plain gray */
/* the single colours an icon can be locked to (green, gray, red = orange-red, blue, yellow, purple), each dim to full for the
 * breathing; and the field a full port gets when STORAGE DONE names one */
static const CODE uint16_t ONE[24] = { 0x1C21, 0x2561, 0x2EA2, 0x3FE2, 0x630C, 0x8410, 0xA534, 0xD6BA, 0x71C0, 0xA200, 0xD260, 0xFAC0, 0x120E, 0x1AB3, 0x2378, 0x2C9F, 0x7340, 0x9C40, 0xC580, 0xFF40, 0x488E, 0x60B3, 0x78F8, 0xA13F };
static const CODE uint16_t FIELD[6] = { 0x07E0, 0xD6BA, 0xE0C3, 0x2C9F, 0xFF40, 0xA13F };
/* STORAGE INDICATOR's arrow: three chevrons, 14 x 14 */
static const CODE uint8_t chevron_bits[28] = { 0x30, 0x30, 0x38, 0x70, 0x1C, 0xE0, 0x0F, 0xC0, 0x07, 0x80, 0x30, 0x30, 0x38, 0x70, 0x1C, 0xE0, 0x0F, 0xC0, 0x37, 0xB0, 0x38, 0x70, 0x1C, 0xE0, 0x0F, 0xC0, 0x07, 0x80 };
/* the quad's colours, brightness 1..7 each: QUAD in COLORS */
static const CODE uint16_t QUAD[6 * 7] = {
    /* GREEN */ 0x0120, 0x0240, 0x0360, 0x0480, 0x05A0, 0x06C0, 0x07E0,
    /* GRAY */ 0x2104, 0x39E7, 0x5AEB, 0x7BCF, 0x9CD3, 0xB5B6, 0xD6BA,
    /* RED */ 0x2020, 0x4861, 0x68A2, 0x90C3, 0xB104, 0xD945, 0xF986,
    /* BLUE */ 0x08A4, 0x0949, 0x11ED, 0x1AB2, 0x2356, 0x23FB, 0x2C9F,
    /* YELLOW */ 0x2100, 0x4A20, 0x6B20, 0x9420, 0xB520, 0xDE40, 0xFF40,
    /* PURPLE */ 0x1824, 0x3069, 0x488D, 0x58B2, 0x70D6, 0x891B, 0xA13F,
};
static uint8_t XD quad_c;                   /* 0..5: green, gray, red, blue, yellow, purple */
static void theme_load(void)
{
    static const CODE uint16_t CUT[6] = { 0xF81F, 0x0000, 0x07FF, 0xFFE0, 0x001F, 0x07E0 };
    static const CODE uint16_t BASE[6 * 5] = {
        /* GREEN */ 0x54C9, 0x1540, 0x0100, 0x07E0, 0x4800,
        /* GRAY */ 0xD6BA, 0xFFFF, 0x18C3, 0x5F42, 0x4800,
        /* RED */ 0xC104, 0xD8C3, 0x0000, 0xE0C3, 0x5A00,
        /* BLUE */ 0x3C7A, 0x4D5F, 0x0006, 0x2C9F, 0x4800,
        /* YELLOW */ 0xCE60, 0xFF20, 0x18C0, 0xFF40, 0x4800,
        /* PURPLE */ 0x89DA, 0xB2BF, 0x1003, 0xA13F, 0x4800
    };
    static const CODE uint16_t RAMP[3 * (THV_N - 5)] = {
        /* GREEN, BLUE, YELLOW and PURPLE */ 0x71C0, 0xA200, 0xD260, 0xFAC0, 0x7360, 0xA460, 0xD580, 0xFE80, 0x1C21, 0x2561, 0x2EA2, 0x3FE2,
        /* GRAY */ 0x81A1, 0xAA01, 0xD260, 0xFAC0, 0x8341, 0xAC61, 0xD560, 0xFE80, 0x2402, 0x2D42, 0x36A2, 0x3FE2,
        /* RED */ 0x7140, 0xA1A0, 0xD240, 0xFAC0, 0x72E0, 0xA400, 0xD540, 0xFE80, 0x1A80, 0x2380, 0x3480, 0x3D80
    };
    static uint8_t XD i, k, r;
    logo_th = settings.theme;
    /* THEME: GRAY keeps the green quad */
    quad_c = settings.quad ? (uint8_t)(settings.quad - 1) : logo_th < 2 ? 0 : logo_th;
    k = (uint8_t)(logo_th * 5);
    r = logo_th < 3 ? (uint8_t)(logo_th * (THV_N - 5)) : 0;
    for (i = 0; i < 5; i++) thv[i] = BASE[(uint8_t)(k + i)];
    for (i = 0; i < THV_N - 5; i++) thv[(uint8_t)(5 + i)] = RAMP[(uint8_t)(r + i)];
    idle_bg = settings.theme == 1 ? th(R_BOX) : UI_C_WORK;
    lcd_cut = CUT[logo_th];                  /* the static: green, gray, red, blue, yellow or purple */
}

static uint8_t box_x(uint8_t i)  { return UI_BOX_X0 + i * UI_BOX_PITCH; }
static uint8_t cell_y(uint8_t p) { return UI_CELL_Y0 + (p / 3) * UI_CELL_PITCH_Y; }

static uint8_t slen(const char *s) { uint8_t n = 0; while (s[n]) n++; return n; }
static void scopy(char XD *d, const char *s) { while ((*d++ = *s++) != 0) ; }

/* Only the characters that changed are drawn: at the bus rate a whole row takes ~13 ms, a 1x2 glyph ~1 ms.  diff() finds the span
 * [d_first, d_last) of `s` (n characters) that differs from `was`, what the screen shows; 0 = nothing changed. */
static uint8_t XD d_first, d_last;
static uint8_t diff(const char XD *was, const char *s, uint8_t n)
{
    d_first = 0;
    while (d_first < n && was[d_first] == s[d_first]) d_first++;
    if (d_first == n && was[n] == 0) return 0;
    d_last = n;
    if (slen(was) == n) while (d_last > d_first && was[d_last - 1] == s[d_last - 1]) d_last--;
    return 1;
}

/* draw that span of `s`, whose first character sits at x */
static void draw_span(uint8_t x, uint8_t y, uint8_t sy, const char *s, uint16_t fg, uint16_t bg)
{
    static char XD part[ROW_COLS + 1];
    uint8_t i;
    for (i = d_first; i < d_last; i++) part[i - d_first] = s[i];
    part[d_last - d_first] = 0;
    lcd_text((uint8_t)(x + d_first * 6), y, part, 1, sy, fg, bg);
}

/* centre `text` on the 160 px wide screen at scale sx,sy */
static void centered(uint8_t y, const char *text, uint8_t sx, uint8_t sy, uint16_t fg, uint16_t bg)
{
    uint8_t w = (uint8_t)(slen(text) * 6 * sx);
    lcd_text(w >= LCD_PX_W ? 0 : (uint8_t)((LCD_PX_W - w) / 2), y, text, sx, sy, fg, bg);
}

#define STR_(x) #x
#define STR(x)  STR_(x)
#if FW_PRE
#define FW_STAGE "-BETA." STR(FW_PRE)
#else
#define FW_STAGE ""
#endif

#define ROT (th_get() == TH_ROT)

/* A picture packed by tools/gen_eucfpv.py, at x0,y0: two bytes a run (colour and x; rows down and width) */
static uint16_t XD pic_c[2];                /* a picture's two colours: the chain, the logo */
static void picture(uint8_t x0, uint8_t y0, const CODE uint8_t *art, uint16_t n) REENT
{
    static uint16_t XD i;
    static uint8_t XD w;
    for (i = 0; i < n; i += 2) {
        y0 += art[i + 1] >> 6;
        w = art[i + 1] & 63;
        if (w) lcd_fill((uint8_t)(x0 + (art[i] & 127)), y0, w, 1, pic_c[art[i] >> 7]);
    }
}

/* The end of a run: static round a black panel with rounded corners; the drone and name at the left, the numbers at the right.
 * Drawn in UI_MSG_PARTS parts, one per control pass, like a message. */
#define PN_X 8
#define PN_Y 8
#define PN_W 144
#define PN_H 64
static const char *XD u_packs, *XD u_mins, *XD u_mah, *XD u_warn;

void ui_summary_set(const char *packs, const char *mins, const char *mah, const char *warn)
{
    u_packs = packs; u_mins = mins; u_mah = mah; u_warn = warn;
}

static const CODE uint8_t INSET[5] = { 4, 3, 2, 1, 1 };

/* static in the corners of the panel, so they look rounded: the top two, or the bottom two */
static void corners(uint8_t bottom)
{
    static uint8_t XD i, y;
    for (i = 0; i < 5; i++) {
        y = bottom ? (uint8_t)(PN_Y + PN_H - 1 - i) : (uint8_t)(PN_Y + i);
        lcd_noise(PN_X, y, INSET[i], 1, (uint16_t)(0x3A1Fu + y * 37u));
        lcd_noise((uint8_t)(PN_X + PN_W - INSET[i]), y, INSET[i], 1, (uint16_t)(0x71C3u + y * 53u));
    }
}

/* the thin line round the panel, where the static ends; its corners follow the static's */
static void rim(uint16_t c)
{
    static uint8_t XD i, k;
    lcd_fill((uint8_t)(PN_X + 4), PN_Y, (uint8_t)(PN_W - 8), 1, c);
    lcd_fill((uint8_t)(PN_X + 4), (uint8_t)(PN_Y + PN_H - 1), (uint8_t)(PN_W - 8), 1, c);
    lcd_fill(PN_X, PN_Y + 5, 1, PN_H - 10, c);
    lcd_fill((uint8_t)(PN_X + PN_W - 1), PN_Y + 5, 1, PN_H - 10, c);
    for (i = 1; i < 5; i++) {
        k = INSET[i];
        lcd_fill((uint8_t)(PN_X + k), (uint8_t)(PN_Y + i), 1, 1, c);
        lcd_fill((uint8_t)(PN_X + PN_W - 1 - k), (uint8_t)(PN_Y + i), 1, 1, c);
        lcd_fill((uint8_t)(PN_X + k), (uint8_t)(PN_Y + PN_H - 1 - i), 1, 1, c);
        lcd_fill((uint8_t)(PN_X + PN_W - 1 - k), (uint8_t)(PN_Y + PN_H - 1 - i), 1, 1, c);
    }
}

/* a stats line, centred on x 110 */
static void stat_line(uint8_t y, const char *s)
{
    lcd_text((uint8_t)(110 - slen(s) * 3), y, s, 1, 1, UI_C_NEON, 0x0000);
}

/* The pack warnings under the numbers: a red can before the ports to throw out, an orange heartbeat line before the ports to
 * watch.  The symbols are 9 rows, one word a row, left pixel highest. */
#define W_CAN_W   9
#define W_LINE_W 13
#define W_RED    0xF800
static const CODE uint16_t W_CAN[9] = { 0x0038, 0x01FF, 0x0000, 0x00FE, 0x00AA, 0x00AA, 0x00AA, 0x00AA, 0x00FE };
static const CODE uint16_t W_LINE[9] = { 0x0000, 0x0100, 0x0100, 0x0280, 0x0280, 0x1CBF, 0x00A0, 0x0040, 0x0000 };
static uint8_t XD warn_x;                            /* where the next symbol or number goes */

/* one symbol and its port numbers, from warn_x, which is left just past the last number */
static void warn_group(const CODE uint16_t *rows, uint8_t w, const char *ports, uint8_t n, uint16_t fg)
{
    static uint8_t XD i, j;
    static uint16_t XD m;
    static char XD d[2];
    for (j = 0; j < 9; j++) {
        m = (uint16_t)(1u << (uint8_t)(w - 1));
        for (i = 0; i < w; i++, m >>= 1)
            if (rows[j] & m) lcd_fill((uint8_t)(warn_x + i), (uint8_t)(58 + j), 1, 1, fg);
    }
    warn_x += (uint8_t)(w + 3);
    for (i = 0; i < n; i++, warn_x += 8) {
        d[0] = ports[i]; d[1] = 0;
        lcd_text(warn_x, 59, d, 1, 1, fg, 0x0000);
    }
    warn_x -= 3;
}

void ui_summary_part(uint8_t part)
{
    static uint8_t XD y;
    if (part == 0) {
        lcd_noise(0, 0, LCD_PX_W, PN_Y, 0xB0B0);
        lcd_noise(0, PN_Y + PN_H, LCD_PX_W, LCD_PX_H - PN_Y - PN_H, 0x0666);
    } else if (part == 1) {
        lcd_noise(0, PN_Y, PN_X, PN_H, 0x2D5B);
        lcd_noise(152, PN_Y, 8, PN_H, 0x14E7);
    } else if (part < 6) {                           /* the panel, 16 rows a part: all at once would stall the control loop */
        y = (uint8_t)(PN_Y + (part - 2) * (PN_H / 4));
        lcd_fill(PN_X, y, PN_W, PN_H / 4, 0x0000);
        if (part == 2) corners(0);
        if (part == 5) corners(1);
    } else if (part == 6) {
        static const CODE uint16_t RIM[6] = { 0x2543, 0x8410, 0x7082, 0x1AB3, 0x8400, 0x6013 };   /* by theme */
        rim(RIM[logo_th]);
        pic_c[1] = 0x94B2;                          /* this picture has them the other way round: 0 the quad, 1 the chain */
        pic_c[0] = quad_c ? QUAD[(uint8_t)(quad_c * 7u + 6u)] : 0x3FE2;   /* green: the neon of the first theme */
        picture(0, 0, eucfpv_drone, EUCFPV_DRONE_BYTES);   /* the quad on its chain, which crosses the line at the top */
    } else {
        static uint8_t XD nt, nw, gap, wide;         /* ports to throw out, ports to watch, and the row's layout */
        nt = 0; while (u_warn[nt] && u_warn[nt] != '|') nt++;
        nw = u_warn[nt] ? slen(u_warn + nt + 1) : 0;
        if (!nt && !nw) { stat_line(22, u_packs); stat_line(36, u_mins); stat_line(50, u_mah); return; }
        stat_line(17, u_packs); stat_line(30, u_mins); stat_line(43, u_mah);      /* moved up to make room */
        gap = (uint8_t)(nt + nw) > 4 ? 5 : 8;        /* closer together when there are many numbers */
        wide = 0;
        if (nt) wide = (uint8_t)(W_CAN_W + nt * 8);
        if (nw) wide += (uint8_t)(W_LINE_W + nw * 8);
        if (nt && nw) wide += gap;
        warn_x = (uint8_t)(110 - wide / 2);
        if (nt) { warn_group(W_CAN, W_CAN_W, u_warn, nt, W_RED); warn_x += gap; }
        if (nw) warn_group(W_LINE, W_LINE_W, u_warn + nt + 1, nw, UI_C_ERR);
    }
}

static char XD mbig[10];                              /* the big line of the message on the screen */

/* A message screen in parts: 0-3 clear the screen in four strips of 20 rows, 4 the title, 5 the line under it, 6 the big line, 7 the
 * small one.  Each part is under 40 ms on the panel, so a screen drawn one part per control pass never stalls the control loop
 * (ui_message, which draws them all at once, is for screens shown while nothing is charging). */
uint8_t XD ui_msg_later;
static uint8_t XD m_role;                             /* the message being drawn (ui_message_set): external RAM, no parameters */
static const char *XD m_title, *XD m_line2, *XD m_big, *XD m_small;

void ui_message_part(uint8_t part)
{
    if (part < 4) {
        lcd_fill(0, (uint8_t)(part * 20), LCD_PX_W, 20, th(R_BG));
        if (ROT && part == 0) lcd_noise(0, 0, LCD_PX_W, 4, 0xB0B0);
        if (ROT && part == 3) lcd_noise(0, 76, LCD_PX_W, 4, 0x0666);
    } else if (part == 4) centered(6, m_title, 1, 2, th(m_role), th(R_BG));
    else if (part == 5) centered(28, m_line2, 1, 1, th(R_TEXT), th(R_BG));
    else if (part == 6) { if (m_big) { centered(42, m_big, 2, 2, th(R_WARN), th(R_BG)); scopy(mbig, m_big); } else mbig[0] = 0; }
    else if (m_small) centered(60, m_small, 1, 1, th(R_DIM), th(R_BG));
}

/* store the message, then draw all its parts at once (a screen shown while nothing charges) */
void ui_message(uint8_t role, const char *title, const char *line2, const char *big, const char *small)
{
    static uint8_t XD part;
    m_role = role; m_title = title; m_line2 = line2; m_big = big; m_small = small;
    if (ui_msg_later) return;                        /* the caller draws the parts one per pass */
    for (part = 0; part < UI_MSG_PARTS; part++) ui_message_part(part);
}

/* The big line is drawn again in place, only the characters that changed: clearing it first would flash it. */
void ui_message_big(const char *big)
{
    static uint8_t XD i, n, x0;                      /* external RAM: direct RAM is full */
    static char XD c[2];
    n = slen(big);
    if (n != slen(mbig)) { lcd_fill(0, 42, LCD_PX_W, 16, th(R_BG)); mbig[0] = 0; }     /* another length: all of it */
    x0 = (uint8_t)((LCD_PX_W - n * 12) / 2);
    for (i = 0; i < n; i++) {
        if (mbig[0] && mbig[i] == big[i]) continue;
        c[0] = big[i]; c[1] = 0;
        lcd_text((uint8_t)(x0 + i * 12), 42, c, 2, 2, th(R_WARN), th(R_BG));
    }
    scopy(mbig, big);
}

/* The one rule for text: draw `s` (at most `max` characters) at x,y in fg on bg, only the characters that differ from `was`, the text
 * the screen shows in the colour *was_fg; a new colour redraws it all.  Then `was` holds `s`. */
static void show(char XD *was, uint16_t XD *was_fg, uint8_t max, uint8_t x, uint8_t y, uint8_t sy, uint16_t fg, uint16_t bg, const char *s)
{
    uint8_t i, n = slen(s);
    if (n > max) n = max;
    if (*was_fg != fg) { *was_fg = fg; was[0] = 0; }
    if (!diff(was, s, n)) return;
    draw_span(x, y, sy, s, fg, bg);
    for (i = 0; i < n; i++) was[i] = s[i];
    was[n] = 0;
}

static void put(uint8_t e, uint8_t x, uint8_t y, uint8_t sy, uint16_t fg, uint16_t bg, const char *s)
{
    show(shown[e], &shown_fg[e], 7, x, y, sy, fg, bg, s);
}

/* the same for a coloured square (a dot, a frame): true when it has to be drawn, in colour c */
static uint8_t changed(uint8_t e, uint16_t c)
{
    if (shown[e][0] && shown_fg[e] == c) return 0;
    shown[e][0] = 1; shown_fg[e] = c;
    return 1;
}

/* port p's number: white in a black dot, on whatever colour the cell is */
static void badge(uint8_t p, uint8_t k)
{
    static const CODE uint8_t HALF[11] = { 2, 3, 4, 5, 5, 5, 5, 5, 4, 3, 2 };    /* the dot, 11 x 11: half width of each row */
    static uint8_t XD x, y, i;
    static char XD d[2];
    badge_k[p] = k;
    x = box_x(p % 3); y = cell_y(p);
    d[0] = (char)('1' + p); d[1] = 0;
    for (i = 0; i < 11; i++)
        lcd_fill((uint8_t)(x + 6 - HALF[i]), (uint8_t)(y + 8 + i), (uint8_t)(HALF[i] * 2 + 1), 1, 0x0000);
    lcd_text((uint8_t)(x + 4), (uint8_t)(y + 10), d, 1, 1, 0x8C71, 0x0000);   /* a dull gray, so it does not shout */
}

/* box b (a header box, or port b - 3) painted in bg, its elements marked as wiped */
static void box_draw(uint8_t b, uint16_t bg)
{
    uint8_t p, x, y, k;
    box_bg[b] = bg;
    if (b < 3) {
        lcd_fill(box_x(b), UI_HDR_Y, UI_BOX_W, UI_HDR_H, bg);
        shown[b][0] = 0; hdr_icon[b] = 0;
        return;
    }
    p = b - 3; x = box_x(p % 3); y = cell_y(p);
    lcd_fill(x, y, UI_BOX_W, UI_CELL_H, bg);
    for (k = 0; k < 3; k++) shown[3 + p * 3 + k][0] = 0;
    badge(p, badge_k[p] == 0xFF ? BK_CELL : badge_k[p]);
}

static void box(uint8_t b, uint16_t bg) { if (box_bg[b] != bg) box_draw(b, bg); }

void ui_main_init(void)
{
    uint8_t b;
    theme_load();
    lcd_fill(0, 0, LCD_PX_W, LCD_PX_H, th(R_BG));
    for (b = 0; b < NPORTS; b++) { last_st[b] = 0xFF; last_cv[b] = 0; pulse[b] = 0; badge_k[b] = 0xFF; was_empty[b] = 0; fill_lvl[b] = FILL_NEW; }
    for (b = 0; b < NBOX; b++) box_draw(b, b < 3 ? th(R_BOX) : idle_bg);
    quiet_n = 0; saver = 0;
    next_el = 0;
}

/* pad with spaces to n characters, so a shorter text overwrites the previous one */
static void pad(char XD *t, uint8_t n) { uint8_t i = slen(t); while (i < n) t[i++] = ' '; t[i] = 0; }

static void frame(uint8_t x, uint8_t y, uint16_t c)
{
    lcd_fill(x, y, UI_BOX_W, UI_FRAME, c);
    lcd_fill(x, (uint8_t)(y + UI_CELL_H - UI_FRAME), UI_BOX_W, UI_FRAME, c);
    lcd_fill(x, y, UI_FRAME, UI_CELL_H, c);
    lcd_fill((uint8_t)(x + UI_BOX_W - UI_FRAME), y, UI_FRAME, UI_CELL_H, c);
}

static uint16_t status_color(uint8_t state)
{
    switch (state) {
    case PS_CHARGE: return th(R_VOLT);
    case PS_FULL:   return th(R_FULLTX);
    case PS_FAULT:  return th(R_BAD);
    case PS_BLEED:  return th(R_INFO);
    default:        return th(R_WARN);
    }
}

/* How near port p is to done, 0..7: under 6 is red-orange, 6 yellow, 7 green.  Charging: its voltage from 0.9 V under the target
 * (0) up to it, 112 mV a level.  Draining (and resting above a storage target): how far it still is above the target.  The
 * first reading is taken as it is.  After that a new level has to last about 5 s, and a charging one takes 60 mV under a step
 * to go back down, so a reading that wavers does not flicker the colour. */
#define FILL_HOLD 10                                 /* changes of s->blink, one each half second */
static void fill_step(const ui_state_t *s, uint8_t p) REENT
{
    static uint16_t XD v, low;
    static uint8_t XD n;
    v = cal_port_mv(s->v[p]); low = cal_port_mv(s->tgt);
    if (s->state[p] == PS_BLEED || (s->state[p] == PS_REST && (s->volt == VOLT_3_80 || s->volt == VOLT_3_85) && v > low)) {
        n = v > (uint16_t)(low + 90) ? 0 : v > (uint16_t)(low + 45) ? 6 : 7;
    } else {
        low -= 900;
        n = 0;
        while (n < 7 && v >= (uint16_t)(low + 112)) { low += 112; n++; }
        if (fill_lvl[p] != FILL_NEW && n < fill_lvl[p] && n < 7 && (uint16_t)(v + 60) >= (uint16_t)(low + 112)) n++;
    }
    if (fill_lvl[p] == FILL_NEW) fill_lvl[p] = 0;                  /* the first reading is taken at once */
    else {
        if (n == fill_lvl[p]) { fill_hold[p] = 0; return; }
        if (s->blink == fill_seen[p]) return;
        fill_seen[p] = s->blink;
        if (++fill_hold[p] < FILL_HOLD) return;
        fill_hold[p] = 0;
    }
    fill_lvl[p] = n;
}

/* The top row's own numbers, 6 x 14 with cut corners, one byte a row: 0..9, then the point. */
static const CODE uint8_t top_digit[11][14] = {
    { 0x78, 0xFC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xFC, 0x78 },
    { 0x30, 0x70, 0x70, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x78, 0x78 },
    { 0x78, 0xFC, 0x0C, 0x0C, 0x0C, 0x0C, 0xFC, 0xFC, 0xC0, 0xC0, 0xC0, 0xC0, 0xFC, 0x78 },
    { 0x78, 0xFC, 0x0C, 0x0C, 0x0C, 0x0C, 0xFC, 0xFC, 0x0C, 0x0C, 0x0C, 0x0C, 0xFC, 0x78 },
    { 0x48, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xFC, 0xFC, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x08 },
    { 0x78, 0xFC, 0xC0, 0xC0, 0xC0, 0xC0, 0xFC, 0xFC, 0x0C, 0x0C, 0x0C, 0x0C, 0xFC, 0x78 },
    { 0x78, 0xFC, 0xC0, 0xC0, 0xC0, 0xC0, 0xFC, 0xFC, 0xCC, 0xCC, 0xCC, 0xCC, 0xFC, 0x78 },
    { 0x78, 0xFC, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x08 },
    { 0x78, 0xFC, 0xCC, 0xCC, 0xCC, 0xCC, 0xFC, 0xFC, 0xCC, 0xCC, 0xCC, 0xCC, 0xFC, 0x78 },
    { 0x78, 0xFC, 0xCC, 0xCC, 0xCC, 0xCC, 0xFC, 0xFC, 0x0C, 0x0C, 0x0C, 0x0C, 0xFC, 0x78 },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x60, 0x60 },
};
static uint8_t XD top_mark;                  /* beside the amps: 0 nothing, 1 the bolt (charging), 2 the chevron (a storage run) */
static void run_mark(const ui_state_t *s) REENT
{
    static uint8_t XD p, st;
    top_mark = 0;
    if (!s->run) return;
    for (p = 0; p < NPORTS; p++) {                /* a port still being worked on: testing, charging, resting or draining */
        st = s->state[p];
        if (st == PS_PROBE || st == PS_CHARGE || st == PS_REST || st == PS_BLEED) top_mark = 1;
    }
    if (top_mark && (s->volt == VOLT_3_80 || s->volt == VOLT_3_85)) top_mark = 2;
}

static void header(const ui_state_t *s, uint8_t e, char XD *t) REENT
{
    static uint8_t XD n, i, x, pitch, num, all, was;
    static char XD c[2];
    static const CODE char *const ALARM[] = { "", "VIN!", "VCC!", "RAIL!", "", "V LIM!", "HOT!" };   /* by STOP_*; 6 characters at most */
    uint16_t col = th(R_TEXT), bg = th(R_BG);
    if (s->ps) {                                     /* port settings: what this is, the port, what the keys do */
        if (e == 0) scopy(t, "PORTS");
        else if (e == 1) {
            if (s->locked) { scopy(t, "LOCKED"); col = th(R_WARN); }
            else { scopy(t, "PORT "); t[5] = (char)('1' + s->sel); t[6] = 0; }
        } else scopy(t, s->ps == 2 ? "- + OK" : "< > OK");
    } else if (e == 0) {
        was = top_mark; run_mark(s);
        fmt_a1(t, cal_set_to_ma(s->iset));
        if (s->mixed && !top_mark) { uint8_t n = slen(t); t[n] = '*'; t[n + 1] = 0; }
    } else if (e == 1) {
        static const CODE char *const VIEW[] = { "AMPS", "MAH IN", "ETA", "HEALTH" };   /* by UV_* */
        if (s->alarm) { scopy(t, ALARM[s->alarm]); col = th(R_WARN); }
        else if (s->view_lbl) { scopy(t, VIEW[s->view]); col = th(R_INFO); }
        else if (s->usb_off && s->tphase) { scopy(t, "NO USB"); col = th(R_GOOD); }   /* 1 s in 4, like the targets in the port cells */
        else { fmt_vin(t, cal_vin_mv(s->vin)); col = s->usb_off ? th(R_GOOD) : th(R_VIN); }
    } else fmt_v2(t, cal_port_mv(s->tgt));
    if (col == th(R_TEXT) || col == th(R_VIN)) col = UI_C_NUM;   /* the plain numbers take the theme's colour; warnings keep theirs */
    box(e, bg);
    lcd_bold = 1;                                             /* the top row is printed bold */
    /* Tall.  A number is spread out, without its unit: the label says what it is; A word is
     * printed as it is.  Only the characters that changed are drawn.  (Here, not in a function: stack.) */
    num = !s->ps && t[0] >= '0' && t[0] <= '9';
    n = slen(t);
    if (num) {                                       /* drop the unit */
        for (i = 0, x = 0; i < n; i++) if (t[i] != 'A' && t[i] != 'V') t[x++] = t[i];
        t[x] = 0; n = x;
    }
    all = !shown[e][0] || shown_fg[e] != col || slen(shown[e]) != n || (shown[e][0] >= '0' && shown[e][0] <= '9') != num;
    pitch = !num ? 6 : n > 4 ? 7 : 8;
    x = (uint8_t)(box_x(e) + (!num ? 16 : e != 1 ? 14 : n > 4 ? 14 : 15));
    if (all) lcd_fill((uint8_t)(box_x(e) + (e == 1 ? 12 : 10)), UI_HDR_Y + 2, e == 1 ? 40 : 42, 16, bg);
    c[1] = 0;
    for (i = 0; i < n; i++, x += pitch) {
        if (!all && shown[e][i] == t[i]) continue;
        c[0] = t[i];
        if (num && ((c[0] >= '0' && c[0] <= '9') || c[0] == '.'))
            lcd_bitmap(x, UI_HDR_Y + 2, 6, 14, top_digit[c[0] == '.' ? 10 : c[0] - '0'], col, bg);
        else
            lcd_text(x, UI_HDR_Y + 2, c, 1, 2, col, bg);
    }
    if (!e && !s->ps && (all || was != top_mark)) {
        x = (uint8_t)(box_x(0) + 38);
        if (top_mark) lcd_bitmap(x, UI_HDR_Y + 2, 14, 14, top_mark == 2 ? chevron_bits : bolt_bits, col, bg);
        else if (!all) lcd_fill(x, UI_HDR_Y + 2, 14, 14, bg);
    }
    scopy(shown[e], t); shown_fg[e] = col;
    lcd_bold = 0;
}

/* Each header box's inline label: A (current), IN (input, red on an alarm), V (target). */
static void header_icon(const ui_state_t *s, uint8_t e, uint16_t bg) REENT
{
    static const CODE char *const LABEL[] = { "A", "IN", "V" };
    uint8_t k = (uint8_t)(e == 1 && s->alarm ? 2 : 1);
    if (hdr_icon[e] == k) return;                    /* only when it changes: the control pass is the charger's clock */
    hdr_icon[e] = k;
    lcd_bold = 1;
    lcd_text((uint8_t)(box_x(e) + (e == 1 ? 0 : 1)), UI_HDR_Y + 9, LABEL[e], 1, 1, k == 2 ? th(R_BAD) : UI_C_NEON, bg);
    lcd_bold = 0;
}

/* ROT: the 2-pixel strip between the header and the cells (y 20-21) is a charge bar for the whole charger: how close the cells are
 * to the target on average (a full cell counts as there; 0.9 V away counts as nothing), green while running,
 * grey when stopped.  Redrawn on each visit of the target box, about 3 ms. */
#define BAR_Y     20
#define BAR_SPAN  900                            /* mV from the target that counts as an empty cell */
static void charge_bar(const ui_state_t *s) REENT
{
    uint8_t p, n = 0, w;
    uint16_t tgt = cal_port_mv(s->tgt), v, d;
    uint32_t sum = 0;
    for (p = 0; p < NPORTS; p++) {
        if (s->state[p] == PS_IDLE || s->set[p] == PV_OFF) continue;
        n++;
        if (s->state[p] == PS_FULL) { sum += BAR_SPAN; continue; }
        v = cal_port_mv(s->v[p]);
        d = v > tgt ? v - tgt : tgt - v;
        sum += d >= BAR_SPAN ? 0 : BAR_SPAN - d;
    }
    w = n ? (uint8_t)(sum * (LCD_PX_W - 2) / ((uint32_t)n * BAR_SPAN)) : 0;
    lcd_fill(1, BAR_Y, w, 2, !s->run ? th(R_DIM) : logo_th ? UI_C_NEON : 0x2E64);   /* GREEN: nearer the finished box's green */
    lcd_fill((uint8_t)(1 + w), BAR_Y, (uint8_t)(LCD_PX_W - 2 - w), 2, th(R_BOX));
}

/* "0.5A", the current a port charges at */
static void amps1(char XD *t, uint8_t iu) { fmt_a1(t, cal_set_to_ma(iu)); }

/* ROT: a port's eye.  Charging, it looks around (faster the more current flows); asleep when idle, opening for a moment now and then;
 * for a while after a port gets a cell, finishes or faults, every eye looks toward that port.
 * One plain step per statement, all in external RAM: element(), which calls this, is the deepest stack frame of the firmware. */
static uint8_t XD eye_spr;
static void eye(const ui_state_t *s, uint8_t p, uint8_t st)
{
    /* one fixed symbol per state, by PS_*: idle, testing, charging, rest, full, bleed, fault */
    static const CODE uint8_t SYM[7] = { SPR_EYE_SHUT, SPR_EYE_HALF, SPR_EYE_OPEN, SPR_EYE_REST, SPR_SPIKE, SPR_DROP, SPR_SKULL_S };
    (void)s; (void)p;
    eye_spr = SYM[st];
}

/* the lower line of a cell in the views other than the current: 6 characters; 0 = nothing to say yet (the current is shown) */
static uint8_t view_text(const ui_state_t *s, uint8_t p, char XD *t) REENT
{
    static uint16_t XD q;
    static uint8_t XD n;
    if (s->view == UV_MAH) { n = fmt_u(t, stats.mah[p]); scopy(t + n, "MAH"); return 1; }
    if (s->view == UV_ETA) {
        q = stats.eta_s[p];
        if (!q) { scopy(t, "DONE"); return 1; }
        if (q == ETA_UNKNOWN) { scopy(t, "@?MIN"); return 1; }
        q = (uint16_t)((q + 59u) / 60u);                                   /* minutes, rounded up: "~12MIN", from 100 on "~123M" */
        t[0] = '@';                                                   /* drawn as a tilde: an estimate */
        n = (uint8_t)(1 + fmt_u(t + 1, q));
        scopy(t + n, q < 100 ? "MIN" : "M");
        return 1;
    }
    q = stats.r_mohm[p];                                                   /* UV_HEALTH: the grade, 1 s in 4 the number */
    if (!q) { scopy(t, "--"); return 1; }
    if (s->tphase) { n = fmt_u(t, q); scopy(t + n, "MR"); return 1; }
    { static const CODE char *const G[] = { "", "GOOD", "TIRED", "RETIRE", "BAD" }; scopy(t, G[stats_grade(q)]); }
    return 1;
}

/* where the two text fields of a port cell sit, by part: the voltage (1x2), the line under it (1x1) */
static const CODE struct { uint8_t dx, dy, sy; } FLD[2] = { { UI_CELL_VX, UI_CELL_VY, 2 }, { UI_CELL_IX, UI_CELL_IY, 1 } };

/* One element of the screen: each branch decides the text t, its colour fg and the box colour bg, and the one put() at the end
 * draws it.  A dot or frame is not text: it is drawn by its branch, which returns. */
static void element(const ui_state_t *s, uint8_t e) REENT
{
    static char XD t[10];                      /* external RAM: direct RAM is full */
    uint8_t k, p, part, x, y, st, off, full;
    uint16_t fg, bg;
    static uint8_t XD tint;                    /* external RAM: keeps the stack frame small */
    if (e < 3) { header(s, e, t); return; }
    k = e - 3; p = k / 3; part = k % 3;
    x = box_x(p % 3); y = cell_y(p);
    st = s->state[p]; off = s->set[p] == PV_OFF;
    full = !s->ps && st == PS_FULL;                  /* a full port's cell is tinted, so it shows from across the room */
    /* the whole field shows the state: very dark green while working, bright green when done, dark red on a fault */
    tint = 0;
    if (!s->ps) {
        if (full) tint = 1;
        else if (st == PS_FAULT) tint = 3;
        else if (st != PS_IDLE || (settings.theme != 1 && s->v[p] >= SAVER_EMPTY)) tint = 2;   /* a cell not charging: the theme's colours too */
    }
    bg = tint == 1 ? UI_C_DONE : tint == 2 ? UI_C_WORK : tint == 3 ? UI_C_ERRBG : idle_bg;
    if (tint == 1) {                             /* a full port: CHARGE DONE's colour, or at storage voltage STORAGE DONE's */
        static uint8_t XD done;
        done = s->volt != VOLT_3_80 && s->volt != VOLT_3_85 ? settings.cdone : settings.sdone;
        if (done) bg = FIELD[(uint8_t)(done - 1)];
    }
    if (!s->ps) {
        static uint8_t XD emp;                       /* external RAM: element's stack frame stays at its stock size */
        emp = st == PS_IDLE && s->v[p] < SAVER_EMPTY;
        /* a port that has just gone full or faulted: every eye looks at it */
        if (part == 0) {
            if ((st == PS_FULL || st == PS_FAULT) && last_st[p] != 0xFF && last_st[p] != st) { look_p = p; look_n = 40; }
            last_st[p] = st;
            if (was_empty[p] && !emp) { look_p = p; look_n = 20; box_draw(3 + p, bg); }   /* a cell went in: every eye looks */
            was_empty[p] = emp;
        }
        if (emp) {
            /* an empty port: static with its eye asleep in it.  The static is drawn 7 rows a visit, again only at the slow refresh (about every 6 s), the
             * eye when it changes: the control pass is the charger's clock, so drawing must stay cheap on average. */
            box(3 + p, bg);
            eye(s, p, st);
            if (part == 2) {
                if (badge_k[p] != BK_EMPTY) badge(p, BK_EMPTY);
                if (shown[e][1] != (char)(eye_spr + 1)) {
                    shown[e][1] = (char)(eye_spr + 1);
                    lcd_sprite2((uint8_t)(x + 24), (uint8_t)(y + 7), 14, 14, SPR_BITS(eye_spr), 0, 0, UI_C_NEON, 0, (uint16_t)(anim | 1u));
                }
                return;
            }
            if (shown[e][0] != 'S') {                /* once, and again at the screen's slow refresh (about every 6 s): */
                static uint8_t XD r7;                 /* 7 rows a visit, so no control pass grows by more than about 4 ms */
                r7 = shown[e][0] == 'a' ? 7 : 0;
                lcd_sprite2((uint8_t)(x + 11), (uint8_t)(y + part * 14 + r7), UI_BOX_W - 11, 7, SPR_BITS(eye_spr), 13, (uint8_t)(7 - part * 14 - r7),
                            UI_C_NEON, 0, (uint16_t)(anim * 13u + p * 101u + 1u));
                shown[e][0] = r7 ? 'S' : 'a';
                shown[3 + p * 3 + 2][1] = (char)(eye_spr + 1);
            }
            return;
        }
    }
    if (tint != 2 || st == PS_IDLE) { fill_lvl[p] = FILL_NEW; fill_hold[p] = 0; }
    else if (part == 0) fill_step(s, p);
    box(3 + p, bg);
    if (s->ps) {                                     /* port settings: the value big, what kind of value small, a frame round the selection */
        uint8_t edit = s->ps == 2 && p == s->sel;
        if (part == 0) {
            if (off) scopy(t, "OFF"); else amps1(t, s->want[p]);
            if (edit) { uint8_t n = slen(t), i; for (i = n; i > 0; i--) t[i] = t[i - 1]; t[0] = '<'; t[n + 1] = '>'; t[n + 2] = 0; }
            pad(t, 6);
            fg = edit ? th(R_WARN) : off ? th(R_DIM) : th(R_TEXT);
        } else if (part == 1) {
            scopy(t, off ? "OFF" : s->set[p] == PV_AUTO ? "AUTO" : "SET");
            pad(t, 5);
            fg = off || s->set[p] == PV_AUTO ? th(R_DIM) : th(R_INFO);
        } else {
            uint8_t f = p != s->sel ? 0 : !edit ? 1 : s->blink ? 2 : 3;      /* none, selected, editing (blinks) */
            uint16_t fc = f == 1 ? th(R_INFO) : f == 2 ? th(R_WARN) : th(R_BOX);
            if (changed(e, fc)) frame(x, y, fc);
            return;
        }
    } else if (part == 0) {
        fmt_v2(t, cal_port_mv(s->v[p]));
        if (ROT) t[4] = 0;                           /* ROT: "3.78", small, the unit is in the header */
        fg = off ? th(R_DIM) : full ? th(R_FULLTX) : th(R_VOLT);
        if (ROT && !off && st == PS_CHARGE) {         /* a charging voltage that rises flashes green for a moment */
            static uint16_t XD cv;                    /* external RAM: element's stack frame stays at its stock size */
            cv = cal_port_mv(s->v[p]) / 10;
            if (last_cv[p] && cv > last_cv[p]) pulse[p] = 2;
            last_cv[p] = cv;
            if (pulse[p]) { pulse[p]--; fg = UI_C_NEON; }
        } else last_cv[p] = 0;
        if (tint) fg = tint == 2 ? UI_C_NEON : tint == 3 ? 0xFFFF : 0x0000;
        if (tint == 2 && !logo_th) fg = 0x656A;   /* GREEN: the battery voltage a little brighter than the rest */
        if (full) scopy(t, "OK  ");
        if (ROT) { put(e, x + 13, y + 2, 2, fg, bg, t); return; }
    } else if (part == 1) {
        /* charging: the measured current, 1 s in 4 the target; idle: the target; an OFF port says so; else the state */
        static const CODE char *const NAME[] = { "", "TEST", "", "REST", "FULL", "DRAIN", "ERR" };   /* by PS_* */
        fg = full ? th(R_BG) : status_color(st);
        if (st == PS_IDLE && off) { scopy(t, "OFF"); fg = th(R_DIM); }
        else if ((st == PS_CHARGE && s->tphase && !s->view) || st == PS_IDLE) { t[0] = '>'; amps1(t + 1, s->want[p]); fg = th(R_INFO); }
        else if (st == PS_CHARGE && s->parked[p]) { scopy(t, "LIMIT"); fg = th(R_WARN); }      /* waiting for room under a user limit */
        else if (s->view && (st == PS_CHARGE || st == PS_FULL) && view_text(s, p, t)) fg = full ? fg : th(R_INFO);   /* a full cell keeps its own colours */
        else if (st == PS_CHARGE) fmt_a2(t, cal_port_ma(s->i[p]));
        else scopy(t, NAME[st]);
        if (full && !s->view) { fmt_v2(t, cal_port_mv(s->v[p])); t[4] = 'V'; t[5] = 0; }
        if (tint) fg = tint == 2 ? UI_C_NEON : tint == 3 ? 0xFFFF : 0x0000;
        if (st == PS_BLEED && !s->ps) {              /* draining: on a storage setting (3.80 or 3.85 V) it says STORAGE; orange */
            if (s->volt == VOLT_3_80 || s->volt == VOLT_3_85) scopy(t, "STORAGE"); else scopy(t, "DRAIN");
            {
                static uint8_t XD sr;
                sr = settings.sind;                                 /* 0 MULTI, 1 THEME, 2.. the colours */
                if (sr == 1) sr = (uint8_t)(settings.theme + 1); else if (sr) sr--;
                fg = FIELD[settings.theme];                         /* the word on MULTI: the theme's colour */
                if (sr) fg = ONE[(uint8_t)((uint8_t)(sr << 2) - 1)];    /* a locked colour: the word matches */
            }
        }
        if (ROT) {                                   /* ROT: small, under the eye; from x + 7, so that "STORAGE" (7) fits the cell */
            static uint8_t XD n;
            n = slen(t);
            if (n < 7) { t[n + 1] = 0; for (; n; n--) t[n] = t[n - 1]; t[0] = ' '; }   /* shorter words stay where they were */
            pad(t, 7);
            put(e, x + 7, y + 19, 1, fg, bg, t); return;
        }
    } else {
        st &= 7;
        fg = tint == 2 ? UI_C_NEON : tint ? 0x0000 : th(R_DOT0 + st);
        if (tint == 2 && (st == PS_CHARGE || st == PS_REST || st == PS_BLEED)) {
            /* the bolt, pause and drain arrow are red-orange, yellow close to done, green nearly there; the bolt and the arrow
             * breathe, dim to bright and back */
            /* one breath, 3.0 s (a step is 32 passes of 4.5 ms): fully lit for 11 of the 21 steps, then the dip */
            static const CODE uint8_t BREATH[21] = { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2, 2, 1, 1, 0, 0, 1, 1, 2, 2 };
            static uint8_t XD c;
            c = fill_lvl[p] == FILL_NEW || fill_lvl[p] < 6 ? 0 : fill_lvl[p] == 6 ? 4 : 8;
            c += st == PS_REST ? 3 : BREATH[(uint8_t)((uint8_t)(anim >> 5) % 21u)];
            /* a colour locked in PREFERENCES: draining, and resting on a storage setting, follow STORAGE INDICATOR; else CHARGE's */
            static uint8_t XD one;
            if (st == PS_BLEED || (st == PS_REST && (s->volt == VOLT_3_80 || s->volt == VOLT_3_85))) {
                one = settings.sind;
                if (one == 1) one = (uint8_t)(settings.theme + 1); else if (one) one--;
            } else one = settings.bolt;
            fg = one ? ONE[(uint8_t)((uint8_t)((uint8_t)(one - 1) << 2) + (c & 3))] : thv[(uint8_t)(5 + c)];
        }
        if (st == PS_FAULT) fg = s->blink ? UI_C_NOENTRY : bg;  /* errors blink */
        {
            /* the port number's colour, then the big eye: sprites 0..6 are the PS_* icons; a charging eye looks around and blinks */
            static uint8_t XD bk;                     /* external RAM: element's stack frame stays at its stock size */
            bk = st == PS_FAULT ? BK_FAULT : BK_CELL;
            if (!s->ps && badge_k[p] != bk) badge(p, bk);
            eye(s, p, st);                            /* eye_spr: worked out outside this deep frame */
            if (changed(e, fg) | (shown[e][1] != (char)(eye_spr + 1))) {
                shown[e][1] = (char)(eye_spr + 1);
                if (st == PS_FAULT) {
                    lcd_bitmap((uint8_t)(x + 37), (uint8_t)(y + 2), 14, 14, noentry_bits, fg, bg);
                    if (fg != bg) lcd_fill((uint8_t)(x + 39), (uint8_t)(y + 8), 10, 2, 0xFFFF);
                } else if (st == PS_CHARGE) lcd_bitmap((uint8_t)(x + 37), (uint8_t)(y + 2), 14, 14, bolt_bits, fg, bg);   /* finer than a sprite */
                else if (st == PS_BLEED) lcd_bitmap((uint8_t)(x + 37), (uint8_t)(y + 2), 14, 14, chevron_bits, fg, bg);
                else lcd_sprite2((uint8_t)(x + 37), (uint8_t)(y + 2), 14, 14, SPR_BITS(eye_spr), 0, 0, fg, bg, 0);
            }
        }
        return;
    }
    put(e, x + FLD[part].dx, y + FLD[part].dy, FLD[part].sy, fg, bg, t);
}

static char XD dbg_shown[DBG_ROWS][DBG_COLS + 1];
static uint16_t XD dbg_col[DBG_ROWS];

void ui_text_enter(void)
{
    uint8_t r;
    lcd_fill(0, 0, LCD_PX_W, LCD_PX_H, th(R_BG));
    for (r = 0; r < DBG_ROWS; r++) dbg_shown[r][0] = 0;
}

void ui_text_row(uint8_t row, const char *text, uint16_t color)
{
    if (row >= DBG_ROWS) return;
    show(dbg_shown[row], &dbg_col[row], DBG_COLS, 0, (uint8_t)(row * 8), 1, color, th(R_BG), text);
}

/* Every REFRESH_EVERY-th step the element is redrawn even if it did not change: a glitch that corrupted a few pixels would
 * otherwise stay on screen forever (only changes are drawn). */
#define REFRESH_EVERY 64         /* must not share a factor with NELEM (21 = 3 x 7), or only some elements would ever be refreshed */
static uint8_t XD refresh_div;

static uint8_t quiet(const ui_state_t *s) REENT
{
    uint8_t p;
    if (s->run || s->ps || s->alarm || s->iset != saver_iset || s->volt != saver_volt) return 0;
    for (p = 0; p < NPORTS; p++) if (s->v[p] >= SAVER_EMPTY) return 0;
    return 1;
}

/* The screensaver: the logo and name in dim green static, with a black outline, fading out into the static and back.  One small
   job a step: a row band of static at a time, or the picture when its brightness changes. */
#define SV_EDGE 3                          /* the outline's width, pixels */
#define SV_BAND 4                          /* rows of static a step */
static const CODE uint8_t sv_fade[32] = {               /* one cycle: bright, out, gone, back */
    7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,  6, 5, 4, 3, 2, 1,  0, 0, 0, 0,  1, 2, 3, 4, 5, 6,
};
static uint16_t XD sv_i;                   /* the first run of the picture that can reach the row being drawn */
static uint8_t XD sv_y, sv_row, sv_t, sv_lvl;           /* that walk's row; the next row; the fade's clock and brightness */
static uint8_t XD sv_mask[LCD_PX_W];       /* a row: 0 static, 1 outline, 2 the picture (left as it is) */

/* the big logo at brightness 1..7, in the quad's colour; the chain stays gray */
static void logo_draw(uint8_t lvl)
{
    static const CODE uint16_t CHAIN[7] = { 0x1082, 0x2965, 0x39E7, 0x528A, 0x6B4D, 0x7BEF, 0x94B2 };
    pic_c[0] = CHAIN[(uint8_t)(lvl - 1)];
    pic_c[1] = QUAD[(uint8_t)(quad_c * 7u + lvl - 1u)];
    picture(16, 0, eucfpv_art, EUCFPV_BYTES);
}

static void saver_row_draw(uint8_t y) REENT
{
    static uint16_t XD i;
    static uint8_t XD x, a, w, ry, edge, kind;
    edge = sv_lvl < 3 ? 0 : SV_EDGE;                    /* a faint picture has no outline */
    for (x = 0; x < LCD_PX_W; x++) sv_mask[x] = 0;
    while (sv_i + 1 < EUCFPV_BYTES) {                   /* drop the runs too far above to matter */
        ry = (uint8_t)(sv_y + (eucfpv_art[sv_i + 1] >> 6));
        if ((uint8_t)(ry + SV_EDGE) >= y) break;
        sv_y = ry; sv_i += 2;
    }
    ry = sv_y;
    for (i = sv_i; sv_lvl && i + 1 < EUCFPV_BYTES; i += 2) {
        ry = (uint8_t)(ry + (eucfpv_art[i + 1] >> 6));
        if (ry > (uint8_t)(y + edge)) break;
        w = eucfpv_art[i + 1] & 63;
        if (!w || (uint8_t)(ry + edge) < y) continue;
        a = (uint8_t)(16 + (eucfpv_art[i] & 127));      /* the picture is at x 16 */
        if (edge) for (x = (uint8_t)(a - edge); x < (uint8_t)(a + w + edge); x++) if (!sv_mask[x]) sv_mask[x] = 1;
        if (ry == y) for (x = a; x < (uint8_t)(a + w); x++) sv_mask[x] = 2;
    }
    for (a = 0; a < LCD_PX_W; a = x) {
        kind = sv_mask[a];
        for (x = (uint8_t)(a + 1); x < LCD_PX_W && sv_mask[x] == kind; x++) ;
        if (kind == 0) lcd_noise(a, y, (uint8_t)(x - a), 1, (uint16_t)(anim * 13u + y * 101u + a * 37u + 1u));
        else if (kind == 1) lcd_fill(a, y, (uint8_t)(x - a), 1, 0x0000);
    }
}

static void saver_step(void) REENT
{
    static uint8_t XD r, lvl;
    if (saver_row < 4) { lcd_fill(0, (uint8_t)(saver_row * 20), LCD_PX_W, 20, 0x0000); saver_row++; return; }
    if (saver_row == 4) { saver_row = 5; sv_row = 0; sv_i = 0; sv_y = 0; sv_t = 0; sv_lvl = 0; }
    lvl = sv_fade[sv_t >> 3];
    sv_t++;
    if (lvl != sv_lvl) {                                 /* a new brightness: the picture, and nothing else this step */
        sv_lvl = lvl;
        if (lvl) { logo_draw(lvl); return; }
    }
    lcd_green = 1;
    for (r = 0; r < SV_BAND; r++) saver_row_draw((uint8_t)(sv_row + r));
    lcd_green = 0;
    sv_row = (uint8_t)(sv_row + SV_BAND);
    if (sv_row >= LCD_PX_H) { sv_row = 0; sv_i = 0; sv_y = 0; }   /* from the top */
}

/* The startup screen, matching the screensaver: green static, the logo fading in, holding, fading out.  The same row drawing;
 * here each frame does a band of static and, when the brightness changes, the picture. */
#define SP_BAND 16                         /* rows of static a frame */
static void splash_rows(uint8_t rows) REENT
{
    static uint8_t XD r;
    lcd_green = 1;
    for (r = 0; r < rows; r++) {
        saver_row_draw(sv_row);
        if (++sv_row >= LCD_PX_H) { sv_row = 0; sv_i = 0; sv_y = 0; anim++; }
    }
    lcd_green = 0;
}

void ui_splash(void)
{
    theme_load();
    sv_row = 0; sv_i = 0; sv_y = 0; sv_lvl = 0;
    splash_rows(LCD_PX_H);                                  /* the whole screen static to begin with */
}

void ui_splash_frame(uint8_t n) REENT
{
    static uint8_t XD lvl;
    if (n < 5) lvl = 0;
    else if (n < 26) lvl = (uint8_t)((n - 5) / 3 + 1);      /* in: 1 to 7 */
    else if (n < 80) lvl = 7;
    else if (n < 94) lvl = (uint8_t)(6 - (n - 80) / 2);     /* out: 6 to 0 */
    else lvl = 0;
    if (lvl != sv_lvl) {
        sv_lvl = lvl;
        if (lvl) logo_draw(lvl);
    }
    splash_rows(SP_BAND);
}

void ui_main_step(const ui_state_t *s)
{
    uint8_t e = next_el;
    anim++;
    if (look_n && e == 0) look_n--;                   /* counted in rounds of the screen (21 passes): about 4 s */
    if (quiet(s)) { if (quiet_n < SAVER_AFTER) quiet_n++; }
    else {
        quiet_n = 0; saver_iset = s->iset; saver_volt = s->volt;
        if (saver) ui_main_init();                    /* back to the charger screen, all of it repainted */
    }
    if (quiet_n >= SAVER_AFTER) {
        if (!saver) saver_row = 0;
        saver = 1;
        if ((anim & 7) == 0) saver_step();
        return;
    }
    if (++next_el == NELEM) next_el = 0;
    if (++refresh_div >= REFRESH_EVERY) {
        refresh_div = 0;
        shown[e][0] = 0;
    }
    element(s, e);
    if (e < 3 && !s->ps) { header_icon(s, e, box_bg[e]); if (e == 2) charge_bar(s); }   /* after element: less stack */
}

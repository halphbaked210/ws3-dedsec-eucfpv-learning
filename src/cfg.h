/* User settings, kept in one EEPROM page: a layout byte, then the fields of cfg_t in order.  A page without the layout byte
 * (erased flash, or an older layout) gives the defaults, and so does one whose check byte (after the fields) does not match.  The app works on `settings` directly and calls cfg_save(). */
#ifndef CFG_H
#define CFG_H
#include "compat.h"
#include "sup.h"
#include "board.h"

#define CFG_ADDR     0x0600           /* the last sector of a 2 KB settings area (some units have only 2 KB) */
#define CFG_LAYOUT   0xC1             /* change it whenever cfg_t or the page changes: an old page then loads the defaults (0xB5: check byte
                                         added; 0xB6: the theme byte became hv, ALLOW 4.35V;
                                         0xB7: theme added; 0xB8: bolt added;
                                         0xB9: storage indicator and storage done added;
                                         0xBA: charge done added, more colours;
                                         0xBC: quad colour added;
                                         0xBD: purple theme, all storage colours;
                                         0xBE: DONE REMINDER and POWER UP;
                                         0xBF: PORT DONE and ALL DONE; 0xC0: BUTTONS; 0xC1: ALL DONE SCREEN) */

typedef struct {
    uint8_t cur;                      /* charge current, iu: 21..91 (0.3..1.3 A) */
    uint8_t volt;                     /* target voltage, sup.h VOLT_* */
    uint8_t sound;                    /* 0 off, 1 on, 2 on with a heartbeat while charging */
    uint8_t hv;                       /* 1 (default) = the 4.35 V (LiHV) target may be chosen; 0 = it is skipped and refused (LiPo-only use) */
    uint8_t ilim, vmin, vcut, lmode;  /* input limits, limits.h lim_cfg_t */
    uint8_t ch_cur[NPORTS];           /* a current per port, 0 = the global one */
    uint8_t ch_off;                   /* bit k set: port k sits the run out */
    uint8_t usb_off;                  /* 1 = DISABLE USB POWER: the input bypass (P5.3) is never turned on, see hal_profile */
    uint8_t theme;                    /* the colours: 0 green, 1 gray, 2 red, 3 blue, 4 yellow, 5 purple */
    uint8_t bolt;                     /* CHARGE ICON: 0 by charge (orange, yellow, green), else 1 green, 2 gray, 3 red,
                                         4 blue, 5 yellow, 6 purple */
    uint8_t cdone;                    /* CHARGE DONE, a full port's field: 0 the theme's, else a colour as CHARGE ICON */
    uint8_t sind;                     /* STORAGE ICON and its word: 0 multi, 1 the theme's colour, 2..7 the colours in CHARGE ICON's order */
    uint8_t sdone;                    /* STORAGE DONE, the field at storage voltage: 0 the theme's, else a colour as CHARGE ICON */
    uint8_t quad;                     /* QUAD, the logo on the startup, screensaver and finish screens: 0 the theme's, else a colour as CHARGE ICON */
    uint8_t remind;                   /* 1 (default): all full, a triple beep every 30 min, SOUND off or not */
    uint8_t pwrbeep;                  /* 1 (default): three rising chirps at power up (SOUND on) */
    uint8_t portbeep;                 /* 1 (default): a double beep when one port finishes (SOUND on) */
    uint8_t allbeep;                  /* 1 (default): the triple beep when every cell is full (SOUND on) */
    uint8_t btnbeep;                  /* 1 (default): a beep on each button press (SOUND on) */
    uint8_t endscr;                   /* 1 (default): the finish screen opens when every cell is full */
} cfg_t;

extern cfg_t XD settings;

/* pure: turn a raw stored byte into a valid setting (erased flash = 0xFF -> default) */
uint8_t cfg_valid_current(uint8_t raw);       /* 21, 28 ... 91, else 21 */
uint8_t cfg_valid_volt(uint8_t raw);          /* 0..3 (4.20 / 4.35 / 3.80 / 3.85 V), else 0 */
uint8_t cfg_valid_buzzer(uint8_t raw);        /* 0 off, 2 on with a heartbeat while charging, anything else on (erased 0xFF = on) */
uint8_t cfg_valid_ilim(uint8_t raw);          /* 0 (off) or 5..100 (0.1 A), else 0 */
uint8_t cfg_valid_vmin(uint8_t raw);          /* 0 (off) or 96..230 (limits.h VMIN_MV), else 4.90 V */
uint8_t cfg_valid_lmode(uint8_t raw);         /* a limits.h LM_* regulation mode, else LM_BY_CH */
uint8_t cfg_valid_hv(uint8_t raw);            /* 0 = 4.35 V switched off, else 1 (allowed: the default, whoop cells are mostly LiHV) */
uint8_t cfg_valid_ch_cur(uint8_t raw);        /* 21, 28 ... 91, else 0 (same as the global setting) */
uint8_t cfg_valid_ch_off(uint8_t raw);        /* one bit per port, else (erased flash) none */
uint8_t cfg_valid_usb_off(uint8_t raw);       /* 1 = USB power disabled, else 0 */
uint8_t cfg_valid_theme(uint8_t raw);         /* 0..5, else 0 */
uint8_t cfg_valid_color(uint8_t raw);         /* 0..6, else 0 */
void    cfg_validate(void);                   /* every field of `settings` through its rule */

/* target only */
void    cfg_load(void);
void    cfg_save(void);                       /* writes the page only when something changed */

#endif

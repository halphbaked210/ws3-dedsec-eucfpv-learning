#include "cfg.h"
#include "cal.h"
#include "limits.h"
#include "sup.h"
#include "board.h"

uint8_t cfg_valid_current(uint8_t raw)
{
    return cal_cur_valid(raw) ? raw : CUR_MIN;
}

uint8_t cfg_valid_volt(uint8_t raw) { return raw < NVOLTS ? raw : 0; }

uint8_t cfg_valid_buzzer(uint8_t raw) { return raw == 2 ? 2 : raw != 0; }   /* 0 off, 1 on, 2 on with a heartbeat while charging */
uint8_t cfg_valid_ilim(uint8_t raw) { return (raw >= ILIM_MIN && raw <= ILIM_MAX) ? raw : ILIM_OFF; }
uint8_t cfg_valid_vmin(uint8_t raw) { return (raw == VMIN_OFF || (raw >= VMIN_MIN && raw <= VMIN_MAX)) ? raw : VMIN_DEFAULT; }
uint8_t cfg_valid_lmode(uint8_t raw) { return raw < LM_NMODES ? raw : LM_BY_CH; }
uint8_t cfg_valid_hv(uint8_t raw) { return raw != 0; }     /* allowed unless switched off (erased = default = allowed) */
uint8_t cfg_valid_ch_cur(uint8_t raw) { return cal_cur_valid(raw) ? raw : 0; }
uint8_t cfg_valid_ch_off(uint8_t raw) { return raw < (1u << NPORTS) ? raw : 0; }
uint8_t cfg_valid_usb_off(uint8_t raw) { return raw == 1; }
uint8_t cfg_valid_theme(uint8_t raw) { return raw < 6 ? raw : 0; }
uint8_t cfg_valid_color(uint8_t raw) { return raw < 7 ? raw : 0; }

cfg_t XD settings;

void cfg_validate(void)
{
    uint8_t k;
    settings.cur = cfg_valid_current(settings.cur);
    settings.volt = cfg_valid_volt(settings.volt);
    settings.sound = cfg_valid_buzzer(settings.sound);
    settings.hv = cfg_valid_hv(settings.hv);
    settings.ilim = cfg_valid_ilim(settings.ilim);
    settings.vmin = cfg_valid_vmin(settings.vmin);
    settings.vcut = settings.vcut == 1;
    settings.lmode = cfg_valid_lmode(settings.lmode);
    for (k = 0; k < NPORTS; k++) settings.ch_cur[k] = cfg_valid_ch_cur(settings.ch_cur[k]);
    settings.ch_off = cfg_valid_ch_off(settings.ch_off);
    settings.usb_off = cfg_valid_usb_off(settings.usb_off);
    settings.theme = cfg_valid_theme(settings.theme);
    settings.bolt = cfg_valid_color(settings.bolt);
    settings.cdone = cfg_valid_color(settings.cdone);
    settings.quad = cfg_valid_color(settings.quad);
    settings.remind = settings.remind ? 1 : 0;      /* erased = on */
    settings.pwrbeep = settings.pwrbeep ? 1 : 0;
    settings.portbeep = settings.portbeep ? 1 : 0;
    settings.allbeep = settings.allbeep ? 1 : 0;
    settings.btnbeep = settings.btnbeep ? 1 : 0;
    settings.endscr = settings.endscr ? 1 : 0;
    settings.sind = settings.sind < 8 ? settings.sind : 0;
    settings.sdone = settings.sdone < 7 ? settings.sdone : 0;
    if (!settings.hv && settings.volt == VOLT_4_35) settings.volt = VOLT_4_20;   /* 4.35 V only once it is allowed */
}

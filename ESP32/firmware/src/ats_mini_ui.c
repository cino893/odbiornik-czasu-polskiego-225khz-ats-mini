#include "ats_mini_ui.h"
#include "ats_site_cal.h"
#include "eczas_app/cal.h"
#include "si4732_proto.h"
#include "usb_mode_proto.h"

#include <stdio.h>
#include <string.h>

/* Gray-code quadrature transition lookup table (Flash .rodata) */
static const int8_t QUAD_LUT[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
};

/* Weekday names (0=Sunday .. 6=Saturday) in Flash .rodata */
static const char *const PL_WEEKDAYS[7] = {
    "Niedziela",
    "Poniedziałek",
    "Wtorek",
    "Środa",
    "Czwartek",
    "Piątek",
    "Sobota"
};

static const char *const EN_WEEKDAYS[7] = {
    "Sunday",
    "Monday",
    "Tuesday",
    "Wednesday",
    "Thursday",
    "Friday",
    "Saturday"
};

static const char *const ZH_WEEKDAYS[7] = {
    "星期日",
    "星期一",
    "星期二",
    "星期三",
    "星期四",
    "星期五",
    "星期六"
};

/* MENU PROJEKTU item labels (indexed by ats_menu_item_t) in Flash .rodata */
static const char *const PL_MENU_LABELS[ATS_MENU_COUNT] = {
    "Zakładka PCSK-225",
    "Tryb pracy",
    "Serwer HTTP + Wi-Fi",
    "Filtr szumów USB",
    "Tryb USB",
    "Głośnik wewnętrzny",
    "Głośność",
    "Strojenie BFO",
    "Auto-strojenie ant.",
    "Częstotliwość LW",
    "Jasność ekranu",
    "Obrót ekranu",
    "Enkoder",
    "Język",
    "Kalibracja czasu",
    "Tryb wgrywania (BOOT)",
    "Powrót",
    "USB: NTP + WWW",
    "USB: Radio (Audio)",
    "USB: Czas (NMEA)"
};

static const char *const EN_MENU_LABELS[ATS_MENU_COUNT] = {
    "PCSK-225 tab",
    "Operating mode",
    "HTTP server + Wi-Fi",
    "USB noise filter",
    "USB mode",
    "Internal speaker",
    "Volume",
    "BFO tuning",
    "Antenna auto-tune",
    "LW frequency",
    "Screen brightness",
    "Screen rotation",
    "Encoder",
    "Language",
    "Time calibration",
    "Flash mode (BOOT)",
    "Back",
    "USB: NTP + WWW",
    "USB: Radio (Audio)",
    "USB: Time (NMEA)"
};

static const char *const ZH_MENU_LABELS[ATS_MENU_COUNT] = {
    "PCSK-225 页面",
    "工作模式",
    "HTTP 服务器 + Wi-Fi",
    "USB 降噪",
    "USB 模式",
    "内置扬声器",
    "音量",
    "BFO 微调",
    "天线自动调谐",
    "长波频率",
    "屏幕亮度",
    "屏幕旋转",
    "编码器",
    "语言",
    "时间 CAL",
    "烧录模式 (BOOT)",
    "返回",
    "USB: NTP + WWW",
    "USB: 收音机 (音频)",
    "USB: 时间 (NMEA)"
};

/* Dedicated PCSK-225 tab items (checkboxes + quick views) in Flash .rodata */
static const char *const PL_ECZAS_TAB_LABELS[ATS_ECZAS_TAB_COUNT] = {
    "Serwer HTTP + Wi-Fi",
    "Odszumianie (USB/PCM)",
    "Tryb USB",
    "Głośnik wewnętrzny",
    "Widok Zegara Atomowego",
    "Strojenie Anteny 225 kHz",
    "Powrót do Menu"
};

static const char *const EN_ECZAS_TAB_LABELS[ATS_ECZAS_TAB_COUNT] = {
    "HTTP server + Wi-Fi",
    "Denoise (USB/PCM)",
    "USB mode",
    "Internal speaker",
    "Atomic clock view",
    "Antenna tuning 225 kHz",
    "Back to menu"
};

static const char *const ZH_ECZAS_TAB_LABELS[ATS_ECZAS_TAB_COUNT] = {
    "HTTP 服务器 + Wi-Fi",
    "降噪 (USB/PCM)",
    "USB 模式",
    "内置扬声器",
    "原子钟视图",
    "天线调谐 225 kHz",
    "返回菜单"
};

static const char *const PL_CAL_LABELS[ATS_CAL_COUNT] = {
    "Lokator",
    "Szerokość",
    "Długość",
    "Opóźnienie analog.",
    "Opóźnienie propag.",
    "Propagacja AUTO",
    "Powrót do Menu"
};

static const char *const EN_CAL_LABELS[ATS_CAL_COUNT] = {
    "Locator",
    "Latitude",
    "Longitude",
    "Analog delay",
    "Prop. delay",
    "Prop. AUTO",
    "Back to menu"
};

static const char *const ZH_CAL_LABELS[ATS_CAL_COUNT] = {
    "LOC",
    "LAT",
    "LON",
    "ANALOG",
    "PROP",
    "AUTO",
    "返回菜单"
};

/* Radio mode labels (indexed by ats_radio_mode_t) */
static const char *const PL_MODE_LABELS[ATS_MODE_COUNT] = { "PCSK-225", "Jedynka AM", "Fale Długie" };
static const char *const EN_MODE_LABELS[ATS_MODE_COUNT] = { "PCSK-225", "Jedynka AM", "Longwave" };
static const char *const ZH_MODE_LABELS[ATS_MODE_COUNT] = { "PCSK-225", "波兰一台", "长波" };

/* USB mode labels (indexed by eczas_usb_mode_t; PL = usb_mode_label_pl()) */
static const char *const EN_USB_MODE_LABELS[USB_MODE_COUNT] = { "Monitor", "NTP Clock", "Custom" };
static const char *const ZH_USB_MODE_LABELS[USB_MODE_COUNT] = { "监控", "NTP 时钟", "自定义" };

/* Language tokens / own names (indexed by ats_lang_t) */
static const char *const LANG_TOKENS[ATS_LANG_COUNT] = { "pl", "en", "zh" };
static const char *const LANG_NAMES[ATS_LANG_COUNT] = { "Polski", "English", "中文" };

/* ===================== Rotary Encoder State Machine ===================== */

void ats_encoder_init(ats_encoder_t *enc, bool a_high, bool b_high, bool btn_pressed)
{
    if (enc == NULL) {
        return;
    }
    memset(enc, 0, sizeof(*enc));
    enc->prev_ab = (uint8_t)((a_high ? 2u : 0u) | (b_high ? 1u : 0u));
    enc->btn_raw_prev = btn_pressed;
    enc->btn_stable = btn_pressed;
}

int8_t ats_encoder_update_quad(ats_encoder_t *enc, bool a_high, bool b_high)
{
    if (enc == NULL) {
        return 0;
    }
    uint8_t cur = (uint8_t)((a_high ? 2u : 0u) | (b_high ? 1u : 0u));
    uint8_t idx = (uint8_t)((enc->prev_ab << 2) | cur);
    enc->prev_ab = cur;
    int8_t step = QUAD_LUT[idx];
    int8_t thresh = enc->half_step ? 2 : 4;
    if (step == 0) {
        if (cur == 3u) {
            enc->accum = 0;
        }
        return 0;
    }
    enc->accum = (int8_t)(enc->accum + step);
    if (enc->accum >= thresh) {
        enc->accum = 0;
        return 1;
    }
    if (enc->accum <= -thresh) {
        enc->accum = 0;
        return -1;
    }
    /* Rest-state (AB=11) resync prevents partial contact bounce from drifting detent phase */
    if (cur == 3u) {
        enc->accum = 0;
    }
    return 0;
}

ats_btn_event_t ats_encoder_update_btn(ats_encoder_t *enc, bool btn_pressed, uint32_t now_ms)
{
    if (enc == NULL) {
        return ATS_BTN_NONE;
    }
    if (btn_pressed != enc->btn_raw_prev) {
        enc->btn_raw_prev = btn_pressed;
        enc->btn_debounce_ms = now_ms;
    }
    if ((uint32_t)(now_ms - enc->btn_debounce_ms) >= ATS_ENC_DEBOUNCE_MS) {
        if (btn_pressed != enc->btn_stable) {
            enc->btn_stable = btn_pressed;
            if (btn_pressed) {
                enc->btn_press_start_ms = now_ms;
                enc->long_fired = false;
            } else if (!enc->long_fired) {
                return ATS_BTN_SHORT;
            }
        }
    }
    if (enc->btn_stable && !enc->long_fired &&
        (uint32_t)(now_ms - enc->btn_press_start_ms) >= ATS_ENC_LONG_PRESS_MS) {
        enc->long_fired = true;
        return ATS_BTN_LONG;
    }
    return ATS_BTN_NONE;
}

/* ===================== UI State Machine ===================== */

static void clamp_scroll(uint8_t cursor, uint8_t *scroll, uint8_t visible, uint8_t total)
{
    if (cursor < *scroll) {
        *scroll = cursor;
    } else if (cursor >= (uint8_t)(*scroll + visible)) {
        *scroll = (uint8_t)(cursor - visible + 1u);
    }
    uint8_t max_sc = (total > visible) ? (uint8_t)(total - visible) : 0u;
    if (*scroll > max_sc) {
        *scroll = max_sc;
    }
}

static void cal_refresh_auto(ats_ui_state_t *ui);

void ats_ui_init(ats_ui_state_t *ui)
{
    if (ui == NULL) {
        return;
    }
    memset(ui, 0, sizeof(*ui));
    ui->mode = ATS_MODE_JEDYNKA_AM;
    ui->view = ATS_VIEW_CLOCK;
    ui->prev_view = ATS_VIEW_CLOCK;
    ui->lw_freq_khz = SI4732_ECZAS_AM_KHZ;
    ui->bfo_hz = SI4732_ECZAS_BFO_DEFAULT;
    ui->volume = 45u;
    /* The speaker amplifier disturbs 225 kHz reception: off until the user opts in */
    ui->speaker_on = false;
    ui->backlight_pct = 80u;
    ui->rotate_180 = false;
    /* All optional toggles strictly OFF (WYŁ) by default at boot */
    ui->wifi_on = false;
    ui->dnr_on = false;
    ui->usb_audio_on = false;
    ui->usb_mode = (uint8_t)USB_MODE_DEFAULT;
    ui->usb_custom_mask = (uint8_t)USB_CUST_DEFAULT;
    ui->dirty_radio = true;
    ui->dirty_backlight = true;
    ui->dirty_rotation = true;
    ui->lang = (uint8_t)ATS_LANG_PL;
    ui->pending_actions = (uint16_t)(ATS_ACT_RADIO_APPLY | ATS_ACT_BACKLIGHT_APPLY | ATS_ACT_ROTATION_APPLY);
    ui->cal_lat_deg = ATS_SITE_DEFAULT_LAT;
    ui->cal_lon_deg = ATS_SITE_DEFAULT_LON;
    ui->cal_analog_us = 0;
    ui->cal_prop_us = 0;
    ui->cal_prop_auto = true;
    cal_refresh_auto(ui);
}

static int clamp_int(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int step_volume(int v, int8_t delta)
{
    return clamp_int(v + (int)delta * 2, 0, (int)SI4732_VOL_MAX);
}

static int step_bfo(int b, int8_t delta, int min_hz, int max_hz)
{
    return clamp_int(b + (int)delta * ATS_BFO_UI_STEP_HZ, min_hz, max_hz);
}

static int step_lw_freq(int f, int8_t delta)
{
    return clamp_int(f + (int)delta, 153, 279);
}

static int step_backlight(int bl, int8_t delta)
{
    return clamp_int(bl + (int)delta * 10, 10, 100);
}

/* Live screens (Clock / Radio / Antenna) still apply rotation immediately. */
static uint32_t adjust_volume(ats_ui_state_t *ui, int8_t delta)
{
    ui->volume = (uint8_t)step_volume((int)ui->volume, delta);
    ui->dirty_radio = true;
    return (uint32_t)ATS_ACT_RADIO_APPLY;
}

static uint32_t adjust_bfo(ats_ui_state_t *ui, int8_t delta, int16_t min_hz, int16_t max_hz)
{
    ui->bfo_hz = (int16_t)step_bfo((int)ui->bfo_hz, delta, (int)min_hz, (int)max_hz);
    ui->dirty_radio = true;
    return (uint32_t)ATS_ACT_RADIO_APPLY;
}

static uint32_t adjust_lw_freq(ats_ui_state_t *ui, int8_t delta)
{
    ui->lw_freq_khz = (uint16_t)step_lw_freq((int)ui->lw_freq_khz, delta);
    ui->dirty_radio = true;
    return (uint32_t)ATS_ACT_RADIO_APPLY;
}

/* ---- MENU PROJEKTU rows (Własny checkboxes only while Tryb USB = Własny) ---- */

static bool menu_custom_rows(const ats_ui_state_t *ui)
{
    return usb_mode_sanitize((int)ui->usb_mode) == USB_MODE_CUSTOM;
}

uint8_t ats_menu_row_count(const ats_ui_state_t *ui)
{
    return (ui != NULL && menu_custom_rows(ui)) ? (uint8_t)ATS_MENU_ROWS_CUSTOM : (uint8_t)ATS_MENU_ROWS_BASE;
}

ats_menu_item_t ats_menu_row_item(const ats_ui_state_t *ui, uint8_t row)
{
    uint8_t n = ats_menu_row_count(ui);
    if (row >= n) {
        row = (uint8_t)(n - 1u);
    }
    if (n == ATS_MENU_ROWS_BASE || row <= (uint8_t)ATS_MENU_USB_MODE) {
        return (ats_menu_item_t)row;
    }
    if (row <= (uint8_t)ATS_MENU_USB_MODE + 3u) {
        return (ats_menu_item_t)((uint8_t)ATS_MENU_USB_NTP + (row - (uint8_t)ATS_MENU_USB_MODE - 1u));
    }
    return (ats_menu_item_t)(row - 3u);
}

uint8_t ats_menu_item_row(const ats_ui_state_t *ui, ats_menu_item_t item)
{
    bool custom = (ui != NULL && menu_custom_rows(ui));
    if ((int)item < 0 || item >= ATS_MENU_COUNT) {
        return 0u;
    }
    if (item >= ATS_MENU_USB_NTP) {
        return custom ? (uint8_t)((uint8_t)ATS_MENU_USB_MODE + 1u + (uint8_t)(item - ATS_MENU_USB_NTP))
                      : (uint8_t)ATS_MENU_USB_MODE;
    }
    if (custom && item > ATS_MENU_USB_MODE) {
        return (uint8_t)((uint8_t)item + 3u);
    }
    return (uint8_t)item;
}

uint8_t ats_menu_usb_cust_bit(ats_menu_item_t item)
{
    switch (item) {
        case ATS_MENU_USB_NTP:   return (uint8_t)USB_CUST_NTP;
        case ATS_MENU_USB_AUDIO: return (uint8_t)USB_CUST_AUDIO;
        case ATS_MENU_USB_NMEA:  return (uint8_t)USB_CUST_NMEA;
        default:                 return 0u;
    }
}

static void menu_clamp_scroll(ats_ui_state_t *ui)
{
    clamp_scroll(ats_menu_item_row(ui, (ats_menu_item_t)ui->menu_cursor), &ui->menu_scroll,
                 ATS_MENU_VISIBLE_ROWS, ats_menu_row_count(ui));
}

/* ---- Uniform two-click editing (draft in ui->edit_val) ---- */

static bool menu_item_editable(ats_menu_item_t item)
{
    switch (item) {
        case ATS_MENU_USB_NTP:
        case ATS_MENU_USB_AUDIO:
        case ATS_MENU_USB_NMEA:
        case ATS_MENU_MODE:
        case ATS_MENU_WIFI:
        case ATS_MENU_DNR:
        case ATS_MENU_USB_MODE:
        case ATS_MENU_SPEAKER:
        case ATS_MENU_VOLUME:
        case ATS_MENU_BFO:
        case ATS_MENU_LW_FREQ:
        case ATS_MENU_BACKLIGHT:
        case ATS_MENU_ROTATION:
        case ATS_MENU_ENCODER:
        case ATS_MENU_LANG:
            return true;
        default:
            return false;
    }
}

/* Zakładka PCSK-225 settings share the MENU PROJEKTU editors (ATS_MENU_COUNT = none). */
static ats_menu_item_t eczas_edit_item(ats_eczas_tab_item_t item)
{
    switch (item) {
        case ATS_ECZAS_HTTP_WIFI: return ATS_MENU_WIFI;
        case ATS_ECZAS_DNR:       return ATS_MENU_DNR;
        case ATS_ECZAS_USB_MODE:  return ATS_MENU_USB_MODE;
        case ATS_ECZAS_SPEAKER:   return ATS_MENU_SPEAKER;
        default:                  return ATS_MENU_COUNT;
    }
}

static int16_t edit_committed_value(const ats_ui_state_t *ui, ats_menu_item_t item)
{
    switch (item) {
        case ATS_MENU_MODE:      return (int16_t)ui->mode;
        case ATS_MENU_WIFI:      return ui->wifi_on ? 1 : 0;
        case ATS_MENU_DNR:       return ui->dnr_on ? 1 : 0;
        case ATS_MENU_USB_MODE:  return (int16_t)usb_mode_sanitize((int)ui->usb_mode);
        case ATS_MENU_SPEAKER:   return ui->speaker_on ? 1 : 0;
        case ATS_MENU_VOLUME:    return (int16_t)ui->volume;
        case ATS_MENU_BFO:       return ui->bfo_hz;
        case ATS_MENU_LW_FREQ:   return (int16_t)ui->lw_freq_khz;
        case ATS_MENU_BACKLIGHT: return (int16_t)ui->backlight_pct;
        case ATS_MENU_ROTATION:  return ui->rotate_180 ? 1 : 0;
        case ATS_MENU_ENCODER:   return ui->enc_half_step ? 1 : 0;
        case ATS_MENU_LANG:      return (int16_t)ats_lang_sanitize((int)ui->lang);
        case ATS_MENU_USB_NTP:
        case ATS_MENU_USB_AUDIO:
        case ATS_MENU_USB_NMEA:
            return (usb_custom_sanitize((int)ui->usb_custom_mask) & ats_menu_usb_cust_bit(item)) != 0u ? 1 : 0;
        default:                 return 0;
    }
}

/* Next draft value: lists wrap around, numbers clamp at min/max. */
static int16_t edit_step_value(ats_menu_item_t item, int16_t val, int8_t delta)
{
    int dir = (delta > 0) ? 1 : -1;
    switch (item) {
        case ATS_MENU_MODE:
            return (int16_t)(((int)val + dir + ATS_MODE_COUNT) % ATS_MODE_COUNT);
        case ATS_MENU_LANG:
            return (int16_t)(((int)ats_lang_sanitize((int)val) + dir + ATS_LANG_COUNT) % ATS_LANG_COUNT);
        case ATS_MENU_WIFI:
        case ATS_MENU_DNR:
        case ATS_MENU_SPEAKER:
        case ATS_MENU_ROTATION:
        case ATS_MENU_ENCODER:
        case ATS_MENU_USB_NTP:
        case ATS_MENU_USB_AUDIO:
        case ATS_MENU_USB_NMEA:
            return (val != 0) ? 0 : 1;
        case ATS_MENU_USB_MODE:
            return (int16_t)usb_mode_next(usb_mode_sanitize((int)val), dir);
        case ATS_MENU_VOLUME:
            return (int16_t)step_volume((int)val, delta);
        case ATS_MENU_BFO:
            return (int16_t)step_bfo((int)val, delta, ATS_BFO_UI_MIN_HZ, ATS_BFO_UI_MAX_HZ);
        case ATS_MENU_LW_FREQ:
            return (int16_t)step_lw_freq((int)val, delta);
        case ATS_MENU_BACKLIGHT:
            return (int16_t)step_backlight((int)val, delta);
        default:
            return val;
    }
}

/* 2nd click: apply the draft only if it differs from the committed value. */
static uint32_t edit_commit(ats_ui_state_t *ui, ats_menu_item_t item)
{
    int16_t v = ui->edit_val;
    if (v == edit_committed_value(ui, item)) {
        return (uint32_t)ATS_ACT_NONE;
    }
    switch (item) {
        case ATS_MENU_MODE:
            ui->mode = (ats_radio_mode_t)clamp_int((int)v, 0, ATS_MODE_COUNT - 1);
            /* H2: Default speaker OFF when entering PCSK-225 mode to keep RF quiet */
            if (ui->mode == ATS_MODE_ECZAS_SSB) {
                ui->speaker_on = false;
            }
            ui->dirty_radio = true;
            return (uint32_t)(ATS_ACT_RADIO_APPLY | ATS_ACT_MODE_CHANGED);
        case ATS_MENU_WIFI:
            ui->wifi_on = (v != 0);
            return (uint32_t)ATS_ACT_WIFI_TOGGLE;
        case ATS_MENU_DNR:
            ui->dnr_on = (v != 0);
            return (uint32_t)ATS_ACT_DNR_TOGGLE;
        case ATS_MENU_USB_MODE:
            /* Applied by the board: NVS + esp_restart -> new USB PID */
            ui->usb_mode = (uint8_t)usb_mode_sanitize((int)v);
            return (uint32_t)ATS_ACT_USB_MODE_APPLY;
        case ATS_MENU_SPEAKER:
            ui->speaker_on = (v != 0);
            ui->dirty_radio = true;
            return (uint32_t)(ATS_ACT_RADIO_APPLY | ATS_ACT_SPEAKER_TOGGLE);
        case ATS_MENU_VOLUME:
            ui->volume = (uint8_t)step_volume((int)v, 0);
            ui->dirty_radio = true;
            return (uint32_t)ATS_ACT_RADIO_APPLY;
        case ATS_MENU_BFO:
            ui->bfo_hz = (int16_t)step_bfo((int)v, 0, ATS_BFO_UI_MIN_HZ, ATS_BFO_UI_MAX_HZ);
            ui->dirty_radio = true;
            return (uint32_t)ATS_ACT_RADIO_APPLY;
        case ATS_MENU_LW_FREQ:
            ui->lw_freq_khz = (uint16_t)step_lw_freq((int)v, 0);
            ui->dirty_radio = true;
            return (uint32_t)ATS_ACT_RADIO_APPLY;
        case ATS_MENU_BACKLIGHT:
            ui->backlight_pct = (uint8_t)step_backlight((int)v, 0);
            ui->dirty_backlight = true;
            return (uint32_t)ATS_ACT_BACKLIGHT_APPLY;
        case ATS_MENU_ROTATION:
            ui->rotate_180 = (v != 0);
            ui->dirty_rotation = true;
            return (uint32_t)ATS_ACT_ROTATION_APPLY;
        case ATS_MENU_ENCODER:
            ui->enc_half_step = (v != 0);
            return (uint32_t)ATS_ACT_ENCODER_APPLY;
        case ATS_MENU_LANG:
            ui->lang = (uint8_t)ats_lang_sanitize((int)v);
            return (uint32_t)ATS_ACT_LANG_APPLY;
        case ATS_MENU_USB_NTP:
        case ATS_MENU_USB_AUDIO:
        case ATS_MENU_USB_NMEA: {
            /* Never empty, never 5 IN endpoints (usb_custom_set drops the NTP/NMEA partner) */
            uint8_t cur = usb_custom_sanitize((int)ui->usb_custom_mask);
            uint8_t next = usb_custom_set((int)cur, ats_menu_usb_cust_bit(item), v != 0);
            if (next == cur) {
                return (uint32_t)ATS_ACT_NONE;
            }
            /* Applied by the board: NVS custom_mask + esp_restart -> new composite */
            ui->usb_custom_mask = next;
            return (uint32_t)ATS_ACT_USB_MODE_APPLY;
        }
        default:
            return (uint32_t)ATS_ACT_NONE;
    }
}

/* 1st click starts editing (no action), 2nd click commits and leaves edit mode. */
static uint32_t edit_click(ats_ui_state_t *ui, ats_menu_item_t item, bool *editing)
{
    if (!*editing) {
        *editing = true;
        ui->edit_val = edit_committed_value(ui, item);
        return (uint32_t)ATS_ACT_NONE;
    }
    *editing = false;
    return edit_commit(ui, item);
}

static void cal_clamp_scroll(ats_ui_state_t *ui)
{
    clamp_scroll(ui->cal_cursor, &ui->cal_scroll, ATS_CAL_VISIBLE_ROWS, ATS_CAL_COUNT);
}

static void cal_refresh_auto(ats_ui_state_t *ui)
{
    ats_site_cal_t s;

    /* The UI does not carry the ground-wave fields. Leaving them
     * uninitialized made the auto delay clamp to the 200000 us limit. */
    memset(&s, 0, sizeof s);
    s.ground_unc_ns = -1;
    s.lat_deg = ui->cal_lat_deg;
    s.lon_deg = ui->cal_lon_deg;
    s.analog_delay_us = ui->cal_analog_us;
    s.prop_delay_us = ui->cal_prop_us;
    s.prop_auto = ui->cal_prop_auto;
    ats_site_apply_auto(&s);
    ui->cal_lat_deg = s.lat_deg;
    ui->cal_lon_deg = s.lon_deg;
    ui->cal_analog_us = s.analog_delay_us;
    ui->cal_prop_us = s.prop_delay_us;
    ui->cal_prop_auto = s.prop_auto;
}

static void cal_mark_dirty(ats_ui_state_t *ui)
{
    ui->dirty_cal = true;
}

static void cal_edit_sync(ats_ui_state_t *ui, const eczas_cal_edit_t *ed)
{
    memcpy(ui->cal_edit_text, ed->text, sizeof ui->cal_edit_text);
    ui->cal_edit_len = ed->len;
    ui->cal_edit_cursor = ed->cursor;
    ui->cal_edit_kind = (uint8_t)ed->kind;
}

static void cal_edit_load(const ats_ui_state_t *ui, eczas_cal_edit_t *ed)
{
    memset(ed, 0, sizeof(*ed));
    ed->kind = (eczas_cal_edit_kind_t)ui->cal_edit_kind;
    memcpy(ed->text, ui->cal_edit_text, sizeof ed->text);
    ed->len = ui->cal_edit_len;
    ed->cursor = ui->cal_edit_cursor;
}

static uint32_t cal_begin_edit(ats_ui_state_t *ui)
{
    eczas_cal_edit_t ed;
    char initial[16];
    eczas_cal_edit_kind_t kind;

    initial[0] = 0;
    switch ((ats_cal_item_t)ui->cal_cursor) {
        case ATS_CAL_LOCATOR:
            kind = ECZAS_CAL_EDIT_LOCATOR;
            (void)eczas_cal_format_locator(ui->cal_lat_deg, ui->cal_lon_deg, initial, sizeof initial);
            break;
        case ATS_CAL_LAT:
            kind = ECZAS_CAL_EDIT_LAT;
            (void)eczas_cal_format_lat_edit(ui->cal_lat_deg, initial, sizeof initial);
            break;
        case ATS_CAL_LON:
            kind = ECZAS_CAL_EDIT_LON;
            (void)eczas_cal_format_lon_edit(ui->cal_lon_deg, initial, sizeof initial);
            break;
        case ATS_CAL_ANALOG:
            kind = ECZAS_CAL_EDIT_DELAY;
            (void)eczas_cal_format_delay_edit(ui->cal_analog_us, initial, sizeof initial);
            break;
        case ATS_CAL_PROP:
            kind = ECZAS_CAL_EDIT_DELAY;
            (void)eczas_cal_format_delay_edit(ui->cal_prop_us, initial, sizeof initial);
            break;
        default:
            return (uint32_t)ATS_ACT_NONE;
    }
    eczas_cal_edit_begin(&ed, kind, initial);
    cal_edit_sync(ui, &ed);
    ui->cal_editing = true;
    return (uint32_t)ATS_ACT_NONE;
}

static uint32_t cal_commit_edit(ats_ui_state_t *ui)
{
    eczas_cal_edit_t ed;
    double lat = ui->cal_lat_deg;
    double lon = ui->cal_lon_deg;
    int64_t delay = 0;

    cal_edit_load(ui, &ed);
    ui->cal_editing = false;
    switch ((ats_cal_item_t)ui->cal_cursor) {
        case ATS_CAL_LOCATOR:
            if (eczas_cal_edit_commit_locator(&ed, &lat, &lon) != 0) {
                return (uint32_t)ATS_ACT_NONE;
            }
            ui->cal_lat_deg = lat;
            ui->cal_lon_deg = lon;
            break;
        case ATS_CAL_LAT:
            if (eczas_cal_edit_commit_deg(&ed, 1, &lat) != 0) {
                return (uint32_t)ATS_ACT_NONE;
            }
            ui->cal_lat_deg = lat;
            break;
        case ATS_CAL_LON:
            if (eczas_cal_edit_commit_deg(&ed, 0, &lon) != 0) {
                return (uint32_t)ATS_ACT_NONE;
            }
            ui->cal_lon_deg = lon;
            break;
        case ATS_CAL_ANALOG:
            if (eczas_cal_edit_commit_delay(&ed, &delay) != 0) {
                return (uint32_t)ATS_ACT_NONE;
            }
            ui->cal_analog_us = (int32_t)delay;
            break;
        case ATS_CAL_PROP:
            if (eczas_cal_edit_commit_delay(&ed, &delay) != 0) {
                return (uint32_t)ATS_ACT_NONE;
            }
            ui->cal_prop_us = (int32_t)delay;
            ui->cal_prop_auto = false;
            break;
        default:
            return (uint32_t)ATS_ACT_NONE;
    }
    cal_refresh_auto(ui);
    cal_mark_dirty(ui);
    return (uint32_t)ATS_ACT_CAL_APPLY;
}

static uint32_t handle_cal_click(ats_ui_state_t *ui)
{
    if (ui->cal_editing) {
        eczas_cal_edit_t ed;
        int done;

        cal_edit_load(ui, &ed);
        done = eczas_cal_edit_confirm(&ed);
        cal_edit_sync(ui, &ed);
        if (done == 1) {
            return cal_commit_edit(ui);
        }
        return (uint32_t)ATS_ACT_NONE;
    }
    switch ((ats_cal_item_t)ui->cal_cursor) {
        case ATS_CAL_AUTO:
            ui->cal_prop_auto = !ui->cal_prop_auto;
            cal_refresh_auto(ui);
            cal_mark_dirty(ui);
            return (uint32_t)ATS_ACT_CAL_APPLY;
        case ATS_CAL_BACK:
            ui->view = ATS_VIEW_MENU;
            return (uint32_t)ATS_ACT_NONE;
        default:
            return cal_begin_edit(ui);
    }
}

void ats_ui_cal_from_site(ats_ui_state_t *ui, double lat_deg, double lon_deg,
                          int32_t analog_us, int32_t prop_us, bool prop_auto)
{
    if (ui == NULL) {
        return;
    }
    ui->cal_lat_deg = lat_deg;
    ui->cal_lon_deg = lon_deg;
    ui->cal_analog_us = analog_us;
    ui->cal_prop_us = prop_us;
    ui->cal_prop_auto = prop_auto;
    cal_refresh_auto(ui);
}

uint32_t ats_ui_on_rotate(ats_ui_state_t *ui, int8_t delta)
{
    uint32_t act = (uint32_t)ATS_ACT_NONE;
    if (ui == NULL || delta == 0) {
        return act;
    }

    if (ui->view == ATS_VIEW_CAL && ui->cal_editing) {
        eczas_cal_edit_t ed;
        cal_edit_load(ui, &ed);
        eczas_cal_edit_rotate(&ed, (delta > 0) ? 1 : -1);
        cal_edit_sync(ui, &ed);
    } else if (ui->view == ATS_VIEW_CAL) {
        int next = (int)ui->cal_cursor + (delta > 0 ? 1 : -1);
        if (next < 0) next = 0;
        if (next >= ATS_CAL_COUNT) next = ATS_CAL_COUNT - 1;
        ui->cal_cursor = (uint8_t)next;
        cal_clamp_scroll(ui);
    } else if (ui->view == ATS_VIEW_ECZAS_TAB && ui->eczas_editing) {
        ats_menu_item_t item = eczas_edit_item((ats_eczas_tab_item_t)ui->eczas_cursor);
        ui->edit_val = edit_step_value(item, ui->edit_val, delta);
    } else if (ui->view == ATS_VIEW_ECZAS_TAB) {
        int next = (int)ui->eczas_cursor + (delta > 0 ? 1 : -1);
        if (next < 0) next = 0;
        if (next >= ATS_ECZAS_TAB_COUNT) next = ATS_ECZAS_TAB_COUNT - 1;
        ui->eczas_cursor = (uint8_t)next;
        clamp_scroll(ui->eczas_cursor, &ui->eczas_scroll, ATS_ECZAS_VISIBLE_ROWS, ATS_ECZAS_TAB_COUNT);
    } else if (ui->view == ATS_VIEW_MENU && ui->menu_editing) {
        ui->edit_val = edit_step_value((ats_menu_item_t)ui->menu_cursor, ui->edit_val, delta);
    } else if (ui->view == ATS_VIEW_MENU) {
        int rows = (int)ats_menu_row_count(ui);
        int next = (int)ats_menu_item_row(ui, (ats_menu_item_t)ui->menu_cursor) + (delta > 0 ? 1 : -1);
        if (next < 0) next = 0;
        if (next >= rows) next = rows - 1;
        ui->menu_cursor = (uint8_t)ats_menu_row_item(ui, (uint8_t)next);
        menu_clamp_scroll(ui);
    } else if (ui->view == ATS_VIEW_ANTENNA) {
        act = (ui->mode == ATS_MODE_LW_TUNE)
                  ? adjust_lw_freq(ui, delta)
                  : adjust_bfo(ui, delta, ATS_BFO_ANT_MIN_HZ, ATS_BFO_ANT_MAX_HZ);
    } else {
        /* Screens 1 (Clock) & 2 (Jedynka AM): rotate adjusts volume directly */
        act = adjust_volume(ui, delta);
    }

    ui->pending_actions = (uint16_t)(ui->pending_actions | (act & ATS_ACT_ALL_MASK));
    return act;
}

static uint32_t handle_eczas_tab_click(ats_ui_state_t *ui)
{
    ats_eczas_tab_item_t item = (ats_eczas_tab_item_t)ui->eczas_cursor;
    ats_menu_item_t edit_item = eczas_edit_item(item);
    if (edit_item != ATS_MENU_COUNT) {
        return edit_click(ui, edit_item, &ui->eczas_editing);
    }
    ui->eczas_editing = false;
    switch (item) {
        case ATS_ECZAS_OPEN_CLOCK:
            ui->view = ATS_VIEW_CLOCK;
            ui->prev_view = ATS_VIEW_CLOCK;
            return (uint32_t)ATS_ACT_NONE;
        case ATS_ECZAS_OPEN_ANTENNA:
            ui->view = ATS_VIEW_ANTENNA;
            ui->prev_view = ATS_VIEW_ANTENNA;
            return (uint32_t)ATS_ACT_NONE;
        case ATS_ECZAS_BACK:
        default:
            ui->view = ATS_VIEW_MENU;
            return (uint32_t)ATS_ACT_NONE;
    }
}

static uint32_t handle_menu_click(ats_ui_state_t *ui)
{
    ats_menu_item_t item = (ats_menu_item_t)ui->menu_cursor;
    if (menu_item_editable(item)) {
        return edit_click(ui, item, &ui->menu_editing);
    }
    ui->menu_editing = false;
    switch (item) {
        case ATS_MENU_ECZAS_TAB:
            ui->view = ATS_VIEW_ECZAS_TAB;
            ui->eczas_editing = false;
            clamp_scroll(ui->eczas_cursor, &ui->eczas_scroll, ATS_ECZAS_VISIBLE_ROWS, ATS_ECZAS_TAB_COUNT);
            return (uint32_t)ATS_ACT_NONE;
        case ATS_MENU_CAL:
            ui->view = ATS_VIEW_CAL;
            ui->cal_editing = false;
            cal_clamp_scroll(ui);
            return (uint32_t)ATS_ACT_NONE;
        case ATS_MENU_ANT_TUNE:
            /* Click: AUTO -> start scan; running scan -> cancel; manual ANTCAP -> back to AUTO */
            if (!ui->ant_tune_busy && ui->antcap != 0u) {
                ui->antcap = 0u;
                ui->dirty_radio = true;
                return (uint32_t)ATS_ACT_RADIO_APPLY;
            }
            return (uint32_t)ATS_ACT_ANT_TUNE;
        case ATS_MENU_BOOTLOADER:
            return (uint32_t)ATS_ACT_BOOTLOADER;
        case ATS_MENU_BACK:
        default:
            ui->view = (ui->prev_view < ATS_VIEW_LIVE_COUNT) ? ui->prev_view : ATS_VIEW_CLOCK;
            return (uint32_t)ATS_ACT_NONE;
    }
}

uint32_t ats_ui_on_button(ats_ui_state_t *ui, ats_btn_event_t ev)
{
    uint32_t act = (uint32_t)ATS_ACT_NONE;
    if (ui == NULL || ev == ATS_BTN_NONE) {
        return act;
    }

    if (ui->view == ATS_VIEW_CAL) {
        if (ev == ATS_BTN_LONG) {
            if (ui->cal_editing) {
                ui->cal_editing = false;
            } else {
                ui->view = ATS_VIEW_MENU;
            }
            return act;
        }
        act = handle_cal_click(ui);
        ui->pending_actions = (uint16_t)(ui->pending_actions | (act & ATS_ACT_ALL_MASK));
        return act;
    }

    if (ui->view == ATS_VIEW_ECZAS_TAB) {
        if (ev == ATS_BTN_LONG) {
            /* Long press: cancel a running edit (stay), otherwise back to the menu */
            if (ui->eczas_editing) {
                ui->eczas_editing = false;
            } else {
                ui->view = ATS_VIEW_MENU;
            }
            return act;
        }
        act = handle_eczas_tab_click(ui);
        ui->pending_actions = (uint16_t)(ui->pending_actions | (act & ATS_ACT_ALL_MASK));
        return act;
    }

    if (ui->view == ATS_VIEW_MENU) {
        if (ev == ATS_BTN_LONG) {
            if (ui->menu_editing) {
                ui->menu_editing = false;
            } else {
                ui->view = (ui->prev_view < ATS_VIEW_LIVE_COUNT) ? ui->prev_view : ATS_VIEW_CLOCK;
            }
            return act;
        }
        act = handle_menu_click(ui);
        ui->pending_actions = (uint16_t)(ui->pending_actions | (act & ATS_ACT_ALL_MASK));
        return act;
    }

    /* Live screens 1..3: Short click cycles live screens; Long press opens MENU PROJEKTU */
    if (ev == ATS_BTN_SHORT) {
        ui->view = (ats_screen_view_t)(((int)ui->view + 1) % ATS_VIEW_LIVE_COUNT);
        ui->prev_view = ui->view;
    } else if (ev == ATS_BTN_LONG) {
        ui->prev_view = ui->view;
        ui->view = ATS_VIEW_MENU;
        ui->menu_editing = false;
        ui->eczas_editing = false;
        ui->cal_editing = false;
        menu_clamp_scroll(ui);
    }
    return act;
}

uint32_t ats_ui_take_actions(ats_ui_state_t *ui)
{
    if (ui == NULL) {
        return (uint32_t)ATS_ACT_NONE;
    }
    uint32_t acts = (uint32_t)ui->pending_actions;
    ui->pending_actions = (uint16_t)ATS_ACT_NONE;
    return acts;
}

/* ===================== NVS Preferences Serialization ===================== */

_Static_assert(offsetof(ats_mini_prefs_t, crc32) == 20u, "ats_mini_prefs_t crc32 offset");
_Static_assert(sizeof(ats_mini_prefs_t) == 24u, "ats_mini_prefs_t size");
_Static_assert(offsetof(ats_mini_prefs_v2_t, crc32) == 16u, "ats_mini_prefs_v2_t crc32 offset");
_Static_assert(sizeof(ats_mini_prefs_v2_t) == 20u, "ats_mini_prefs_v2_t size");
_Static_assert(offsetof(ats_mini_prefs_t, lang) == 18u, "v4 lang uses the v3 reserved low byte");
_Static_assert(((unsigned)ATS_ACT_LANG_APPLY & ~ATS_ACT_ALL_MASK) == 0u, "actions fit pending_actions");
_Static_assert(((unsigned)ATS_ACT_CAL_APPLY & ~ATS_ACT_ALL_MASK) == 0u, "cal action fits pending_actions");

static uint16_t clamp_lw_freq(uint16_t f)
{
    if (f < 153u) return 153u;
    if (f > 279u) return 279u;
    return f;
}

static int16_t clamp_bfo_hz(int16_t b)
{
    if (b < ATS_BFO_UI_MIN_HZ) return (int16_t)ATS_BFO_UI_MIN_HZ;
    if (b > ATS_BFO_UI_MAX_HZ) return (int16_t)ATS_BFO_UI_MAX_HZ;
    return b;
}

static uint8_t clamp_backlight_pct(uint8_t bl)
{
    if (bl < 10u) return 10u;
    if (bl > 100u) return 100u;
    return bl;
}

void ats_prefs_from_ui(const ats_ui_state_t *ui, ats_mini_prefs_t *out)
{
    if (ui == NULL || out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->magic = ATS_PREFS_MAGIC;
    out->version = ATS_PREFS_VERSION;
    out->mode = ((unsigned)ui->mode < (unsigned)ATS_MODE_COUNT)
                    ? (uint8_t)ui->mode
                    : (uint8_t)ATS_MODE_JEDYNKA_AM;
    out->lw_freq_khz = clamp_lw_freq(ui->lw_freq_khz);
    out->bfo_hz = clamp_bfo_hz(ui->bfo_hz);
    out->volume = (ui->volume > SI4732_VOL_MAX) ? (uint8_t)SI4732_VOL_MAX : ui->volume;
    out->speaker_on = ui->speaker_on ? 1u : 0u;
    out->backlight_pct = clamp_backlight_pct(ui->backlight_pct);
    out->rotate_180 = ui->rotate_180 ? 1u : 0u;
    out->enc_half_step = ui->enc_half_step ? 1u : 0u;
    out->antcap = (ui->antcap > SI4732_ANTCAP_MAX) ? (uint16_t)SI4732_ANTCAP_MAX : ui->antcap;
    out->lang = (uint8_t)ats_lang_sanitize((int)ui->lang);
    out->crc32 = si4732_crc32((const uint8_t *)out, offsetof(ats_mini_prefs_t, crc32));
}

bool ats_prefs_apply_to_ui(const ats_mini_prefs_t *prefs, ats_ui_state_t *ui)
{
    if (prefs == NULL || ui == NULL) {
        return false;
    }
    if (prefs->magic != ATS_PREFS_MAGIC || prefs->version != ATS_PREFS_VERSION) {
        return false;
    }
    uint32_t calc = si4732_crc32((const uint8_t *)prefs, offsetof(ats_mini_prefs_t, crc32));
    if (calc != prefs->crc32) {
        return false;
    }
    ui->mode = (prefs->mode < (uint8_t)ATS_MODE_COUNT)
                   ? (ats_radio_mode_t)prefs->mode
                   : ATS_MODE_JEDYNKA_AM;
    ui->lw_freq_khz = clamp_lw_freq(prefs->lw_freq_khz);
    ui->bfo_hz = clamp_bfo_hz(prefs->bfo_hz);
    ui->volume = (prefs->volume > SI4732_VOL_MAX) ? (uint8_t)SI4732_VOL_MAX : prefs->volume;
    ui->speaker_on = (prefs->speaker_on != 0u);
    ui->backlight_pct = clamp_backlight_pct(prefs->backlight_pct);
    ui->rotate_180 = (prefs->rotate_180 != 0u);
    ui->enc_half_step = (prefs->enc_half_step != 0u);
    ui->antcap = (prefs->antcap > SI4732_ANTCAP_MAX) ? (uint16_t)SI4732_ANTCAP_MAX : prefs->antcap;
    ui->lang = (uint8_t)ats_lang_sanitize((int)prefs->lang);
    /* Intentionally NEVER touches ui->wifi_on, ui->dnr_on, or ui->usb_audio_on */
    ui->dirty_radio = true;
    ui->dirty_backlight = true;
    ui->dirty_rotation = true;
    return true;
}

bool ats_prefs_load_blob(const void *blob, size_t len, ats_ui_state_t *ui)
{
    if (blob == NULL || ui == NULL) {
        return false;
    }
    if (len == sizeof(ats_mini_prefs_t)) {
        ats_mini_prefs_t p;
        memcpy(&p, blob, sizeof(p));
        if (p.magic == ATS_PREFS_MAGIC && p.version == ATS_PREFS_VERSION_V3) {
            /* v3 blob (same layout, no language yet): verify its own CRC, migrate with lang = PL */
            if (p.crc32 != si4732_crc32((const uint8_t *)&p, offsetof(ats_mini_prefs_t, crc32))) {
                return false;
            }
            p.version = ATS_PREFS_VERSION;
            p.lang = (uint8_t)ATS_LANG_PL;
            p.reserved = 0u;
            p.crc32 = si4732_crc32((const uint8_t *)&p, offsetof(ats_mini_prefs_t, crc32));
        }
        return ats_prefs_apply_to_ui(&p, ui);
    }
    if (len != sizeof(ats_mini_prefs_v2_t)) {
        return false;
    }
    /* Legacy v2 blob: verify its own CRC, then migrate with antcap = AUTO */
    ats_mini_prefs_v2_t v2;
    memcpy(&v2, blob, sizeof(v2));
    if (v2.magic != ATS_PREFS_MAGIC || v2.version != ATS_PREFS_VERSION_V2 ||
        v2.crc32 != si4732_crc32((const uint8_t *)&v2, offsetof(ats_mini_prefs_v2_t, crc32))) {
        return false;
    }
    ats_mini_prefs_t p;
    memset(&p, 0, sizeof(p));
    p.magic = ATS_PREFS_MAGIC;
    p.version = ATS_PREFS_VERSION;
    p.lw_freq_khz = v2.lw_freq_khz;
    p.bfo_hz = v2.bfo_hz;
    p.mode = v2.mode;
    p.volume = v2.volume;
    p.speaker_on = v2.speaker_on;
    p.backlight_pct = v2.backlight_pct;
    p.rotate_180 = v2.rotate_180;
    p.enc_half_step = v2.enc_half_step;
    p.antcap = SI4732_ANTCAP_AUTO;
    p.lang = (uint8_t)ATS_LANG_PL;
    p.crc32 = si4732_crc32((const uint8_t *)&p, offsetof(ats_mini_prefs_t, crc32));
    return ats_prefs_apply_to_ui(&p, ui);
}

/* ===================== ANTCAP auto-tune planner ===================== */

static uint16_t ant_sweep_points(uint16_t lo, uint16_t hi, uint16_t step)
{
    if (step == 0u || hi <= lo) {
        return 1u;
    }
    uint32_t span = (uint32_t)hi - lo;
    return (uint16_t)(span / step + 1u + ((span % step) != 0u ? 1u : 0u)); /* always ends on hi */
}

static void ant_start_sweep(ats_ant_tune_t *t, uint8_t phase, uint32_t lo, uint32_t hi, uint16_t step)
{
    if (lo < 1u) lo = 1u;
    if (hi > SI4732_ANTCAP_MAX) hi = SI4732_ANTCAP_MAX;
    if (lo > SI4732_ANTCAP_MAX) lo = SI4732_ANTCAP_MAX;
    if (hi < lo) hi = lo;
    t->phase = phase;
    t->lo = (uint16_t)lo;
    t->hi = (uint16_t)hi;
    t->step = (step == 0u) ? 1u : step;
    t->cap = t->lo;
}

/* Higher averaged RSSI wins; SNR breaks RSSI ties. */
static bool ant_better(uint16_t r1, uint16_t s1, uint16_t r2, uint16_t s2)
{
    return (r1 > r2) || (r1 == r2 && s1 > s2);
}

void ats_ant_tune_begin(ats_ant_tune_t *t, bool ssb)
{
    if (t == NULL) {
        return;
    }
    memset(t, 0, sizeof(*t));
    uint16_t coarse = ssb ? ATS_ANT_SSB_COARSE_STEP : ATS_ANT_AM_COARSE_STEP;
    t->fine_span = ssb ? ATS_ANT_SSB_FINE_SPAN : ATS_ANT_AM_FINE_SPAN;
    t->fine_step = ssb ? ATS_ANT_SSB_FINE_STEP : ATS_ANT_AM_FINE_STEP;
    ant_start_sweep(t, ATS_ANT_PH_COARSE, 1u, SI4732_ANTCAP_MAX, coarse);
    t->total_pts = (uint16_t)(ant_sweep_points(1u, SI4732_ANTCAP_MAX, coarse) +
                              ant_sweep_points(0u, (uint16_t)(2u * t->fine_span), t->fine_step) +
                              2u * ATS_ANT_VERIFY_ROUNDS);
}

void ats_ant_tune_begin_sweep(ats_ant_tune_t *t, uint16_t lo, uint16_t hi, uint16_t step)
{
    if (t == NULL) {
        return;
    }
    memset(t, 0, sizeof(*t));
    t->sweep_only = true;
    ant_start_sweep(t, ATS_ANT_PH_COARSE, lo, hi, step);
    t->total_pts = ant_sweep_points(t->lo, t->hi, t->step);
}

static void ant_decide(ats_ant_tune_t *t)
{
    /* Manual ANTCAP must clearly beat AUTO: +1 dB RSSI, or same RSSI with +2 dB SNR */
    const uint32_t n = ATS_ANT_SAMPLES * ATS_ANT_VERIFY_ROUNDS;
    uint32_t r_need = (uint32_t)t->v_auto_rssi_sum + ATS_ANT_HYST_RSSI_DB * n;
    uint32_t s_need = (uint32_t)t->v_auto_snr_sum + ATS_ANT_HYST_SNR_DB * n;
    bool manual = ((uint32_t)t->v_best_rssi_sum >= r_need) ||
                  (t->v_best_rssi_sum >= t->v_auto_rssi_sum && (uint32_t)t->v_best_snr_sum >= s_need);
    t->result_cap = manual ? t->best_cap : (uint16_t)SI4732_ANTCAP_AUTO;
    t->phase = ATS_ANT_PH_DONE;
}

bool ats_ant_tune_feed(ats_ant_tune_t *t, uint16_t rssi_sum, uint16_t snr_sum)
{
    if (t == NULL) {
        return false;
    }
    if (t->phase == ATS_ANT_PH_IDLE || t->phase == ATS_ANT_PH_DONE) {
        return t->phase == ATS_ANT_PH_DONE;
    }
    t->done_pts++;
    if (t->phase == ATS_ANT_PH_VERIFY) {
        if ((t->verify_idx & 1u) == 0u) {
            t->v_auto_rssi_sum = (uint16_t)(t->v_auto_rssi_sum + rssi_sum);
            t->v_auto_snr_sum = (uint16_t)(t->v_auto_snr_sum + snr_sum);
        } else {
            t->v_best_rssi_sum = (uint16_t)(t->v_best_rssi_sum + rssi_sum);
            t->v_best_snr_sum = (uint16_t)(t->v_best_snr_sum + snr_sum);
        }
        t->verify_idx++;
        if (t->verify_idx >= 2u * ATS_ANT_VERIFY_ROUNDS) {
            ant_decide(t);
            return true;
        }
        t->cap = ((t->verify_idx & 1u) == 0u) ? (uint16_t)SI4732_ANTCAP_AUTO : t->best_cap;
        return false;
    }
    if (t->best_cap == 0u || ant_better(rssi_sum, snr_sum, t->best_rssi_sum, t->best_snr_sum)) {
        t->best_cap = t->cap;
        t->best_rssi_sum = rssi_sum;
        t->best_snr_sum = snr_sum;
    }
    if (t->cap < t->hi) {
        uint32_t next = (uint32_t)t->cap + t->step;
        t->cap = (next > t->hi) ? t->hi : (uint16_t)next;
        return false;
    }
    if (t->sweep_only) {
        t->result_cap = t->best_cap;
        t->phase = ATS_ANT_PH_DONE;
        return true;
    }
    if (t->phase == ATS_ANT_PH_COARSE) {
        uint16_t planned = ant_sweep_points(0u, (uint16_t)(2u * t->fine_span), t->fine_step);
        uint32_t c = t->best_cap;
        ant_start_sweep(t, ATS_ANT_PH_FINE, c > t->fine_span ? c - t->fine_span : 1u,
                        c + t->fine_span, t->fine_step);
        /* A fine window clipped at 1 or 6143 has fewer points than planned */
        t->total_pts = (uint16_t)(t->total_pts - planned + ant_sweep_points(t->lo, t->hi, t->step));
        return false;
    }
    t->phase = ATS_ANT_PH_VERIFY;
    t->verify_idx = 0u;
    t->cap = SI4732_ANTCAP_AUTO;
    return false;
}

uint8_t ats_ant_tune_progress_pct(const ats_ant_tune_t *t)
{
    if (t == NULL || t->total_pts == 0u) {
        return 0u;
    }
    if (t->phase == ATS_ANT_PH_DONE) {
        return 100u;
    }
    uint32_t pct = ((uint32_t)t->done_pts * 100u) / t->total_pts;
    return (uint8_t)(pct > 99u ? 99u : pct);
}

/* ===================== Helpers, Weekday & Telemetry ===================== */

uint16_t ats_ui_effective_freq_khz(const ats_ui_state_t *ui)
{
    if (ui == NULL) {
        return SI4732_ECZAS_AM_KHZ;
    }
    if (ui->mode == ATS_MODE_ECZAS_SSB) {
        return SI4732_ECZAS_SSB_KHZ;
    }
    if (ui->mode == ATS_MODE_JEDYNKA_AM) {
        return SI4732_ECZAS_AM_KHZ;
    }
    return ui->lw_freq_khz;
}

uint16_t ats_ui_tuned_freq_khz(const ats_ui_state_t *ui, bool ssb_active)
{
    if (ui != NULL && ui->mode == ATS_MODE_ECZAS_SSB && !ssb_active) {
        return SI4732_ECZAS_AM_KHZ;
    }
    return ats_ui_effective_freq_khz(ui);
}

const char *ats_mode_name(ats_radio_mode_t mode)
{
    switch (mode) {
        case ATS_MODE_ECZAS_SSB:  return "eczas";
        case ATS_MODE_JEDYNKA_AM: return "am";
        case ATS_MODE_LW_TUNE:    return "lw";
        default:                  return "am";
    }
}

ats_lang_t ats_lang_sanitize(int lang)
{
    return (lang >= 0 && lang < (int)ATS_LANG_COUNT) ? (ats_lang_t)lang : ATS_LANG_PL;
}

const char *ats_lang_token(ats_lang_t lang)
{
    return LANG_TOKENS[ats_lang_sanitize((int)lang)];
}

const char *ats_lang_name(ats_lang_t lang)
{
    return LANG_NAMES[ats_lang_sanitize((int)lang)];
}

static bool word_ieq(const char *a, size_t alen, const char *b)
{
    size_t i = 0u;
    for (; i < alen && b[i] != '\0'; ++i) {
        char ca = a[i];
        if (ca >= 'a' && ca <= 'z') {
            ca = (char)(ca - 'a' + 'A');
        }
        if (ca != b[i]) {
            return false;
        }
    }
    return i == alen && b[i] == '\0';
}

bool ats_lang_parse(const char *text, ats_lang_t *out)
{
    static const struct {
        const char *word;
        ats_lang_t lang;
    } words[] = {
        { "PL", ATS_LANG_PL }, { "POL", ATS_LANG_PL }, { "POLSKI", ATS_LANG_PL }, { "POLISH", ATS_LANG_PL },
        { "0", ATS_LANG_PL },
        { "EN", ATS_LANG_EN }, { "ENG", ATS_LANG_EN }, { "ENGLISH", ATS_LANG_EN }, { "1", ATS_LANG_EN },
        { "ZH", ATS_LANG_ZH }, { "CN", ATS_LANG_ZH }, { "ZH-CN", ATS_LANG_ZH }, { "ZH_CN", ATS_LANG_ZH },
        { "CHINESE", ATS_LANG_ZH }, { "中文", ATS_LANG_ZH }, { "2", ATS_LANG_ZH },
    };
    if (text == NULL) {
        return false;
    }
    while (*text == ' ' || *text == '\t') {
        ++text;
    }
    size_t n = 0u;
    while (text[n] != '\0' && text[n] != ' ' && text[n] != '\t' && text[n] != '\r' && text[n] != '\n') {
        ++n;
    }
    const char *rest = text + n;
    while (*rest == ' ' || *rest == '\t' || *rest == '\r' || *rest == '\n') {
        ++rest;
    }
    if (n == 0u || *rest != '\0') {
        return false;
    }
    for (size_t i = 0u; i < sizeof(words) / sizeof(words[0]); ++i) {
        if (word_ieq(text, n, words[i].word)) {
            if (out != NULL) {
                *out = words[i].lang;
            }
            return true;
        }
    }
    return false;
}

const char *ats_mode_label(ats_radio_mode_t mode, ats_lang_t lang)
{
    const char *const *tbl = (lang == ATS_LANG_EN) ? EN_MODE_LABELS :
                             (lang == ATS_LANG_ZH) ? ZH_MODE_LABELS : PL_MODE_LABELS;
    return ((unsigned)mode < (unsigned)ATS_MODE_COUNT) ? tbl[mode] : tbl[ATS_MODE_JEDYNKA_AM];
}

const char *ats_mode_label_pl(ats_radio_mode_t mode)
{
    return ats_mode_label(mode, ATS_LANG_PL);
}

const char *ats_usb_mode_label(int usb_mode, ats_lang_t lang)
{
    eczas_usb_mode_t m = usb_mode_sanitize(usb_mode);
    if (lang == ATS_LANG_EN) {
        return EN_USB_MODE_LABELS[m];
    }
    if (lang == ATS_LANG_ZH) {
        return ZH_USB_MODE_LABELS[m];
    }
    return usb_mode_label_pl(m);
}

const char *ats_view_name(ats_screen_view_t view)
{
    switch (view) {
        case ATS_VIEW_CLOCK:     return "clock";
        case ATS_VIEW_RADIO:     return "radio";
        case ATS_VIEW_ANTENNA:   return "antenna";
        case ATS_VIEW_MENU:      return "menu";
        case ATS_VIEW_ECZAS_TAB: return "eczas";
        case ATS_VIEW_CAL:       return "cal";
        default:                 return "clock";
    }
}

const char *ats_menu_item_label(ats_menu_item_t item, ats_lang_t lang)
{
    if ((int)item < 0 || item >= ATS_MENU_COUNT) {
        return "";
    }
    return (lang == ATS_LANG_EN) ? EN_MENU_LABELS[item] :
           (lang == ATS_LANG_ZH) ? ZH_MENU_LABELS[item] : PL_MENU_LABELS[item];
}

const char *ats_menu_item_label_pl(ats_menu_item_t item)
{
    return ats_menu_item_label(item, ATS_LANG_PL);
}

const char *ats_eczas_tab_label(ats_eczas_tab_item_t item, ats_lang_t lang)
{
    if ((int)item < 0 || item >= ATS_ECZAS_TAB_COUNT) {
        return "";
    }
    return (lang == ATS_LANG_EN) ? EN_ECZAS_TAB_LABELS[item] :
           (lang == ATS_LANG_ZH) ? ZH_ECZAS_TAB_LABELS[item] : PL_ECZAS_TAB_LABELS[item];
}

const char *ats_eczas_tab_label_pl(ats_eczas_tab_item_t item)
{
    return ats_eczas_tab_label(item, ATS_LANG_PL);
}

const char *ats_cal_item_label(ats_cal_item_t item, ats_lang_t lang)
{
    if ((int)item < 0 || item >= ATS_CAL_COUNT) {
        return "";
    }
    return (lang == ATS_LANG_EN) ? EN_CAL_LABELS[item] :
           (lang == ATS_LANG_ZH) ? ZH_CAL_LABELS[item] : PL_CAL_LABELS[item];
}

uint8_t ats_weekday_from_ymd(uint16_t year, uint8_t month, uint8_t day)
{
    static const uint8_t t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (month < 1u || month > 12u || day < 1u || day > 31u) {
        return 0u;
    }
    int y = (int)year;
    if (month < 3u) {
        y -= 1;
    }
    int w = (y + y / 4 - y / 100 + y / 400 + (int)t[month - 1u] + (int)day) % 7;
    if (w < 0) {
        w += 7;
    }
    return (uint8_t)w;
}

const char *ats_weekday_name(uint16_t year, uint8_t month, uint8_t day, ats_lang_t lang)
{
    uint8_t w = ats_weekday_from_ymd(year, month, day);
    return (lang == ATS_LANG_EN) ? EN_WEEKDAYS[w] :
           (lang == ATS_LANG_ZH) ? ZH_WEEKDAYS[w] : PL_WEEKDAYS[w];
}

const char *ats_polish_weekday(uint16_t year, uint8_t month, uint8_t day)
{
    return ats_weekday_name(year, month, day, ATS_LANG_PL);
}

uint8_t ats_battery_mv_to_pct(uint16_t vbat_mv)
{
    static const uint16_t mv_tbl[6]  = {3200u, 3550u, 3720u, 3860u, 4020u, 4180u};
    static const uint8_t  pct_tbl[6] = {   0u,   15u,   40u,   65u,   85u,  100u};
    if (vbat_mv <= mv_tbl[0]) {
        return 0u;
    }
    if (vbat_mv >= mv_tbl[5]) {
        return 100u;
    }
    for (int i = 0; i < 5; ++i) {
        if (vbat_mv <= mv_tbl[i + 1]) {
            uint32_t span_mv = (uint32_t)(mv_tbl[i + 1] - mv_tbl[i]);
            uint32_t span_pct = (uint32_t)(pct_tbl[i + 1] - pct_tbl[i]);
            uint32_t delta = (uint32_t)(vbat_mv - mv_tbl[i]);
            return (uint8_t)(pct_tbl[i] + (delta * span_pct) / span_mv);
        }
    }
    return 100u;
}

void ats_audio_decim_init(ats_audio_decim_t *st)
{
    if (st == NULL) return;
    memset(st, 0, sizeof(*st));
    st->dnr_env = 512;
}

int16_t ats_audio_process_8k_sample(ats_audio_decim_t *st, int16_t raw_adc, bool dnr_on)
{
    if (st == NULL) return 0;
    int32_t avg = (int32_t)raw_adc;
    st->dc_q8 += ((avg << 8) - st->dc_q8) >> 6;
    int32_t ac = (avg - (st->dc_q8 >> 8)) * 12;
    if (dnr_on) {
        int32_t mag = ac < 0 ? -ac : ac;
        int32_t lim = st->dnr_env * 3;
        if (lim < 1200) lim = 1200;
        if (mag > lim) ac = (ac > 0) ? lim : -lim;
        st->dnr_env += (mag - st->dnr_env) >> 5;
    }
    if (ac > 32767) ac = 32767;
    if (ac < -32768) ac = -32768;
    return (int16_t)ac;
}

bool ats_audio_decim_push(ats_audio_decim_t *st, int16_t raw_adc, bool dnr_on, int16_t *pcm_out)
{
    if (st == NULL || pcm_out == NULL) return false;
    st->acc += (int32_t)raw_adc;
    if (++st->count < 5u) return false;
    int32_t avg = st->acc / 5;
    st->acc = 0;
    st->count = 0u;
    *pcm_out = ats_audio_process_8k_sample(st, (int16_t)avg, dnr_on);
    return true;
}

size_t ats_format_telemetry_line(char *out,
                                 size_t out_cap,
                                 const ats_ui_state_t *ui,
                                 const ats_ui_telemetry_t *tel)
{
    if (out == NULL || out_cap == 0u || ui == NULL || tel == NULL) {
        return 0u;
    }
    int n = snprintf(
        out, out_cap,
        "ATS mode=%s freq=%u bfo=%d rssi=%u snr=%u antcap=%u antcap_rd=%u vol=%u spk=%d bl=%u rot=%u "
        "vbat=%u pct=%u usb=%d adc=%u si4732=%d patch=%d ssb_on=%d am_patch=%d am_on=%d "
        "patch_crc=%08lX am_patch_crc=%08lX patch_bytes=%lu am_patch_bytes=%lu wifi_pause=%d "
        "wifi=%d dnr=%d aud=%d view=%s panel=%s sync_win=%d sync_rem=%u usb_mode=%s usb_cust=%u lang=%s",
        ats_mode_name(ui->mode),
        (unsigned)ats_ui_tuned_freq_khz(ui, tel->ssb_active),
        (int)ui->bfo_hz,
        (unsigned)tel->rssi_dbuv,
        (unsigned)tel->snr_db,
        (unsigned)ui->antcap,
        (unsigned)tel->antcap_read,
        (unsigned)ui->volume,
        ui->speaker_on ? 1 : 0,
        (unsigned)ui->backlight_pct,
        ui->rotate_180 ? 180u : 0u,
        (unsigned)tel->vbat_mv,
        (unsigned)ats_battery_mv_to_pct(tel->vbat_mv),
        tel->usb_power ? 1 : 0,
        (unsigned)tel->adc_rms_pct,
        tel->si4732_ok ? 1 : 0,
        tel->patch_loaded ? 1 : 0,
        tel->ssb_active ? 1 : 0,
        tel->am_patch_loaded ? 1 : 0,
        tel->am_patch_active ? 1 : 0,
        (unsigned long)tel->patch_crc,
        (unsigned long)tel->am_patch_crc,
        (unsigned long)tel->patch_bytes,
        (unsigned long)tel->am_patch_bytes,
        tel->wifi_paused_adc ? 1 : 0,
        ui->wifi_on ? 1 : 0,
        ui->dnr_on ? 1 : 0,
        ui->usb_audio_on ? 1 : 0,
        ats_view_name(ui->view),
        tel->panel_name[0] ? tel->panel_name : "NONE",
        tel->wifi_sync_window ? 1 : 0,
        (unsigned)tel->wifi_sync_rem_s,
        usb_mode_token((eczas_usb_mode_t)ui->usb_mode),
        (unsigned)usb_custom_sanitize((int)ui->usb_custom_mask),
        ats_lang_token((ats_lang_t)ui->lang)
    );
    if (n < 0) {
        out[0] = '\0';
        return 0u;
    }
    return (size_t)n < out_cap ? (size_t)n : (out_cap - 1u);
}

void ats_sync_sched_init(ats_sync_sched_t *s)
{
    if (s != NULL) {
        memset(s, 0, sizeof(*s));
    }
}

static bool sync_mono_before(uint32_t a, uint32_t b)
{
    return (int32_t)(a - b) < 0;
}

static uint32_t sync_secs_to_hour(const ats_sync_input_t *in)
{
    uint32_t m = in->minute > 59u ? 59u : in->minute;
    uint32_t sec = in->second > 59u ? 59u : in->second;
    return (60u - m) * 60u - sec;
}

static ats_sync_event_t sync_leave(ats_sync_sched_t *s, uint32_t mono_s, ats_sync_event_t ev)
{
    /* A fix at e.g. 14:58:20 must not reopen the same 14:57 slot. */
    s->slot_done_until_s = s->by_clock ? s->slot_end_mono_s : mono_s;
    s->active = false;
    s->rem_s = 0u;
    s->run_since_mono_s = mono_s;
    return ev;
}

void ats_sync_sched_abort(ats_sync_sched_t *s, uint32_t mono_s)
{
    if (s == NULL) {
        return;
    }
    if (s->active) {
        (void)sync_leave(s, mono_s, ATS_SYNC_EV_NONE);
    }
    s->run_since_mono_s = mono_s;
}

ats_sync_event_t ats_sync_sched_step(ats_sync_sched_t *s, const ats_sync_input_t *in)
{
    if (s == NULL || in == NULL) {
        return ATS_SYNC_EV_NONE;
    }
    if (!in->wifi_user_on) {
        bool was_active = s->active;
        s->active = false;
        s->rem_s = 0u;
        s->prev_user_on = false;
        return was_active ? ATS_SYNC_EV_CANCEL : ATS_SYNC_EV_NONE;
    }

    bool in_slot = in->has_time && in->minute >= ATS_SYNC_WIN_START_MIN && in->minute <= 59u;
    if (!s->prev_user_on) {
        s->prev_user_on = true;
        s->run_since_mono_s = in->mono_s;
        /* Wi-Fi switched on inside the slot right after a verified fix: keep Wi-Fi, wait for next hour. */
        s->slot_done_until_s = (in_slot && in->fix_age_s < ATS_SYNC_FRESH_FIX_S)
                                   ? in->mono_s + sync_secs_to_hour(in) : in->mono_s;
    }

    if (s->active) {
        if (in->fix_seq != 0u && in->fix_seq != s->seq_at_start) {
            return sync_leave(s, in->mono_s, ATS_SYNC_EV_EXIT_FIX);
        }
        uint32_t elapsed = in->mono_s - s->start_mono_s;
        uint32_t rem = elapsed >= s->budget_s ? 0u : (uint32_t)s->budget_s - elapsed;
        if (s->by_clock && in->has_time) {
            uint32_t to_hour = in_slot ? sync_secs_to_hour(in) : 0u;
            if (to_hour < rem) {
                rem = to_hour;
            }
        }
        s->rem_s = (uint16_t)rem;
        if (rem == 0u) {
            return sync_leave(s, in->mono_s, ATS_SYNC_EV_EXIT_TIMEOUT);
        }
        return ATS_SYNC_EV_NONE;
    }

    uint32_t budget;
    if (in_slot && !sync_mono_before(in->mono_s, s->slot_done_until_s)) {
        uint32_t to_hour = sync_secs_to_hour(in);
        if (to_hour < ATS_SYNC_MIN_ENTRY_S) {
            s->slot_done_until_s = in->mono_s + to_hour;
            return ATS_SYNC_EV_NONE;
        }
        budget = to_hour > ATS_SYNC_WIN_DUR_S ? ATS_SYNC_WIN_DUR_S : to_hour;
        s->by_clock = true;
        s->slot_end_mono_s = in->mono_s + to_hour;
    } else if (!in->has_time && (in->mono_s - s->run_since_mono_s) >= ATS_SYNC_UNSYNCED_RUN_S) {
        budget = ATS_SYNC_WIN_DUR_S;
        s->by_clock = false;
        s->slot_end_mono_s = in->mono_s + budget;
    } else {
        return ATS_SYNC_EV_NONE;
    }
    s->active = true;
    s->budget_s = (uint16_t)budget;
    s->rem_s = (uint16_t)budget;
    s->start_mono_s = in->mono_s;
    s->seq_at_start = in->fix_seq;
    return ATS_SYNC_EV_ENTER;
}

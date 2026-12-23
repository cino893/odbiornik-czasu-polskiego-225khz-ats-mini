#ifndef ECZAS_ATS_MINI_UI_H
#define ECZAS_ATS_MINI_UI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ATS_LCD_W                320
#define ATS_LCD_H                170
#define ATS_ENC_LONG_PRESS_MS    650u
#define ATS_ENC_DEBOUNCE_MS      25u
#define ATS_BFO_UI_MIN_HZ        (-200)
#define ATS_BFO_UI_MAX_HZ        200
#define ATS_BFO_ANT_MIN_HZ       (-100)
#define ATS_BFO_ANT_MAX_HZ       100
#define ATS_BFO_UI_STEP_HZ       5
#define ATS_MENU_VISIBLE_ROWS    5
#define ATS_ECZAS_VISIBLE_ROWS   4
#define ATS_CAL_VISIBLE_ROWS     5

typedef enum {
    ATS_MODE_ECZAS_SSB = 0,  /* 224 kHz USB + BFO -> PCSK-225 atomic time */
    ATS_MODE_JEDYNKA_AM = 1, /* 225 kHz AM -> Polskie Radio Jedynka (no patch needed) */
    ATS_MODE_LW_TUNE = 2,    /* 153..279 kHz manual Longwave AM tuner */
    ATS_MODE_COUNT = 3
} ats_radio_mode_t;

/* LCD + menu language (NVS prefs v4 "lang", CLI LANG PL|EN|ZH, telemetry lang=). */
typedef enum {
    ATS_LANG_PL = 0,         /* Polski (default, also for v2/v3 prefs) */
    ATS_LANG_EN = 1,         /* English */
    ATS_LANG_ZH = 2,         /* 中文 (简体) */
    ATS_LANG_COUNT = 3
} ats_lang_t;

typedef enum {
    ATS_VIEW_CLOCK = 0,      /* Ekran 1: Zegar Atomowy (domyślny) */
    ATS_VIEW_RADIO = 1,      /* Ekran 2: PR Jedynka 225 kHz AM + streaming */
    ATS_VIEW_ANTENNA = 2,    /* Ekran 3: Strojenie Anteny + diagnostyka IO11 */
    ATS_VIEW_MENU = 3,       /* Ekran 4: Menu Projektu */
    ATS_VIEW_ECZAS_TAB = 4,  /* Zakładka PCSK-225: podgląd + checkboxy HTTP/DNR/Głośnik + Tryb USB */
    ATS_VIEW_CAL = 5,        /* Kalibracja czasu: locator / lat / lon / delays */
    ATS_VIEW_LIVE_COUNT = 3,
    ATS_VIEW_COUNT = 6
} ats_screen_view_t;

/* Settings (Tryb pracy .. Język, except Auto-strojenie ant.) are edited with
 * click -> rotate -> click; actions/navigation items run on a single click.
 * The enum is the item id (menu_cursor); the on-screen row order comes from
 * ats_menu_row_item(): the three ATS_MENU_USB_* Własny checkboxes are rows
 * only while Tryb USB is Własny, directly below Tryb USB. */
typedef enum {
    ATS_MENU_ECZAS_TAB = 0,  /* Zakładka PCSK-225 -> */
    ATS_MENU_MODE = 1,       /* Tryb pracy */
    ATS_MENU_WIFI = 2,       /* Serwer HTTP + Wi-Fi (WYŁ / WŁ) */
    ATS_MENU_DNR = 3,        /* Filtr szumów USB (WYŁ / WŁ) */
    ATS_MENU_USB_MODE = 4,   /* Tryb USB: Monitor / Zegar NTP (USB-NCM 192.168.7.1) */
    ATS_MENU_SPEAKER = 5,    /* Głośnik wewnętrzny (WYŁ / WŁ) */
    ATS_MENU_VOLUME = 6,     /* Głośność (0..63) */
    ATS_MENU_BFO = 7,        /* Strojenie BFO (-200..+200 Hz, krok 5 Hz) */
    ATS_MENU_ANT_TUNE = 8,   /* Auto-strojenie anteny (skan ANTCAP SI4732 / powrót do AUTO) */
    ATS_MENU_LW_FREQ = 9,    /* Częstotliwość LW (153..279 kHz) */
    ATS_MENU_BACKLIGHT = 10, /* Jasność ekranu (10..100%) */
    ATS_MENU_ROTATION = 11,  /* Obrót ekranu (0° / 180°) */
    ATS_MENU_ENCODER = 12,   /* Enkoder (Pełny / Półkrok) */
    ATS_MENU_LANG = 13,      /* Język / Language / 语言 (Polski / English / 中文) */
    ATS_MENU_CAL = 14,       /* Kalibracja czasu -> dedicated digit-editor view */
    ATS_MENU_BOOTLOADER = 15,/* Tryb wgrywania (BOOT): ROM USB download mode */
    ATS_MENU_BACK = 16,      /* Powrót */
    ATS_MENU_USB_NTP = 17,   /* Własny only: [✓] USB: NTP + WWW (USB-NCM 192.168.7.1) */
    ATS_MENU_USB_AUDIO = 18, /* Własny only: [✓] USB: Radio (Audio UAC1 16 kHz) */
    ATS_MENU_USB_NMEA = 19,  /* Własny only: [ ] USB: Czas (NMEA COM) */
    ATS_MENU_COUNT = 20
} ats_menu_item_t;

/* Rows of MENU PROJEKTU without / with the Własny checkboxes. */
#define ATS_MENU_ROWS_BASE       17u
#define ATS_MENU_ROWS_CUSTOM     20u

typedef enum {
    ATS_CAL_LOCATOR = 0,     /* Maidenhead locator JO92AA */
    ATS_CAL_LAT = 1,         /* +52.2418N */
    ATS_CAL_LON = 2,         /* +021.0456E */
    ATS_CAL_ANALOG = 3,      /* analog delay, 6 digits µs */
    ATS_CAL_PROP = 4,        /* propagation delay, 6 digits µs */
    ATS_CAL_AUTO = 5,        /* prop delay AUTO from lat/lon */
    ATS_CAL_BACK = 6,        /* back to MENU PROJEKTU */
    ATS_CAL_COUNT = 7
} ats_cal_item_t;

typedef enum {
    ATS_ECZAS_HTTP_WIFI = 0,     /* [ ] Serwer HTTP + Wi-Fi (edycja: klik, obrót, klik) */
    ATS_ECZAS_DNR = 1,           /* [ ] Wycinanie szumów (DNR) (edycja) */
    ATS_ECZAS_USB_MODE = 2,      /* • Tryb USB (edycja) */
    ATS_ECZAS_SPEAKER = 3,       /* [x] Głośnik wewnętrzny (edycja) */
    ATS_ECZAS_OPEN_CLOCK = 4,    /* -> Widok Zegara Atomowego */
    ATS_ECZAS_OPEN_ANTENNA = 5,  /* -> Strojenie Anteny 225 kHz */
    ATS_ECZAS_BACK = 6,          /* <- Powrót do Menu */
    ATS_ECZAS_TAB_COUNT = 7
} ats_eczas_tab_item_t;

typedef enum {
    ATS_WIFI_OFF = 0,
    ATS_WIFI_AP = 1,
    ATS_WIFI_CONNECTING = 2,
    ATS_WIFI_CONNECTED = 3
} ats_wifi_state_t;

typedef enum {
    ATS_BTN_NONE = 0,
    ATS_BTN_SHORT = 1,
    ATS_BTN_LONG = 2
} ats_btn_event_t;

/* Action flags emitted by UI interactions so hardware tasks apply real subsystems. */
typedef enum {
    ATS_ACT_NONE             = 0u,
    ATS_ACT_RADIO_APPLY      = (1u << 0),
    ATS_ACT_BACKLIGHT_APPLY  = (1u << 1),
    ATS_ACT_WIFI_TOGGLE      = (1u << 2),
    ATS_ACT_DNR_TOGGLE       = (1u << 3),
    ATS_ACT_USB_MODE_APPLY   = (1u << 4),
    ATS_ACT_MODE_CHANGED     = (1u << 5),
    ATS_ACT_SPEAKER_TOGGLE   = (1u << 6),
    ATS_ACT_ROTATION_APPLY   = (1u << 7),
    ATS_ACT_ENCODER_APPLY    = (1u << 8),
    ATS_ACT_BOOTLOADER       = (1u << 9),
    ATS_ACT_ANT_TUNE         = (1u << 10), /* start (or cancel a running) ANTCAP scan */
    ATS_ACT_LANG_APPLY       = (1u << 11), /* LCD language changed: redraw + save NVS prefs */
    ATS_ACT_CAL_APPLY        = (1u << 12)  /* site calibration committed: NVS + apply delays */
} ats_ui_action_t;

/* Every ats_ui_action_t bit fits the 16-bit ats_ui_state_t.pending_actions. */
#define ATS_ACT_ALL_MASK         0x1FFFu

/* Full-screen reboot notice while the board persists a new USB mode or enters
 * the ROM USB download bootloader. */
typedef enum {
    ATS_USB_REBOOT_NONE = 0,
    ATS_USB_REBOOT_MODE = 1,
    ATS_USB_REBOOT_BOOTLOADER = 2
} ats_usb_reboot_t;

typedef struct {
    uint8_t prev_ab;
    int8_t accum;
    bool half_step;          /* false=full-step (±4), true=half-step (±2) */
    bool btn_raw_prev;
    bool btn_stable;
    uint32_t btn_debounce_ms;
    uint32_t btn_press_start_ms;
    bool long_fired;
} ats_encoder_t;

typedef struct {
    ats_radio_mode_t mode;
    ats_screen_view_t view;
    ats_screen_view_t prev_view;
    uint8_t menu_cursor;
    uint8_t menu_scroll;
    uint8_t eczas_cursor;
    uint8_t eczas_scroll;
    /* Uniform two-click editing of every setting (MENU PROJEKTU + Zakładka PCSK-225):
     * 1st click copies the committed value into edit_val, rotation changes only the
     * draft (nothing is applied to the hardware), the 2nd click commits a changed
     * value and emits its ATS_ACT_*, a long press cancels and keeps the old value. */
    bool menu_editing;
    bool eczas_editing;
    uint8_t usb_mode;        /* active eczas_usb_mode_t (NVS key "usb_mode", not in ats_mini_prefs_t) */
    uint8_t usb_custom_mask; /* Własny USB_CUST_* mask (NVS key "custom_mask", default NTP + Radio) */
    int16_t edit_val;        /* draft value of the item being edited (shown, not applied) */
    uint16_t lw_freq_khz;    /* 153..279 kHz when mode == ATS_MODE_LW_TUNE */
    int16_t bfo_hz;          /* -200..+200 Hz in UI, default -11 Hz */
    uint8_t volume;          /* 0..63, default 45 */
    bool speaker_on;         /* internal speaker amp (IO10); default false (it disturbs 225 kHz), opt-in in the menu */
    uint8_t backlight_pct;   /* 10..100%, default 80 */
    bool rotate_180;         /* false = 0°, true = 180° LCD rotation */
    bool enc_half_step;      /* false = full-step (±4), true = half-step (±2) */
    bool wifi_on;            /* opt-in Wi-Fi + HTTP/WebRadio/NTP; default false */
    bool dnr_on;             /* opt-in DSP DNR (USB/PCM); default false */
    bool usb_audio_on;       /* opt-in Web Serial AUD stream (Monitor mode); default false */
    uint16_t antcap;         /* SI4732 ANTCAP: 0 = AUTO (default), 1..6143 manual (NVS) */
    bool ant_tune_busy;      /* ANTCAP scan running (set by the board, read by UI/LCD) */
    bool dirty_radio;        /* caller should push changes to SI4732/amp */
    bool dirty_backlight;    /* caller should update PWM backlight */
    bool dirty_rotation;     /* caller should update LCD MADCTL rotation */
    uint8_t lang;            /* ats_lang_t LCD language (NVS prefs v4), default ATS_LANG_PL */
    uint16_t pending_actions;/* accumulated ats_ui_action_t bitmask (ATS_ACT_ALL_MASK) */
    /* Site time calibration (NVS namespace ats_site, not the 24-byte radio prefs). */
    double cal_lat_deg;
    double cal_lon_deg;
    int32_t cal_analog_us;
    int32_t cal_prop_us;
    bool cal_prop_auto;
    uint8_t cal_cursor;
    uint8_t cal_scroll;
    bool cal_editing;
    uint8_t cal_edit_kind;
    char cal_edit_text[16];
    uint8_t cal_edit_len;
    uint8_t cal_edit_cursor;
    bool dirty_cal;
} ats_ui_state_t;

/* NVS persisted user radio/display preferences (opt-in Wi-Fi/DNR/USB are NEVER persisted!) */
#define ATS_PREFS_MAGIC      0x41545331u /* "ATS1" */
#define ATS_PREFS_VERSION    4u          /* v4: + lang (v3/v2 blobs still load with lang = PL) */
#define ATS_PREFS_VERSION_V3 3u          /* v3: + antcap (v2 blobs still load with antcap = AUTO) */
#define ATS_PREFS_VERSION_V2 2u          /* v2: default BFO=-11 Hz + enc_half_step */

/* v4 keeps the 24-byte v3 layout: lang uses the low byte of the old reserved u16. */
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t lw_freq_khz;
    int16_t  bfo_hz;
    uint8_t  mode;
    uint8_t  volume;
    uint8_t  speaker_on;
    uint8_t  backlight_pct;
    uint8_t  rotate_180;
    uint8_t  enc_half_step;
    uint16_t antcap;         /* 0 = AUTO, 1..6143 manual */
    uint8_t  lang;           /* ats_lang_t (v4); always 0 in v3 blobs */
    uint8_t  reserved;
    uint32_t crc32;
} ats_mini_prefs_t;

/* Previous 20-byte v2 layout (no antcap), accepted by ats_prefs_load_blob(). */
typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t lw_freq_khz;
    int16_t  bfo_hz;
    uint8_t  mode;
    uint8_t  volume;
    uint8_t  speaker_on;
    uint8_t  backlight_pct;
    uint8_t  rotate_180;
    uint8_t  enc_half_step;
    uint32_t crc32;
} ats_mini_prefs_v2_t;

typedef struct {
    bool has_time;
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
    bool is_cest;
    bool fix_ok;             /* true=SYNCHR., false=ODBIÓR/SZUKAM */
    bool frame_sync;
    float cnr_db;
    float f_if_hz;           /* Measured demodulator IF frequency (Hz), 0 if unavailable */
    uint8_t rssi_dbuv;
    uint8_t snr_db;
    uint8_t adc_rms_pct;     /* 0..100% live audio activity on IO11 */
    uint16_t vbat_mv;
    bool usb_power;
    bool si4732_ok;
    bool patch_loaded;       /* user SSB patch stored in NVS (ssb_patch) */
    bool am_patch_loaded;    /* user AM patch stored in NVS (am_patch) */
    bool am_patch_active;    /* SI4732 currently running the user AM patch */
    uint32_t patch_crc;      /* CRC-32 of the SSB slot, 0 if empty */
    uint32_t am_patch_crc;   /* CRC-32 of the AM slot, 0 if empty */
    uint32_t patch_bytes;    /* byte length of the SSB slot, 0 if empty */
    uint32_t am_patch_bytes; /* byte length of the AM slot, 0 if empty */
    bool ssb_active;         /* SI4732 actually running the SSB patch (224 kHz USB) */
    bool wifi_paused_adc;
    ats_wifi_state_t wifi_state;
    char wifi_ip[20];        /* e.g. "192.168.1.42" or "192.168.4.1" */
    char wifi_ssid[33];      /* e.g. "eczas-ats-mini-serwer" (SoftAP) */
    bool ntp_active;
    uint32_t ntp_requests;
    char panel_name[16];     /* e.g. "ST7789", "ST7789-HG", "GC9307" */
    bool wifi_sync_window;   /* xx:57..xx:00 time-listen window: Wi-Fi paused, ADC2 (IO11) listening */
    uint16_t wifi_sync_rem_s;/* seconds until Wi-Fi + HTTP/NTP resume (180..0) */
    bool wifi_sync_auto;     /* user Wi-Fi ON -> hourly auto time-listen scheduler armed */
    uint8_t usb_reboot;      /* ats_usb_reboot_t: LCD notice before esp_restart() */
    uint16_t antcap_read;    /* READANTCAP (AM_TUNE_STATUS) of the current tuning, 0 = unknown */
    uint8_t ant_tune_pct;    /* ANTCAP scan progress 0..100 while ui->ant_tune_busy */
    uint8_t ant_res;         /* ats_ant_result_t of the last scan */
    uint16_t ant_res_cap;    /* chosen ANTCAP (0 = AUTO kept) */
    uint8_t ant_res_rssi;    /* averaged RSSI/SNR of the chosen setting */
    uint8_t ant_res_snr;
    uint8_t ant_auto_rssi;   /* averaged RSSI/SNR measured with ANTCAP = AUTO */
    uint8_t ant_auto_snr;
    float ppm;               /* eczas_app_ppm(): autocalibrated ESP32 sample-clock error */
    float si_ppm;            /* SI4732 LO error from IF, after removing ESP32 sample-clock scale */
} ats_ui_telemetry_t;

typedef enum {
    ATS_ANT_RES_NONE = 0,
    ATS_ANT_RES_MANUAL = 1,  /* manual ANTCAP clearly better than AUTO -> saved */
    ATS_ANT_RES_AUTO = 2,    /* AUTO at least as good -> AUTO kept */
    ATS_ANT_RES_CANCEL = 3,  /* cancelled (click / mode change) -> previous setting restored */
    ATS_ANT_RES_FAIL = 4     /* SI4732 I2C error -> previous setting restored */
} ats_ant_result_t;

/* ANTCAP auto-tune planner (pure C, host-tested). Every point is measured as
 * ATS_ANT_SAMPLES averaged AM_RSQ_STATUS reads: a coarse sweep over 1..6143,
 * a fine sweep around the coarse RSSI maximum (SNR breaks ties), then
 * ATS_ANT_VERIFY_ROUNDS alternating AUTO (ANTCAP=0) / best-manual measurements.
 * The manual ANTCAP is kept only if it beats AUTO by the hysteresis.
 * Live SI4732-A10 (DCF77 ferrite coil): AM RSSI settles within ~60 ms after
 * AM_TUNE_FREQ, the SSB patch RSSI lags ~0.5 s -> coarser SSB grid, longer settle. */
#define ATS_ANT_SAMPLES         4u
#define ATS_ANT_VERIFY_ROUNDS   2u
#define ATS_ANT_HYST_RSSI_DB    1u
#define ATS_ANT_HYST_SNR_DB     2u
#define ATS_ANT_AM_COARSE_STEP  256u
#define ATS_ANT_AM_FINE_SPAN    256u
#define ATS_ANT_AM_FINE_STEP    32u
#define ATS_ANT_AM_SETTLE_MS    60u
#define ATS_ANT_SSB_COARSE_STEP 512u
#define ATS_ANT_SSB_FINE_SPAN   256u
#define ATS_ANT_SSB_FINE_STEP   64u
#define ATS_ANT_SSB_SETTLE_MS   500u

typedef enum {
    ATS_ANT_PH_IDLE = 0,
    ATS_ANT_PH_COARSE = 1,
    ATS_ANT_PH_FINE = 2,
    ATS_ANT_PH_VERIFY = 3,
    ATS_ANT_PH_DONE = 4
} ats_ant_phase_t;

typedef struct {
    uint8_t phase;           /* ats_ant_phase_t */
    bool sweep_only;         /* diagnostic linear sweep: no fine/verify phase, no decision */
    uint8_t verify_idx;      /* 0..2*ATS_ANT_VERIFY_ROUNDS-1: even = AUTO, odd = best manual */
    uint16_t cap;            /* ANTCAP to measure next (0 = AUTO) */
    uint16_t lo, hi, step;   /* current sweep range */
    uint16_t fine_span, fine_step;
    uint16_t best_cap;       /* best manual ANTCAP of the sweeps */
    uint16_t best_rssi_sum;  /* sums of ATS_ANT_SAMPLES reads at best_cap */
    uint16_t best_snr_sum;
    uint16_t v_best_rssi_sum;/* verify sums (ATS_ANT_VERIFY_ROUNDS x ATS_ANT_SAMPLES reads) */
    uint16_t v_best_snr_sum;
    uint16_t v_auto_rssi_sum;
    uint16_t v_auto_snr_sum;
    uint16_t done_pts;
    uint16_t total_pts;
    uint16_t result_cap;     /* valid in ATS_ANT_PH_DONE: 0 = keep AUTO */
} ats_ant_tune_t;

/* Full auto-tune (ssb = SSB-patch grid, otherwise AM grid). */
void ats_ant_tune_begin(ats_ant_tune_t *t, bool ssb);
/* Diagnostic linear sweep lo..hi (always ends on hi), result_cap = best point. */
void ats_ant_tune_begin_sweep(ats_ant_tune_t *t, uint16_t lo, uint16_t hi, uint16_t step);
/* Feed the RSSI/SNR sums of ATS_ANT_SAMPLES reads for t->cap; true once DONE. */
bool ats_ant_tune_feed(ats_ant_tune_t *t, uint16_t rssi_sum, uint16_t snr_sum);
uint8_t ats_ant_tune_progress_pct(const ats_ant_tune_t *t);

/* Automatic hourly PCSK-225 time-listen window for ATS-Mini V4 (ADC2/IO11 and
 * Wi-Fi are mutually exclusive on ESP32-S3). While the user keeps Wi-Fi ON, the
 * Wi-Fi + HTTP/NTP server pauses at xx:57:00 and resumes on the first new
 * verified PCSK-225 fix or at xx:00:00 (never more than 180 s off). Without a
 * time base, a 180 s window opens after 57 min of continuous Wi-Fi runtime. */
#define ATS_SYNC_WIN_START_MIN   57u
#define ATS_SYNC_WIN_DUR_S       180u
#define ATS_SYNC_UNSYNCED_RUN_S  3420u
#define ATS_SYNC_FRESH_FIX_S     180u
#define ATS_SYNC_MIN_ENTRY_S     15u  /* no xx:59:5x micro-window: too short to decode a frame */
#define ATS_SYNC_FIX_AGE_NONE    0xFFFFFFFFu

/* Default DHCP hostname (option 12) and SoftAP SSID of the ATS-Mini V4 */
#define ATS_DEFAULT_HOSTNAME     "eczas-ats-mini-serwer"

typedef enum {
    ATS_SYNC_EV_NONE = 0,
    ATS_SYNC_EV_ENTER = 1,        /* stop Wi-Fi + HTTP/NTP, resume ADC2 (IO11) */
    ATS_SYNC_EV_EXIT_FIX = 2,     /* new verified fix -> restart Wi-Fi + HTTP/NTP */
    ATS_SYNC_EV_EXIT_TIMEOUT = 3, /* xx:00:00 / 180 s budget -> restart Wi-Fi + HTTP/NTP */
    ATS_SYNC_EV_CANCEL = 4        /* user switched Wi-Fi OFF during the window */
} ats_sync_event_t;

typedef struct {
    bool wifi_user_on;       /* [✓] Serwer HTTP + Wi-Fi */
    bool has_time;
    uint8_t minute;          /* local == UTC minute/second (whole-hour offsets) */
    uint8_t second;
    uint32_t mono_s;         /* monotonic uptime seconds */
    uint32_t fix_seq;        /* changes on every verified PCSK-225 fix (0 = never) */
    uint32_t fix_age_s;      /* seconds since last verified fix (ATS_SYNC_FIX_AGE_NONE = never) */
} ats_sync_input_t;

typedef struct {
    bool active;
    bool by_clock;           /* window opened from the xx:57 slot (vs. 57-min unsynced fallback) */
    bool prev_user_on;
    uint16_t budget_s;
    uint16_t rem_s;
    uint32_t start_mono_s;
    uint32_t run_since_mono_s;
    uint32_t seq_at_start;
    uint32_t slot_end_mono_s;    /* xx:00:00 of the running window's slot (mono time) */
    uint32_t slot_done_until_s;  /* current xx:57..xx:59 slot already served until this mono time */
} ats_sync_sched_t;

void ats_sync_sched_init(ats_sync_sched_t *s);
ats_sync_event_t ats_sync_sched_step(ats_sync_sched_t *s, const ats_sync_input_t *in);
/* Abort an active window without an exit event (explicit WIFI ON/SET from USB). */
void ats_sync_sched_abort(ats_sync_sched_t *s, uint32_t mono_s);

/* Encoder quadrature + debounced short/long button state machine */
void ats_encoder_init(ats_encoder_t *enc, bool a_high, bool b_high, bool btn_pressed);
int8_t ats_encoder_update_quad(ats_encoder_t *enc, bool a_high, bool b_high);
ats_btn_event_t ats_encoder_update_btn(ats_encoder_t *enc, bool btn_pressed, uint32_t now_ms);

/* UI state machine (returns newly emitted ats_ui_action_t bitmask) */
void ats_ui_init(ats_ui_state_t *ui);
uint32_t ats_ui_on_rotate(ats_ui_state_t *ui, int8_t delta);
uint32_t ats_ui_on_button(ats_ui_state_t *ui, ats_btn_event_t ev);
uint32_t ats_ui_take_actions(ats_ui_state_t *ui);

/* MENU PROJEKTU row model (15 rows, 18 while Tryb USB is Własny). An item
 * that is not a row (hidden Własny checkbox) maps to the Tryb USB row. */
uint8_t ats_menu_row_count(const ats_ui_state_t *ui);
ats_menu_item_t ats_menu_row_item(const ats_ui_state_t *ui, uint8_t row);
uint8_t ats_menu_item_row(const ats_ui_state_t *ui, ats_menu_item_t item);
/* USB_CUST_* bit of an ATS_MENU_USB_* checkbox, 0 for every other item. */
uint8_t ats_menu_usb_cust_bit(ats_menu_item_t item);
uint16_t ats_ui_effective_freq_khz(const ats_ui_state_t *ui);
/* Frequency the SI4732 is really tuned to: PCSK-225 mode without an active
 * SSB patch falls back to 225 kHz AM (never 224 kHz in AM). */
uint16_t ats_ui_tuned_freq_khz(const ats_ui_state_t *ui, bool ssb_active);

/* Host-testable NVS preference serialization/validation (never modifies wifi/dnr/usb_audio) */
void ats_prefs_from_ui(const ats_ui_state_t *ui, ats_mini_prefs_t *out);
bool ats_prefs_apply_to_ui(const ats_mini_prefs_t *prefs, ats_ui_state_t *ui);
/* Raw NVS blob: v4 / v3 (24 B, v3 -> lang = PL) or legacy v2 (20 B, antcap = AUTO,
 * lang = PL); anything else is rejected. */
bool ats_prefs_load_blob(const void *blob, size_t len, ats_ui_state_t *ui);

/* Languages: "pl" | "en" | "zh" tokens (telemetry lang=), own names
 * "Polski" | "English" | "中文" (menu value), CLI parser for LANG PL|EN|ZH
 * (case-insensitive; also POLSKI, ENGLISH, CN, ZH-CN, CHINESE). */
ats_lang_t ats_lang_sanitize(int lang);
const char *ats_lang_token(ats_lang_t lang);
const char *ats_lang_name(ats_lang_t lang);
bool ats_lang_parse(const char *text, ats_lang_t *out);

/* Telemetry names & localized display labels (the *_pl variants are ATS_LANG_PL) */
const char *ats_mode_name(ats_radio_mode_t mode);      /* "eczas", "am", "lw" */
const char *ats_mode_label(ats_radio_mode_t mode, ats_lang_t lang);
const char *ats_mode_label_pl(ats_radio_mode_t mode);  /* Polish LCD label */
const char *ats_view_name(ats_screen_view_t view);     /* "clock", "radio", "antenna", "menu", "eczas" */
const char *ats_menu_item_label(ats_menu_item_t item, ats_lang_t lang);
const char *ats_menu_item_label_pl(ats_menu_item_t item);
const char *ats_eczas_tab_label(ats_eczas_tab_item_t item, ats_lang_t lang);
const char *ats_eczas_tab_label_pl(ats_eczas_tab_item_t item);
const char *ats_cal_item_label(ats_cal_item_t item, ats_lang_t lang);
void ats_ui_cal_from_site(ats_ui_state_t *ui, double lat_deg, double lon_deg,
                          int32_t analog_us, int32_t prop_us, bool prop_auto);
/* LCD label of a USB mode (PL = usb_mode_label_pl()). */
const char *ats_usb_mode_label(int usb_mode, ats_lang_t lang);

/* Sakamoto Gregorian weekday helper (0=Niedziela .. 6=Sobota) */
uint8_t ats_weekday_from_ymd(uint16_t year, uint8_t month, uint8_t day);
const char *ats_weekday_name(uint16_t year, uint8_t month, uint8_t day, ats_lang_t lang);
const char *ats_polish_weekday(uint16_t year, uint8_t month, uint8_t day);

/* Every LCD string of ats_mini_render.c in all languages (texts and printf
 * formats; host tests check glyph coverage and identical conversions). */
unsigned ats_ui_text_count(void);
const char *ats_ui_text(ats_lang_t lang, unsigned id);

/* Battery curve (3.20 V -> 0%, 4.18 V -> 100%) */
uint8_t ats_battery_mv_to_pct(uint16_t vbat_mv);

/* Pure-C 5:1 baseband audio decimator (40 kS/s -> 8 kS/s) + optional impulse DNR
 * for ATS-Mini V4 opt-in USB audio / WebRadio path. */
typedef struct {
    int32_t dc_q8;
    int32_t acc;
    int32_t dnr_env;
    uint8_t count;
} ats_audio_decim_t;

void ats_audio_decim_init(ats_audio_decim_t *st);
bool ats_audio_decim_push(ats_audio_decim_t *st, int16_t raw_adc, bool dnr_on, int16_t *pcm_out);
/* Direct 1:1 8 kS/s audio conditioner (DC removal + optional impulse DNR) for ATS-Mini V4. */
int16_t ats_audio_process_8k_sample(ats_audio_decim_t *st, int16_t raw_adc, bool dnr_on);

/* Pure-C RGB565 strip renderer (zero heap, zero ESP-IDF dependencies) */
void ats_ui_render_strip(const ats_ui_state_t *ui,
                         const ats_ui_telemetry_t *tel,
                         int y0,
                         int strip_h,
                         uint16_t *rgb565_buf,
                         bool swap_bytes);

#ifdef ATS_RENDER_TEXT_AUDIT
/* Host-test hook (never in firmware): every drawn text with its exact pixel
 * box, and every printf into a too-small line buffer (truncated = true). */
typedef struct {
    int x, y, w, h;          /* pixel box of the whole string */
    int scale;
    const char *text;
    bool truncated;          /* formatted line did not fit its buffer */
} ats_text_audit_t;
extern void (*ats_render_text_audit)(const ats_text_audit_t *t);
#endif

/* Format ATS telemetry line for USB-Serial Web Monitor */
size_t ats_format_telemetry_line(char *out,
                                 size_t out_cap,
                                 const ats_ui_state_t *ui,
                                 const ats_ui_telemetry_t *tel);

#ifdef __cplusplus
}
#endif

#endif /* ECZAS_ATS_MINI_UI_H */

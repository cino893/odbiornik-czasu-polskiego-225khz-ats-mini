#include "ats_mini_board.h"
#include "ats_mini_lcd.h"
#include "ats_mini_si4732.h"
#include "ats_site_cal.h"
#include "eczas_app/cal.h"
#include "hal_esp32.h"
#include "usb_device.h"

#include "driver/gpio.h"
#include "driver/temperature_sensor.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "ats_board";

/* NVS namespaces for optional user patches and persisted radio/display prefs.
 * SSB stays "ssb_patch" for backward compatibility; AM uses "am_patch". */
#define PREFS_NVS_NS       "ats_cfg"
#define PREFS_NVS_KEY      "prefs"
#define PREFS_DEBOUNCE_MS  3000u
#define SITE_NVS_NS        ATS_SITE_NVS_NS
#define SITE_NVS_KEY       ATS_SITE_NVS_KEY
/* LCD "ZMIANA TRYBU USB" / "TRYB BOOTLOADER..." notice + reply flush before restart. */
#define USB_REBOOT_DELAY_MS 400u
/* ANTCAP scan timing: ATS_ANT_{AM,SSB}_SETTLE_MS after AM_TUNE_FREQ + STC, then
 * ATS_ANT_SAMPLES AM_RSQ_STATUS reads spaced ANT_SAMPLE_GAP_MS apart (non-blocking steps). */
#define ANT_SAMPLE_GAP_MS   20u
#define ANT_MAX_RSQ_ERRORS  5u

static SemaphoreHandle_t s_lock;
static ats_ui_state_t s_ui;
static ats_ui_telemetry_t s_tel;
static ats_encoder_t s_enc;
static adc_oneshot_unit_handle_t s_adc1;

/* H6: IRAM-safe GPIO ANYEDGE quadrature decoder so fast knob turns / LCD redraws never drop steps */
static const int8_t DRAM_ATTR ENC_ISR_QUAD_LUT[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
};
static uint8_t DRAM_ATTR s_enc_isr_prev_ab = 3u;
static int8_t DRAM_ATTR s_enc_isr_accum = 0;
static int32_t DRAM_ATTR s_enc_isr_steps = 0;
static int32_t DRAM_ATTR s_enc_isr_half_step = 0;

/* Active user-patch metadata (blobs stay in Flash NVS and are loaded into a short-lived
 * heap buffer only when SI4732 actually boots that slot, saving up to 16 KB of permanent DRAM). */
static size_t s_patch_len;     /* SSB slot */
static size_t s_am_patch_len;  /* AM slot */
static uint32_t s_patch_crc;    /* CRC-32 of the loaded SSB slot, 0 if empty */
static uint32_t s_am_patch_crc; /* CRC-32 of the loaded AM slot, 0 if empty */

/* M2: Dynamic staging buffer allocated ONLY during active PATCH BEGIN..END (0 B steady-state SRAM) */
static uint8_t *s_patch_rx_buf;
static bool s_patch_rx_active;
static size_t s_patch_rx_expected;
static size_t s_patch_rx_pos;
static uint32_t s_patch_rx_crc;
static si4732_patch_slot_t s_patch_rx_slot;

/* M2: Deferred NVS commit/clear handoff from app_task -> ats_ui_task (never blocks app_task or holds s_lock) */
static uint8_t *s_patch_commit_buf;
static size_t s_patch_commit_len;
static uint32_t s_patch_commit_crc;
static si4732_patch_slot_t s_patch_commit_slot;
static bool s_patch_clear_req;
static si4732_patch_slot_t s_patch_clear_slot;

static uint32_t s_adc_rms_atomic;
static uint32_t s_radio_mode_atomic = (uint32_t)ATS_MODE_JEDYNKA_AM;
static bool s_ui_redraw_req = true;
static bool s_prefs_dirty;
static uint32_t s_prefs_dirty_since_ms;
static ats_board_ctrl_req_t s_ctrl_req;
static ats_site_cal_t s_site;
static bool s_site_apply_pending;
static float s_ppm;
static float s_si_ppm;
static float s_ppm_unc;
static int64_t s_loop_phase_ns;
static int64_t s_local_ns = -1;
static uint32_t s_csv_sample;
static int64_t s_sync_age_s;
static char s_time_src[12];
static bool s_log_csv;
static temperature_sensor_handle_t s_temp;
static bool s_temp_ready;
static void emit_csv_locked(void);
static bool s_site_dirty;

typedef enum {
    ANT_REQ_NONE = 0,
    ANT_REQ_TUNE = 1,
    ANT_REQ_TUNE_VERBOSE = 2,
    ANT_REQ_SWEEP = 3,
    ANT_REQ_CANCEL = 4
} ant_req_t;

/* CLI -> ats_ui_task ANTCAP scan request (guarded by s_lock) */
static uint8_t s_ant_req;
static uint16_t s_ant_sweep_lo;
static uint16_t s_ant_sweep_hi;
static uint16_t s_ant_sweep_step;
static uint16_t s_ant_sweep_settle;

/* ANTCAP scan executor state: lives on the ats_ui_task stack (0 B static RAM). */
typedef struct {
    ats_ant_tune_t plan;
    bool active;
    bool verbose;
    bool tuned;
    uint8_t samples;
    uint8_t rsq_errors;
    uint16_t rssi_sum;
    uint16_t snr_sum;
    uint16_t point_rd;
    uint16_t auto_rd;
    uint16_t freq;
    uint16_t settle_ms;
    ats_radio_mode_t mode;
    uint32_t next_ms;
    uint32_t start_ms;
} ant_exec_t;

static void prefs_mark_dirty_locked(void)
{
    s_prefs_dirty = true;
    s_prefs_dirty_since_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static void site_from_ui_locked(void)
{
    int32_t ground_ns = s_site.ground_ns;
    int32_t ground_unc_ns = s_site.ground_unc_ns;

    s_site.lat_deg = s_ui.cal_lat_deg;
    s_site.lon_deg = s_ui.cal_lon_deg;
    s_site.analog_delay_us = s_ui.cal_analog_us;
    s_site.prop_delay_us = s_ui.cal_prop_us;
    s_site.prop_auto = s_ui.cal_prop_auto;
    s_site.ground_ns = ground_ns;
    s_site.ground_unc_ns = ground_unc_ns;
    ats_site_apply_auto(&s_site);
    ats_ui_cal_from_site(&s_ui, s_site.lat_deg, s_site.lon_deg,
                         s_site.analog_delay_us, s_site.prop_delay_us, s_site.prop_auto);
}

static void site_to_ui_locked(void)
{
    ats_ui_cal_from_site(&s_ui, s_site.lat_deg, s_site.lon_deg,
                         s_site.analog_delay_us, s_site.prop_delay_us, s_site.prop_auto);
}

static bool site_load_from_nvs(void)
{
    nvs_handle_t h;
    ats_site_blob_t blob;
    size_t len = 0u;
    bool ok;

    ats_site_defaults(&s_site);
    if (nvs_open(SITE_NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return false;
    }
    ok = (nvs_get_blob(h, SITE_NVS_KEY, NULL, &len) == ESP_OK) &&
         (len == sizeof(blob) || len == ATS_SITE_BLOB_V1_SIZE) &&
         (nvs_get_blob(h, SITE_NVS_KEY, &blob, &len) == ESP_OK) &&
         ats_site_unpack(&blob, len, &s_site);
    nvs_close(h);
    if (ok) {
        ESP_LOGI(TAG, "Loaded NVS site cal lat=%.4f lon=%.4f analog=%ld prop=%ld auto=%d",
                 s_site.lat_deg, s_site.lon_deg, (long)s_site.analog_delay_us,
                 (long)s_site.prop_delay_us, s_site.prop_auto ? 1 : 0);
    } else {
        ats_site_defaults(&s_site);
    }
    return ok;
}

static bool site_save_to_nvs(void)
{
    ats_site_blob_t blob;
    nvs_handle_t h;
    bool ok;

    if (!ats_site_pack(&s_site, &blob)) {
        return false;
    }
    if (nvs_open(SITE_NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return false;
    }
    ok = (nvs_set_blob(h, SITE_NVS_KEY, &blob, sizeof(blob)) == ESP_OK) &&
         (nvs_commit(h) == ESP_OK);
    nvs_close(h);
    return ok;
}

static void site_commit_locked(void)
{
    site_from_ui_locked();
    s_site_apply_pending = true;
    s_site_dirty = true;
    s_ui_redraw_req = true;
}

static bool prefs_load_from_nvs(void)
{
    nvs_handle_t h;
    if (nvs_open(PREFS_NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return false;
    }
    /* v4 / v3 blob (24 B, v3 -> lang = PL) or legacy v2 blob (20 B -> antcap = AUTO, lang = PL) */
    ats_mini_prefs_t prefs;
    size_t len = 0u;
    bool ok = (nvs_get_blob(h, PREFS_NVS_KEY, NULL, &len) == ESP_OK) &&
              (len <= sizeof(prefs)) &&
              (nvs_get_blob(h, PREFS_NVS_KEY, &prefs, &len) == ESP_OK) &&
              ats_prefs_load_blob(&prefs, len, &s_ui);
    nvs_close(h);
    if (ok) {
        /* magic + version lead every layout, so prefs.version is valid for v2 too */
        ESP_LOGI(TAG, "Loaded NVS prefs v%u (mode=%s freq=%u bfo=%d vol=%u spk=%d bl=%u rot=%u antcap=%u lang=%s)",
                 (unsigned)prefs.version,
                 ats_mode_name(s_ui.mode), (unsigned)s_ui.lw_freq_khz, (int)s_ui.bfo_hz,
                 (unsigned)s_ui.volume, s_ui.speaker_on ? 1 : 0,
                 (unsigned)s_ui.backlight_pct, s_ui.rotate_180 ? 180u : 0u, (unsigned)s_ui.antcap,
                 ats_lang_token((ats_lang_t)s_ui.lang));
    }
    return ok;
}

static bool prefs_save_to_nvs(const ats_ui_state_t *ui)
{
    ats_mini_prefs_t prefs;
    ats_prefs_from_ui(ui, &prefs);
    nvs_handle_t h;
    if (nvs_open(PREFS_NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return false;
    }
    bool ok = (nvs_set_blob(h, PREFS_NVS_KEY, &prefs, sizeof(prefs)) == ESP_OK) &&
              (nvs_commit(h) == ESP_OK);
    nvs_close(h);
    if (ok) {
        ESP_LOGI(TAG, "Saved NVS prefs v%u (vol=%u bfo=%d bl=%u rot=%u antcap=%u lang=%s)",
                 (unsigned)prefs.version, (unsigned)prefs.volume, (int)prefs.bfo_hz,
                 (unsigned)prefs.backlight_pct, prefs.rotate_180 ? 180u : 0u, (unsigned)prefs.antcap,
                 ats_lang_token((ats_lang_t)prefs.lang));
    }
    return ok;
}

static void prefs_clear_nvs(void)
{
    nvs_handle_t h;
    if (nvs_open(PREFS_NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        (void)nvs_erase_all(h);
        (void)nvs_commit(h);
        nvs_close(h);
    }
}

static uint8_t *patch_read_from_nvs_alloc(si4732_patch_slot_t slot, size_t *len_out, uint32_t *crc_out)
{
    nvs_handle_t h;
    if (nvs_open(si4732_patch_nvs_ns(slot), NVS_READONLY, &h) != ESP_OK) {
        return NULL;
    }
    size_t len = 0u;
    uint32_t crc = 0u;
    uint8_t *buf = NULL;
    if (nvs_get_blob(h, "blob", NULL, &len) == ESP_OK &&
        nvs_get_u32(h, "crc32", &crc) == ESP_OK &&
        si4732_patch_len_ok(len)) {
        buf = (uint8_t *)malloc(len);
        if (buf != NULL) {
            size_t got = len;
            if (nvs_get_blob(h, "blob", buf, &got) != ESP_OK ||
                got != len ||
                !si4732_patch_validate(buf, got, crc, true)) {
                free(buf);
                buf = NULL;
            }
        }
    }
    nvs_close(h);
    if (buf != NULL) {
        if (len_out) *len_out = len;
        if (crc_out) *crc_out = crc;
    }
    return buf;
}

static void patch_load_slot_from_nvs(si4732_patch_slot_t slot)
{
    size_t len = 0u;
    uint32_t crc = 0u;
    uint8_t *buf = patch_read_from_nvs_alloc(slot, &len, &crc);
    size_t *len_dst = (slot == SI4732_PATCH_SLOT_AM) ? &s_am_patch_len : &s_patch_len;
    uint32_t *crc_dst = (slot == SI4732_PATCH_SLOT_AM) ? &s_am_patch_crc : &s_patch_crc;
    if (buf != NULL) {
        *len_dst = len;
        *crc_dst = crc;
        free(buf);
        ESP_LOGI(TAG, "Verified user %s patch in NVS (%u bytes, crc=0x%08lx)",
                 slot == SI4732_PATCH_SLOT_AM ? "AM" : "SSB",
                 (unsigned)len, (unsigned long)crc);
    } else {
        *len_dst = 0u;
        *crc_dst = 0u;
    }
}

static void patch_load_from_nvs(void)
{
    patch_load_slot_from_nvs(SI4732_PATCH_SLOT_SSB);
    patch_load_slot_from_nvs(SI4732_PATCH_SLOT_AM);
}

static int apply_si4732_with_patch(const ats_ui_state_t *ui,
                                   const uint8_t *override_buf,
                                   size_t override_len,
                                   si4732_patch_slot_t override_slot)
{
    bool ssb_mode = (ui != NULL) && (ui->mode == ATS_MODE_ECZAS_SSB);
    bool ssb_valid = s_patch_len >= SI4732_PATCH_CHUNK_BYTES;
    bool am_valid = s_am_patch_len >= SI4732_PATCH_CHUNK_BYTES;
    si4732_boot_kind_t want = si4732_select_user_patch_boot(ssb_mode, ssb_valid, am_valid);
    si4732_boot_kind_t have = ats_si4732_is_ssb_active() ? SI4732_BOOT_SSB_USER_PATCH
                             : (ats_si4732_is_am_patch_active() ? SI4732_BOOT_AM_USER_PATCH
                                                                : SI4732_BOOT_AM_STOCK);
    bool need_buf = (want != SI4732_BOOT_AM_STOCK) &&
                    (!ats_si4732_is_ok() || want != have);

    if (need_buf) {
        si4732_patch_slot_t slot = (want == SI4732_BOOT_SSB_USER_PATCH)
                                       ? SI4732_PATCH_SLOT_SSB
                                       : SI4732_PATCH_SLOT_AM;
        size_t expect_len = (slot == SI4732_PATCH_SLOT_AM) ? s_am_patch_len : s_patch_len;
        if (override_buf != NULL && override_slot == slot && override_len == expect_len) {
            if (slot == SI4732_PATCH_SLOT_SSB) {
                return ats_si4732_apply(ui, override_buf, override_len, NULL, s_am_patch_len);
            }
            return ats_si4732_apply(ui, NULL, s_patch_len, override_buf, override_len);
        }
        size_t len = 0u;
        uint8_t *tmp = patch_read_from_nvs_alloc(slot, &len, NULL);
        if (tmp != NULL) {
            int rc;
            if (slot == SI4732_PATCH_SLOT_SSB) {
                rc = ats_si4732_apply(ui, tmp, len, NULL, s_am_patch_len);
            } else {
                rc = ats_si4732_apply(ui, NULL, s_patch_len, tmp, len);
            }
            free(tmp);
            return rc;
        }
        ESP_LOGE(TAG, "Failed to load %s patch from NVS (OOM or corrupt)",
                 slot == SI4732_PATCH_SLOT_AM ? "AM" : "SSB");
        return ats_si4732_apply(ui, NULL, 0u, NULL, 0u);
    }
    return ats_si4732_apply(ui, NULL, s_patch_len, NULL, s_am_patch_len);
}

static bool patch_save_to_nvs(si4732_patch_slot_t slot, const uint8_t *buf, size_t len, uint32_t crc)
{
    nvs_handle_t h;
    if (nvs_open(si4732_patch_nvs_ns(slot), NVS_READWRITE, &h) != ESP_OK) {
        return false;
    }
    /* M1: Erase prior blob first so overwriting an existing patch never fails with NO_FREE_PAGES */
    (void)nvs_erase_key(h, "blob");
    bool ok = (nvs_set_blob(h, "blob", buf, len) == ESP_OK) &&
              (nvs_set_u32(h, "crc32", crc) == ESP_OK) &&
              (nvs_commit(h) == ESP_OK);
    nvs_close(h);
    return ok;
}

static void patch_clear_nvs(si4732_patch_slot_t slot)
{
    nvs_handle_t h;
    if (nvs_open(si4732_patch_nvs_ns(slot), NVS_READWRITE, &h) == ESP_OK) {
        (void)nvs_erase_all(h);
        (void)nvs_commit(h);
        nvs_close(h);
    }
}

static void IRAM_ATTR enc_gpio_isr(void *arg)
{
    (void)arg;
    uint8_t cur = (uint8_t)(((gpio_get_level((gpio_num_t)ATS_PIN_ENC_A) != 0) ? 2u : 0u) |
                            ((gpio_get_level((gpio_num_t)ATS_PIN_ENC_B) != 0) ? 1u : 0u));
    uint8_t idx = (uint8_t)((s_enc_isr_prev_ab << 2) | cur);
    s_enc_isr_prev_ab = cur;
    int8_t step = ENC_ISR_QUAD_LUT[idx];
    int8_t thresh = (__atomic_load_n(&s_enc_isr_half_step, __ATOMIC_RELAXED) != 0) ? 2 : 4;
    if (step == 0) {
        if (cur == 3u) {
            s_enc_isr_accum = 0;
        }
        return;
    }
    s_enc_isr_accum = (int8_t)(s_enc_isr_accum + step);
    if (s_enc_isr_accum >= thresh) {
        s_enc_isr_accum = 0;
        (void)__atomic_fetch_add(&s_enc_isr_steps, 1, __ATOMIC_RELAXED);
    } else if (s_enc_isr_accum <= -thresh) {
        s_enc_isr_accum = 0;
        (void)__atomic_fetch_add(&s_enc_isr_steps, -1, __ATOMIC_RELAXED);
    } else if (cur == 3u) {
        /* Rest-state resync on detent AB=11 */
        s_enc_isr_accum = 0;
    }
}

static void encoder_gpio_init(void)
{
    const gpio_num_t quad_pins[2] = {
        (gpio_num_t)ATS_PIN_ENC_A,
        (gpio_num_t)ATS_PIN_ENC_B,
    };
    for (int i = 0; i < 2; ++i) {
        gpio_config_t io;
        memset(&io, 0, sizeof(io));
        io.pin_bit_mask = 1ULL << (unsigned)quad_pins[i];
        io.mode = GPIO_MODE_INPUT;
        io.pull_up_en = GPIO_PULLUP_ENABLE;
        io.intr_type = GPIO_INTR_ANYEDGE;
        (void)gpio_config(&io);
    }
    gpio_config_t sw;
    memset(&sw, 0, sizeof(sw));
    sw.pin_bit_mask = 1ULL << (unsigned)ATS_PIN_ENC_SW;
    sw.mode = GPIO_MODE_INPUT;
    sw.pull_up_en = GPIO_PULLUP_ENABLE;
    sw.intr_type = GPIO_INTR_DISABLE;
    (void)gpio_config(&sw);

    bool a0 = gpio_get_level((gpio_num_t)ATS_PIN_ENC_A) != 0;
    bool b0 = gpio_get_level((gpio_num_t)ATS_PIN_ENC_B) != 0;
    ats_encoder_init(&s_enc, a0, b0, gpio_get_level((gpio_num_t)ATS_PIN_ENC_SW) == 0);
    s_enc_isr_prev_ab = (uint8_t)((a0 ? 2u : 0u) | (b0 ? 1u : 0u));
    s_enc_isr_accum = 0;
    __atomic_store_n(&s_enc_isr_steps, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&s_enc_isr_half_step, s_ui.enc_half_step ? 1 : 0, __ATOMIC_RELAXED);

    esp_err_t isr_err = gpio_install_isr_service(0);
    if (isr_err == ESP_OK || isr_err == ESP_ERR_INVALID_STATE) {
        (void)gpio_isr_handler_add((gpio_num_t)ATS_PIN_ENC_A, enc_gpio_isr, NULL);
        (void)gpio_isr_handler_add((gpio_num_t)ATS_PIN_ENC_B, enc_gpio_isr, NULL);
    } else {
        ESP_LOGW(TAG, "gpio_install_isr_service failed: %s", esp_err_to_name(isr_err));
    }
}

static void vbat_adc_init(void)
{
    adc_oneshot_unit_init_cfg_t ucfg;
    memset(&ucfg, 0, sizeof(ucfg));
    ucfg.unit_id = ADC_UNIT_1;
    if (adc_oneshot_new_unit(&ucfg, &s_adc1) != ESP_OK) {
        s_adc1 = NULL;
        return;
    }
    adc_oneshot_chan_cfg_t ccfg;
    memset(&ccfg, 0, sizeof(ccfg));
    ccfg.atten = ADC_ATTEN_DB_12;
    ccfg.bitwidth = ADC_BITWIDTH_12;
    (void)adc_oneshot_config_channel(s_adc1, ADC_CHANNEL_3, &ccfg);
}

static void vbat_sample(uint16_t *mv_out, bool *usb_out)
{
    if (!s_adc1) {
        return;
    }
    int sum = 0;
    for (int i = 0; i < 8; ++i) {
        int raw = 0;
        if (adc_oneshot_read(s_adc1, ADC_CHANNEL_3, &raw) == ESP_OK) {
            sum += raw;
        }
    }
    /* Verified ATS-Mini V4 Battery.cpp factor: 1.702 mV/count */
    uint32_t mv = (uint32_t)(((sum / 8) * 1702) / 1000);
    if (mv_out) *mv_out = (uint16_t)mv;
    if (usb_out) *usb_out = (mv > 4300u);
}

static bool is_cest_eu(int year, int month, int day, int utc_hour)
{
    if (month < 3 || month > 10) return false;
    if (month > 3 && month < 10) return true;
    /* Last Sunday of March / October (Sakamoto's weekday formula) */
    int y = year;
    int m = month;
    static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) y -= 1;
    int w31 = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + 31) % 7;
    int last_sun = 31 - w31;
    if (month == 3) {
        return (day > last_sun) || (day == last_sun && utc_hour >= 1);
    }
    return (day < last_sun) || (day == last_sun && utc_hour < 1);
}

void ats_mini_update_adc_rms(uint8_t rms_pct)
{
    __atomic_store_n(&s_adc_rms_atomic, (uint32_t)rms_pct, __ATOMIC_RELAXED);
}

void ats_mini_set_wifi_paused(bool paused)
{
    if (!s_lock) return;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
        s_tel.wifi_paused_adc = paused;
        s_ui_redraw_req = true;
        xSemaphoreGive(s_lock);
    }
}

void ats_mini_set_sync_state(bool window_active, uint16_t rem_s, bool auto_on)
{
    if (!s_lock) return;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        if (s_tel.wifi_sync_window != window_active || s_tel.wifi_sync_rem_s != rem_s ||
            s_tel.wifi_sync_auto != auto_on) {
            s_tel.wifi_sync_window = window_active;
            s_tel.wifi_sync_rem_s = rem_s;
            s_tel.wifi_sync_auto = auto_on;
            s_ui_redraw_req = true;
        }
        xSemaphoreGive(s_lock);
    }
}

bool ats_mini_poll_ctrl_req(ats_board_ctrl_req_t *out)
{
    if (!out || !s_lock) return false;
    memset(out, 0, sizeof(*out));
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(10)) != pdTRUE) return false;
    bool any = s_ctrl_req.has_wifi_req || s_ctrl_req.has_dnr_req;
    if (any) {
        *out = s_ctrl_req;
        memset(&s_ctrl_req, 0, sizeof(s_ctrl_req));
    }
    xSemaphoreGive(s_lock);
    return any;
}

void ats_mini_update_ppm(float ppm)
{
    ats_mini_update_clock(ppm, 0.0f, 0, -1, -1, "unset");
}

void ats_mini_update_clock(float ppm, float ppm_unc, int64_t loop_phase_ns,
                           int64_t local_ns, int64_t sync_age_s, const char *time_src)
{
    if (!s_lock) {
        return;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(10)) != pdTRUE) {
        return;
    }
    s_ppm = ppm;
    s_ppm_unc = ppm_unc;
    s_loop_phase_ns = loop_phase_ns;
    s_local_ns = local_ns;
    s_sync_age_s = sync_age_s;
    s_tel.ppm = ppm;
    snprintf(s_time_src, sizeof s_time_src, "%s",
             (time_src && time_src[0]) ? time_src : "unset");
    xSemaphoreGive(s_lock);
}

void ats_mini_update_si_ppm(float si_ppm)
{
    if (!s_lock) {
        return;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(10)) != pdTRUE) {
        return;
    }
    s_si_ppm = si_ppm;
    s_tel.si_ppm = si_ppm;
    xSemaphoreGive(s_lock);
}

void ats_mini_update_si_from_if(float f_if_hz, float esp_ppm)
{
    float si_ppm = 0.0f;
    int16_t bfo_hz;
    uint32_t tune_hz;
    bool ssb;
    double nom_hz;

    if (!s_lock) {
        return;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(10)) != pdTRUE) {
        return;
    }
    bfo_hz = s_ui.bfo_hz;
    ssb = ats_si4732_is_ssb_active();
    tune_hz = (uint32_t)ats_ui_tuned_freq_khz(&s_ui, ssb) * 1000u;
    xSemaphoreGive(s_lock);

    if (ssb) {
        nom_hz = eczas_cal_usb_if_nom_hz(225000.0, (double)tune_hz, (double)bfo_hz);
        si_ppm = (float)eczas_cal_si_ppm((double)f_if_hz, nom_hz, (double)esp_ppm,
                                        (double)tune_hz);
    }
    ats_mini_update_si_ppm(si_ppm);
}

bool ats_mini_poll_site_apply(double *lat_deg, double *lon_deg,
                              int32_t *analog_delay_us, int32_t *prop_delay_us,
                              int64_t *prop_delay_ns)
{
    bool pending;

    if (!lat_deg || !lon_deg || !analog_delay_us || !prop_delay_us ||
        !prop_delay_ns || !s_lock) {
        return false;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(10)) != pdTRUE) {
        return false;
    }
    pending = s_site_apply_pending;
    if (pending) {
        *lat_deg = s_site.lat_deg;
        *lon_deg = s_site.lon_deg;
        *analog_delay_us = s_site.analog_delay_us;
        *prop_delay_us = s_site.prop_delay_us;
        *prop_delay_ns = s_site.prop_delay_ns;
        s_site_apply_pending = false;
    }
    xSemaphoreGive(s_lock);
    return pending;
}

void ats_mini_sync_system_state(ats_wifi_state_t wifi_state,
                                const char *ip,
                                const char *ssid,
                                bool ntp_active,
                                uint32_t ntp_requests,
                                bool wifi_on,
                                bool dnr_on,
                                bool usb_audio_on)
{
    if (!s_lock) return;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) != pdTRUE) return;

    bool changed = (s_tel.wifi_state != wifi_state) ||
                   (s_tel.ntp_active != ntp_active);
    s_tel.wifi_state = wifi_state;
    s_tel.ntp_active = ntp_active;
    s_tel.ntp_requests = ntp_requests;
    if (ip != NULL && strncmp(s_tel.wifi_ip, ip, sizeof(s_tel.wifi_ip)) != 0) {
        size_t i = 0u;
        while (i + 1u < sizeof(s_tel.wifi_ip) && ip[i] != '\0') { s_tel.wifi_ip[i] = ip[i]; i++; }
        s_tel.wifi_ip[i] = '\0';
        changed = true;
    }
    if (ssid != NULL && strncmp(s_tel.wifi_ssid, ssid, sizeof(s_tel.wifi_ssid)) != 0) {
        size_t i = 0u;
        while (i + 1u < sizeof(s_tel.wifi_ssid) && ssid[i] != '\0') { s_tel.wifi_ssid[i] = ssid[i]; i++; }
        s_tel.wifi_ssid[i] = '\0';
        changed = true;
    }
    /* Keep encoder menu switches synced with external USB-Serial / Web Monitor commands,
     * unless an encoder-originated toggle request is still pending consumption. */
    if (!s_ctrl_req.has_wifi_req && s_ui.wifi_on != wifi_on) {
        s_ui.wifi_on = wifi_on;
        changed = true;
    }
    if (!s_ctrl_req.has_dnr_req && s_ui.dnr_on != dnr_on) {
        s_ui.dnr_on = dnr_on;
        changed = true;
    }
    if (s_ui.usb_audio_on != usb_audio_on) {
        s_ui.usb_audio_on = usb_audio_on;
        changed = true;
    }
    if (changed) {
        s_ui_redraw_req = true;
    }
    xSemaphoreGive(s_lock);
}

static void unix_to_ymdhms(int64_t sec, int *year, int *month, int *day,
                           int *hour, int *minute, int *second)
{
    int64_t days = sec / 86400LL;
    int64_t rem = sec % 86400LL;
    if (rem < 0) {
        rem += 86400LL;
        days -= 1;
    }
    *hour = (int)(rem / 3600LL);
    *minute = (int)((rem % 3600LL) / 60LL);
    *second = (int)(rem % 60LL);

    /* Howard Hinnant civil-from-days algorithm (exact proleptic Gregorian) */
    int64_t z = days + 719468LL;
    int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
    uint32_t doe = (uint32_t)(z - era * 146097LL);
    uint32_t yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    int64_t y = (int64_t)yoe + era * 400LL;
    uint32_t doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    uint32_t mp = (5u * doy + 2u) / 153u;
    uint32_t d = doy - (153u * mp + 2u) / 5u + 1u;
    uint32_t m = mp < 10u ? mp + 3u : mp - 9u;
    if (m <= 2u) {
        y += 1;
    }
    *year = (int)y;
    *month = (int)m;
    *day = (int)d;
}

void ats_mini_update_time(int64_t posix_us, bool has_fix, bool frame_sync, float cnr_db, float f_if_hz)
{
    if (!s_lock) return;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) != pdTRUE) return;
    s_tel.fix_ok = has_fix;
    s_tel.frame_sync = frame_sync;
    s_tel.cnr_db = cnr_db;
    s_tel.f_if_hz = f_if_hz;
    if (posix_us > 1700000000000000LL) {
        int64_t sec = posix_us / 1000000LL;
        int uy = 0, um = 0, ud = 0, uh = 0, umin = 0, usec = 0;
        unix_to_ymdhms(sec, &uy, &um, &ud, &uh, &umin, &usec);
        bool cest = is_cest_eu(uy, um, ud, uh);
        int ly = 0, lm = 0, ld = 0, lh = 0, lmin = 0, lsec = 0;
        unix_to_ymdhms(sec + (cest ? 7200LL : 3600LL), &ly, &lm, &ld, &lh, &lmin, &lsec);
        s_tel.has_time = true;
        s_tel.year = (uint16_t)ly;
        s_tel.month = (uint8_t)lm;
        s_tel.day = (uint8_t)ld;
        s_tel.hour = (uint8_t)lh;
        s_tel.minute = (uint8_t)lmin;
        s_tel.second = (uint8_t)lsec;
        s_tel.is_cest = cest;
    } else {
        s_tel.has_time = false;
    }
    xSemaphoreGive(s_lock);
}

void ats_mini_get_signal(uint8_t *rssi_dbuv, uint8_t *snr_db)
{
    uint8_t r = 0u, s = 0u;

    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        r = s_tel.rssi_dbuv;
        s = s_tel.snr_db;
        xSemaphoreGive(s_lock);
    }
    if (rssi_dbuv) *rssi_dbuv = r;
    if (snr_db) *snr_db = s;
}

void ats_mini_get_patch_loaded(bool *ssb_loaded, bool *am_loaded)
{
    bool ssb = false;
    bool am = false;

    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        ssb = s_tel.patch_loaded;
        am = s_tel.am_patch_loaded;
        xSemaphoreGive(s_lock);
    }
    if (ssb_loaded) *ssb_loaded = ssb;
    if (am_loaded) *am_loaded = am;
}

void ats_mini_get_patch_crc(uint32_t *ssb_crc, uint32_t *am_crc)
{
    uint32_t ssb = 0u;
    uint32_t am = 0u;

    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        ssb = s_patch_crc;
        am = s_am_patch_crc;
        xSemaphoreGive(s_lock);
    }
    if (ssb_crc) *ssb_crc = ssb;
    if (am_crc) *am_crc = am;
}

void ats_mini_get_ssb_patch_active(bool *active)
{
    bool on = false;

    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        on = s_tel.ssb_active;
        xSemaphoreGive(s_lock);
    }
    if (active) *active = on;
}

void ats_mini_get_am_patch_active(bool *active)
{
    bool on = false;

    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        on = s_tel.am_patch_active;
        xSemaphoreGive(s_lock);
    }
    if (active) *active = on;
}

void ats_mini_get_power(bool *usb_power, bool *si4732_ok, uint16_t *vbat_mv)
{
    bool usb = false;
    bool si = false;
    uint16_t mv = 0u;

    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        usb = s_tel.usb_power;
        si = s_tel.si4732_ok;
        mv = s_tel.vbat_mv;
        xSemaphoreGive(s_lock);
    }
    if (usb_power) *usb_power = usb;
    if (si4732_ok) *si4732_ok = si;
    if (vbat_mv) *vbat_mv = mv;
}

void ats_mini_get_patch_len(size_t *ssb_len, size_t *am_len)
{
    size_t ssb = 0u;
    size_t am = 0u;

    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        ssb = s_patch_len;
        am = s_am_patch_len;
        xSemaphoreGive(s_lock);
    }
    if (ssb_len) *ssb_len = ssb;
    if (am_len) *am_len = am;
}

void ats_mini_emit_telemetry(void)
{
    ats_ui_state_t ui;
    ats_ui_telemetry_t tel;
    char line[400];
    if (!s_lock) return;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) != pdTRUE) return;
    ui = s_ui;
    tel = s_tel;
    xSemaphoreGive(s_lock);
    tel.adc_rms_pct = (uint8_t)__atomic_load_n(&s_adc_rms_atomic, __ATOMIC_RELAXED);
    size_t n = ats_format_telemetry_line(line, sizeof(line) - 2u, &ui, &tel);
    if (n > 0u) {
        line[n] = '\n';
        line[n + 1u] = '\0';
        (void)eczas_hal_diag_write_line(line);
    }
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        bool log_csv = s_log_csv;
        xSemaphoreGive(s_lock);
        if (log_csv) {
            if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
                emit_csv_locked();
                xSemaphoreGive(s_lock);
            }
        }
    }
}

static bool ci_prefix(const char *s, const char *pfx)
{
    while (*pfx) {
        if (toupper((unsigned char)*s) != toupper((unsigned char)*pfx)) {
            return false;
        }
        ++s;
        ++pfx;
    }
    return true;
}

static void patch_rx_abort_locked(void)
{
    s_patch_rx_active = false;
    s_patch_rx_expected = 0u;
    s_patch_rx_pos = 0u;
    s_patch_rx_crc = 0u;
    if (s_patch_rx_buf != NULL) {
        free(s_patch_rx_buf);
        s_patch_rx_buf = NULL;
    }
}

static const char *patch_slot_prefix(si4732_patch_slot_t slot)
{
    return (slot == SI4732_PATCH_SLOT_AM) ? "PATCH AM" : "PATCH";
}

static void handle_patch_cmd(const char *raw_line)
{
    char msg[128];
    si4732_patch_cli_t cli;
    if (!si4732_patch_cli_parse(raw_line, &cli)) {
        (void)eczas_hal_diag_write_line("PATCH err bad_cmd\n");
        return;
    }
    size_t slot_len = (cli.slot == SI4732_PATCH_SLOT_AM) ? s_am_patch_len : s_patch_len;
    uint32_t slot_crc = (cli.slot == SI4732_PATCH_SLOT_AM) ? s_am_patch_crc : s_patch_crc;
    const char *pfx = patch_slot_prefix(cli.slot);

    if (cli.cmd == SI4732_PATCH_CLI_STATUS) {
        if (cli.slot == SI4732_PATCH_SLOT_AM) {
            snprintf(msg, sizeof(msg), "PATCH AM status loaded=%d bytes=%u crc=%08lX active=%d\n",
                     slot_len > 0u ? 1 : 0, (unsigned)slot_len, (unsigned long)slot_crc,
                     s_tel.am_patch_active ? 1 : 0);
        } else {
            snprintf(msg, sizeof(msg), "PATCH status loaded=%d bytes=%u crc=%08lX active=%d\n",
                     slot_len > 0u ? 1 : 0, (unsigned)slot_len, (unsigned long)slot_crc,
                     s_tel.ssb_active ? 1 : 0);
        }
        (void)eczas_hal_diag_write_line(msg);
        return;
    }
    if (cli.cmd == SI4732_PATCH_CLI_CLEAR) {
        patch_rx_abort_locked();
        if (s_patch_commit_buf != NULL) {
            free(s_patch_commit_buf);
            s_patch_commit_buf = NULL;
            s_patch_commit_len = 0u;
        }
        /* Empty the RAM slot before the reply so PATCH STATUS cannot report the old CRC.
         * NVS erase stays deferred to the UI task. */
        if (cli.slot == SI4732_PATCH_SLOT_AM) {
            s_am_patch_len = 0u;
            s_am_patch_crc = 0u;
            s_tel.am_patch_loaded = false;
            s_tel.am_patch_active = false;
            s_tel.am_patch_crc = 0u;
            s_tel.am_patch_bytes = 0u;
        } else {
            s_patch_len = 0u;
            s_patch_crc = 0u;
            s_tel.patch_loaded = false;
            s_tel.patch_crc = 0u;
            s_tel.patch_bytes = 0u;
        }
        s_patch_clear_req = true;
        s_patch_clear_slot = cli.slot;
        s_ui_redraw_req = true;
        if (cli.slot == SI4732_PATCH_SLOT_AM) {
            (void)eczas_hal_diag_write_line("PATCH AM ok cleared\n");
        } else {
            (void)eczas_hal_diag_write_line("PATCH ok cleared\n");
        }
        return;
    }
    if (cli.cmd == SI4732_PATCH_CLI_BEGIN) {
        patch_rx_abort_locked();
        if (!si4732_patch_len_ok(cli.begin_len)) {
            snprintf(msg, sizeof(msg), "%s err bad_begin\n", pfx);
            (void)eczas_hal_diag_write_line(msg);
            return;
        }
        /* M2: Allocate staging buffer ONLY during active upload (0 B steady-state SRAM) */
        s_patch_rx_buf = (uint8_t *)malloc(cli.begin_len);
        if (!s_patch_rx_buf) {
            snprintf(msg, sizeof(msg), "%s err oom\n", pfx);
            (void)eczas_hal_diag_write_line(msg);
            return;
        }
        s_patch_rx_active = true;
        s_patch_rx_expected = cli.begin_len;
        s_patch_rx_pos = 0u;
        s_patch_rx_crc = cli.begin_crc;
        s_patch_rx_slot = cli.slot;
        snprintf(msg, sizeof(msg), "%s ok begin\n", pfx);
        (void)eczas_hal_diag_write_line(msg);
        return;
    }
    if (cli.cmd == SI4732_PATCH_CLI_DATA) {
        if (!s_patch_rx_active || !s_patch_rx_buf || s_patch_rx_slot != cli.slot) {
            snprintf(msg, sizeof(msg), "%s err not_started\n", pfx);
            (void)eczas_hal_diag_write_line(msg);
            return;
        }
        size_t rem = s_patch_rx_expected - s_patch_rx_pos;
        int n = si4732_hex_decode(cli.data_hex, s_patch_rx_buf + s_patch_rx_pos, rem);
        if (n <= 0) {
            patch_rx_abort_locked();
            snprintf(msg, sizeof(msg), "%s err bad_hex\n", pfx);
            (void)eczas_hal_diag_write_line(msg);
            return;
        }
        s_patch_rx_pos += (size_t)n;
        snprintf(msg, sizeof(msg), "%s ok rx=%u/%u\n",
                 pfx, (unsigned)s_patch_rx_pos, (unsigned)s_patch_rx_expected);
        (void)eczas_hal_diag_write_line(msg);
        return;
    }
    if (cli.cmd == SI4732_PATCH_CLI_END) {
        if (!s_patch_rx_active || !s_patch_rx_buf || s_patch_rx_pos != s_patch_rx_expected ||
            s_patch_rx_slot != cli.slot) {
            patch_rx_abort_locked();
            snprintf(msg, sizeof(msg), "%s err len_mismatch\n", pfx);
            (void)eczas_hal_diag_write_line(msg);
            return;
        }
        if (!si4732_patch_validate(s_patch_rx_buf, s_patch_rx_pos, s_patch_rx_crc, true)) {
            patch_rx_abort_locked();
            snprintf(msg, sizeof(msg), "%s err crc_or_format\n", pfx);
            (void)eczas_hal_diag_write_line(msg);
            return;
        }
        /* M2: Hand off validated buffer to ats_ui_task for non-blocking NVS save & atomic swap */
        if (s_patch_commit_buf != NULL) {
            free(s_patch_commit_buf);
        }
        s_patch_commit_buf = s_patch_rx_buf;
        s_patch_commit_len = s_patch_rx_pos;
        s_patch_commit_crc = s_patch_rx_crc;
        s_patch_commit_slot = s_patch_rx_slot;
        s_patch_rx_buf = NULL;
        s_patch_rx_active = false;
        s_patch_rx_expected = 0u;
        s_patch_rx_pos = 0u;
        s_patch_clear_req = false;
        s_ui_redraw_req = true;
        return;
    }
}

static void handle_rot_cmd_locked(const char *arg)
{
    while (*arg == ' ' || *arg == '\t') {
        ++arg;
    }
    if (strncmp(arg, "180", 3) == 0 && (arg[3] == '\0' || isspace((unsigned char)arg[3]))) {
        s_ui.rotate_180 = true;
    } else if (arg[0] == '0' && (arg[1] == '\0' || isspace((unsigned char)arg[1]))) {
        s_ui.rotate_180 = false;
    } else {
        return;
    }
    s_ui.dirty_rotation = true;
    s_ui_redraw_req = true;
    prefs_mark_dirty_locked();
}

static void handle_cfg_reset_locked(void)
{
    bool keep_wifi = s_ui.wifi_on;
    bool keep_dnr = s_ui.dnr_on;
    bool keep_usb = s_ui.usb_audio_on;
    bool keep_ant_busy = s_ui.ant_tune_busy;
    prefs_clear_nvs();
    ats_ui_init(&s_ui);
    s_ui.ant_tune_busy = keep_ant_busy;
    if (s_patch_len > 0u) {
        s_ui.mode = ATS_MODE_ECZAS_SSB;
        s_ui.speaker_on = false;
    }
    s_ui.wifi_on = keep_wifi;
    s_ui.dnr_on = keep_dnr;
    s_ui.usb_audio_on = keep_usb;
    s_ui.usb_mode = (uint8_t)usb_dev_mode();
    s_ui.usb_custom_mask = usb_dev_custom_mask();
    __atomic_store_n(&s_enc_isr_half_step, s_ui.enc_half_step ? 1 : 0, __ATOMIC_RELAXED);
    s_prefs_dirty = false;
    s_ui_redraw_req = true;
    (void)eczas_hal_diag_write_line("CFG ok reset\n");
}

static const char *skip_ws(const char *p)
{
    while (*p == ' ' || *p == '\t') {
        ++p;
    }
    return p;
}

static void handle_antcap_cmd_locked(const char *arg)
{
    char msg[96];
    arg = skip_ws(arg);
    if (*arg == '\0' || *arg == '\r' || *arg == '\n') {
        snprintf(msg, sizeof(msg), "ANTCAP antcap=%u rd=%u busy=%d\n", (unsigned)s_ui.antcap,
                 (unsigned)s_tel.antcap_read, s_ui.ant_tune_busy ? 1 : 0);
        (void)eczas_hal_diag_write_line(msg);
        return;
    }
    if (s_ui.ant_tune_busy) {
        (void)eczas_hal_diag_write_line("ERR ANTCAP busy (ANT STOP first)\n");
        return;
    }
    long v = 0;
    if (ci_prefix(arg, "AUTO")) {
        v = 0;
    } else {
        char *end = NULL;
        v = strtol(arg, &end, 10);
        if (end == arg || (*end != '\0' && !isspace((unsigned char)*end)) ||
            v < 0 || v > (long)SI4732_ANTCAP_MAX) {
            (void)eczas_hal_diag_write_line("ERR ANTCAP range AUTO|0..6143\n");
            return;
        }
    }
    s_ui.antcap = (uint16_t)v;
    s_ui.dirty_radio = true;
    s_ui_redraw_req = true;
    prefs_mark_dirty_locked();
    snprintf(msg, sizeof(msg), "ANTCAP ok antcap=%u (%s)\n", (unsigned)s_ui.antcap,
             s_ui.antcap == 0u ? "AUTO" : "manual");
    (void)eczas_hal_diag_write_line(msg);
}

static void handle_loc_cmd_locked(const char *arg)
{
    char msg[96];
    char loc[8];
    double lat = 0.0, lon = 0.0;

    arg = skip_ws(arg);
    if (*arg == '\0' || *arg == '\r' || *arg == '\n') {
        if (eczas_cal_format_locator(s_ui.cal_lat_deg, s_ui.cal_lon_deg, loc, sizeof loc) != 0) {
            snprintf(loc, sizeof loc, "------");
        }
        snprintf(msg, sizeof(msg), "LOC loc=%s lat=%.4f lon=%.4f\n",
                 loc, s_ui.cal_lat_deg, s_ui.cal_lon_deg);
        (void)eczas_hal_diag_write_line(msg);
        return;
    }
    {
        char tok[8];
        size_t n = 0u;
        while (arg[n] != '\0' && arg[n] != '\r' && arg[n] != '\n' &&
               arg[n] != ' ' && arg[n] != '\t' && n + 1u < sizeof tok) {
            tok[n] = arg[n];
            n++;
        }
        tok[n] = 0;
        if (eczas_cal_parse_locator(tok, &lat, &lon) != 0) {
            (void)eczas_hal_diag_write_line("ERR LOC JO92AA\n");
            return;
        }
    }
    s_ui.cal_lat_deg = lat;
    s_ui.cal_lon_deg = lon;
    site_commit_locked();
    if (eczas_cal_format_locator(s_ui.cal_lat_deg, s_ui.cal_lon_deg, loc, sizeof loc) != 0) {
        snprintf(loc, sizeof loc, "------");
    }
    snprintf(msg, sizeof(msg), "LOC ok loc=%s lat=%.4f lon=%.4f\n",
             loc, s_ui.cal_lat_deg, s_ui.cal_lon_deg);
    (void)eczas_hal_diag_write_line(msg);
}

static void handle_lat_cmd_locked(const char *arg)
{
    char msg[64];
    double lat = 0.0;

    arg = skip_ws(arg);
    if (*arg == '\0' || *arg == '\r' || *arg == '\n') {
        snprintf(msg, sizeof(msg), "LAT lat=%.4f\n", s_ui.cal_lat_deg);
        (void)eczas_hal_diag_write_line(msg);
        return;
    }
    if (ats_site_parse_lat_arg(arg, &lat) != 0) {
        (void)eczas_hal_diag_write_line("ERR LAT 52,2418|52.2418\n");
        return;
    }
    s_ui.cal_lat_deg = lat;
    site_commit_locked();
    snprintf(msg, sizeof(msg), "LAT ok lat=%.4f\n", s_ui.cal_lat_deg);
    (void)eczas_hal_diag_write_line(msg);
}

static void handle_lon_cmd_locked(const char *arg)
{
    char msg[64];
    double lon = 0.0;

    arg = skip_ws(arg);
    if (*arg == '\0' || *arg == '\r' || *arg == '\n') {
        snprintf(msg, sizeof(msg), "LON lon=%.4f\n", s_ui.cal_lon_deg);
        (void)eczas_hal_diag_write_line(msg);
        return;
    }
    if (ats_site_parse_lon_arg(arg, &lon) != 0) {
        (void)eczas_hal_diag_write_line("ERR LON 21,0456|21.0456\n");
        return;
    }
    s_ui.cal_lon_deg = lon;
    site_commit_locked();
    snprintf(msg, sizeof(msg), "LON ok lon=%.4f\n", s_ui.cal_lon_deg);
    (void)eczas_hal_diag_write_line(msg);
}

static void handle_delay_cmd_locked(const char *arg)
{
    char msg[112];
    int32_t analog = 0, prop = 0;
    int have_prop = 0;

    arg = skip_ws(arg);
    if (*arg == '\0' || *arg == '\r' || *arg == '\n') {
        snprintf(msg, sizeof(msg), "DELAY analog=%ld prop=%ld prop_ns=%lld auto=%d\n",
                 (long)s_ui.cal_analog_us, (long)s_ui.cal_prop_us,
                 (long long)s_site.prop_delay_ns, s_ui.cal_prop_auto ? 1 : 0);
        (void)eczas_hal_diag_write_line(msg);
        return;
    }
    if (ats_site_parse_delay_arg(arg, &analog, &prop, &have_prop) != 0) {
        (void)eczas_hal_diag_write_line("ERR DELAY <analog_us> [prop_us|AUTO]\n");
        return;
    }
    s_ui.cal_analog_us = analog;
    if (have_prop == 2) {
        s_ui.cal_prop_auto = true;
    } else if (have_prop == 1) {
        s_ui.cal_prop_us = prop;
        s_ui.cal_prop_auto = false;
    }
    site_commit_locked();
    snprintf(msg, sizeof(msg), "DELAY ok analog=%ld prop=%ld auto=%d\n",
             (long)s_ui.cal_analog_us, (long)s_ui.cal_prop_us, s_ui.cal_prop_auto ? 1 : 0);
    (void)eczas_hal_diag_write_line(msg);
}

static float chip_temp_c(void)
{
    float temp_c = 0.0f;

    if (!s_temp_ready) {
        temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
        if (temperature_sensor_install(&cfg, &s_temp) != ESP_OK) {
            return NAN;
        }
        if (temperature_sensor_enable(s_temp) != ESP_OK) {
            return NAN;
        }
        s_temp_ready = true;
    }
    if (temperature_sensor_get_celsius(s_temp, &temp_c) != ESP_OK) {
        return NAN;
    }
    return temp_c;
}

static void handle_ppm_cmd_locked(void)
{
    char msg[192];

    snprintf(msg, sizeof(msg),
             "PPM ppm=%+.3f +/-%.3f si=%+.3f si_unc=unmeasured loop_phase_ns=%lld src=%s age_s=%lld\n",
             (double)s_ppm, (double)s_ppm_unc, (double)s_si_ppm,
             (long long)s_loop_phase_ns,
             s_time_src[0] ? s_time_src : "unset",
             (long long)s_sync_age_s);
    (void)eczas_hal_diag_write_line(msg);
}

static void emit_csv_locked(void)
{
    char msg[280];
    float temp_c = chip_temp_c();
    const char *loop = s_tel.fix_ok ? "fix" : (s_tel.frame_sync ? "sync" : "search");

    s_csv_sample++;
    if (temp_c == temp_c) {
        snprintf(msg, sizeof(msg),
                 "CSV,sample=%lu,local_ns=%lld,loop_phase_ns=%lld,ppm=%+.3f,si=%+.3f,temp_c=%.1f,cnr_db=%+.1f,loop=%s,patch_crc=%08lX,am_patch_crc=%08lX\n",
                 (unsigned long)s_csv_sample, (long long)s_local_ns,
                 (long long)s_loop_phase_ns, (double)s_ppm, (double)s_si_ppm,
                 (double)temp_c, (double)s_tel.cnr_db, loop,
                 (unsigned long)s_patch_crc, (unsigned long)s_am_patch_crc);
    } else {
        snprintf(msg, sizeof(msg),
                 "CSV,sample=%lu,local_ns=%lld,loop_phase_ns=%lld,ppm=%+.3f,si=%+.3f,temp_c=nan,cnr_db=%+.1f,loop=%s,patch_crc=%08lX,am_patch_crc=%08lX\n",
                 (unsigned long)s_csv_sample, (long long)s_local_ns,
                 (long long)s_loop_phase_ns, (double)s_ppm, (double)s_si_ppm,
                 (double)s_tel.cnr_db, loop,
                 (unsigned long)s_patch_crc, (unsigned long)s_am_patch_crc);
    }
    (void)eczas_hal_diag_write_line(msg);
}

static void handle_log_cmd_locked(const char *arg)
{
    arg = skip_ws(arg);
    if (*arg == '\0' || *arg == '\r' || *arg == '\n') {
        emit_csv_locked();
        return;
    }
    if (ci_prefix(arg, "ON")) {
        s_log_csv = true;
        (void)eczas_hal_diag_write_line("LOG ok on\n");
        return;
    }
    if (ci_prefix(arg, "OFF")) {
        s_log_csv = false;
        (void)eczas_hal_diag_write_line("LOG ok off\n");
        return;
    }
    (void)eczas_hal_diag_write_line("ERR LOG [ON|OFF]\n");
}

static void handle_ground_cmd_locked(const char *arg)
{
    char msg[96];
    char *end = NULL;
    long ns;
    long unc = -1;

    arg = skip_ws(arg);
    if (*arg == '\0' || *arg == '\r' || *arg == '\n') {
        if (s_site.ground_unc_ns < 0) {
            snprintf(msg, sizeof(msg), "GROUND ns=%ld unc=unmeasured\n",
                     (long)s_site.ground_ns);
        } else {
            snprintf(msg, sizeof(msg), "GROUND ns=%ld unc_ns=%ld\n",
                     (long)s_site.ground_ns, (long)s_site.ground_unc_ns);
        }
        (void)eczas_hal_diag_write_line(msg);
        return;
    }
    ns = strtol(arg, &end, 10);
    if (end == arg || ns < 0 || ns > (long)ECZAS_CAL_DELAY_MAX_US * 1000L) {
        (void)eczas_hal_diag_write_line("ERR GROUND <ns> [unc_ns]\n");
        return;
    }
    arg = skip_ws(end);
    if (*arg != '\0' && *arg != '\r' && *arg != '\n') {
        unc = strtol(arg, &end, 10);
        if (end == arg || unc < 0) {
            (void)eczas_hal_diag_write_line("ERR GROUND <ns> [unc_ns]\n");
            return;
        }
        arg = skip_ws(end);
        if (*arg != '\0' && *arg != '\r' && *arg != '\n') {
            (void)eczas_hal_diag_write_line("ERR GROUND <ns> [unc_ns]\n");
            return;
        }
    }
    s_site.ground_ns = (int32_t)ns;
    s_site.ground_unc_ns = (int32_t)unc;
    site_commit_locked();
    snprintf(msg, sizeof(msg), "GROUND ok ns=%ld\n", (long)s_site.ground_ns);
    (void)eczas_hal_diag_write_line(msg);
}

/* LANG PL|EN|ZH: LCD language (saved in NVS prefs v4); bare LANG reports it. */
static void handle_lang_cmd_locked(const char *arg)
{
    char msg[48];
    ats_lang_t lang;
    arg = skip_ws(arg);
    if (*arg == '\0' || *arg == '\r' || *arg == '\n') {
        snprintf(msg, sizeof(msg), "LANG lang=%s\n", ats_lang_token((ats_lang_t)s_ui.lang));
        (void)eczas_hal_diag_write_line(msg);
        return;
    }
    if (!ats_lang_parse(arg, &lang)) {
        (void)eczas_hal_diag_write_line("ERR LANG PL|EN|ZH\n");
        return;
    }
    if (s_ui.lang != (uint8_t)lang) {
        s_ui.lang = (uint8_t)lang;
        /* A draft shown in the old language is dropped with it */
        s_ui.menu_editing = false;
        s_ui.eczas_editing = false;
        s_ui.cal_editing = false;
        s_ui_redraw_req = true;
        prefs_mark_dirty_locked();
    }
    snprintf(msg, sizeof(msg), "LANG ok lang=%s\n", ats_lang_token(lang));
    (void)eczas_hal_diag_write_line(msg);
}

static void handle_ant_cmd_locked(const char *arg)
{
    char msg[96];
    arg = skip_ws(arg);
    if (ci_prefix(arg, "TUNE")) {
        const char *opt = skip_ws(arg + 4);
        s_ant_req = (toupper((unsigned char)*opt) == 'V') ? (uint8_t)ANT_REQ_TUNE_VERBOSE
                                                           : (uint8_t)ANT_REQ_TUNE;
    } else if (ci_prefix(arg, "STOP") || ci_prefix(arg, "CANCEL")) {
        s_ant_req = (uint8_t)ANT_REQ_CANCEL;
    } else if (ci_prefix(arg, "SWEEP")) {
        unsigned lo = 0u, hi = 0u, step = 0u, settle = 0u; /* 0 = AM/SSB default */
        int n = sscanf(arg + 5, "%u %u %u %u", &lo, &hi, &step, &settle);
        if (n < 3 || lo < 1u || hi > SI4732_ANTCAP_MAX || lo > hi || step < 1u || settle > 5000u) {
            (void)eczas_hal_diag_write_line("ERR ANT SWEEP <lo 1..6143> <hi> <step> [settle_ms]\n");
            return;
        }
        s_ant_sweep_lo = (uint16_t)lo;
        s_ant_sweep_hi = (uint16_t)hi;
        s_ant_sweep_step = (uint16_t)step;
        s_ant_sweep_settle = (uint16_t)settle;
        s_ant_req = (uint8_t)ANT_REQ_SWEEP;
    } else {
        snprintf(msg, sizeof(msg), "ANT status busy=%d antcap=%u rd=%u pct=%u\n",
                 s_ui.ant_tune_busy ? 1 : 0, (unsigned)s_ui.antcap,
                 (unsigned)s_tel.antcap_read, (unsigned)s_tel.ant_tune_pct);
        (void)eczas_hal_diag_write_line(msg);
    }
}

int ats_mini_handle_cmd(const char *raw_line)
{
    if (!raw_line || !s_lock) {
        return 0;
    }
    while (*raw_line == ' ' || *raw_line == '\t') {
        ++raw_line;
    }
    if (ci_prefix(raw_line, "ATS")) {
        ats_mini_emit_telemetry();
        return 1;
    }
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) != pdTRUE) {
        return 0;
    }
    int handled = 0;
    if (ci_prefix(raw_line, "PATCH ") || ci_prefix(raw_line, "PATCH\t")) {
        handle_patch_cmd(raw_line);
        handled = 1;
    } else if (ci_prefix(raw_line, "CFG RESET")) {
        handle_cfg_reset_locked();
        handled = 1;
    } else if (ci_prefix(raw_line, "ROT ")) {
        handle_rot_cmd_locked(raw_line + 4);
        handled = 1;
    } else if (ci_prefix(raw_line, "ANTCAP") &&
               (raw_line[6] == '\0' || isspace((unsigned char)raw_line[6]))) {
        handle_antcap_cmd_locked(raw_line + 6);
        handled = 1;
    } else if (ci_prefix(raw_line, "LANG") &&
               (raw_line[4] == '\0' || isspace((unsigned char)raw_line[4]))) {
        handle_lang_cmd_locked(raw_line + 4);
        handled = 1;
    } else if (ci_prefix(raw_line, "LOC") &&
               (raw_line[3] == '\0' || isspace((unsigned char)raw_line[3]))) {
        handle_loc_cmd_locked(raw_line + 3);
        handled = 1;
    } else if (ci_prefix(raw_line, "LAT") &&
               (raw_line[3] == '\0' || isspace((unsigned char)raw_line[3]))) {
        handle_lat_cmd_locked(raw_line + 3);
        handled = 1;
    } else if (ci_prefix(raw_line, "LON") &&
               (raw_line[3] == '\0' || isspace((unsigned char)raw_line[3]))) {
        handle_lon_cmd_locked(raw_line + 3);
        handled = 1;
    } else if (ci_prefix(raw_line, "DELAY") &&
               (raw_line[5] == '\0' || isspace((unsigned char)raw_line[5]))) {
        handle_delay_cmd_locked(raw_line + 5);
        handled = 1;
    } else if (ci_prefix(raw_line, "PPM") &&
               (raw_line[3] == '\0' || isspace((unsigned char)raw_line[3]))) {
        handle_ppm_cmd_locked();
        handled = 1;
    } else if (ci_prefix(raw_line, "LOG") &&
               (raw_line[3] == '\0' || isspace((unsigned char)raw_line[3]))) {
        handle_log_cmd_locked(raw_line + 3);
        handled = 1;
    } else if (ci_prefix(raw_line, "GROUND") &&
               (raw_line[6] == '\0' || isspace((unsigned char)raw_line[6]))) {
        handle_ground_cmd_locked(raw_line + 6);
        handled = 1;
    } else if (ci_prefix(raw_line, "ANT") &&
               (raw_line[3] == '\0' || isspace((unsigned char)raw_line[3]))) {
        handle_ant_cmd_locked(raw_line + 3);
        handled = 1;
    } else if (ci_prefix(raw_line, "RADIO MODE ")) {
        const char *m = raw_line + 11;
        if (ci_prefix(m, "SSB") || ci_prefix(m, "ECZAS")) {
            s_ui.mode = ATS_MODE_ECZAS_SSB;
            s_ui.speaker_on = false;
        } else if (ci_prefix(m, "AM")) {
            s_ui.mode = ATS_MODE_JEDYNKA_AM;
        } else if (ci_prefix(m, "LW")) {
            s_ui.mode = ATS_MODE_LW_TUNE;
        }
        s_ui.dirty_radio = true;
        s_ui_redraw_req = true;
        prefs_mark_dirty_locked();
        handled = 1;
    } else if (ci_prefix(raw_line, "RADIO ECZAS")) {
        s_ui.mode = ATS_MODE_ECZAS_SSB;
        s_ui.speaker_on = false;
        s_ui.dirty_radio = true;
        s_ui_redraw_req = true;
        prefs_mark_dirty_locked();
        handled = 1;
    } else if (ci_prefix(raw_line, "RADIO AM")) {
        s_ui.mode = ATS_MODE_JEDYNKA_AM;
        s_ui.dirty_radio = true;
        s_ui_redraw_req = true;
        prefs_mark_dirty_locked();
        handled = 1;
    } else if (ci_prefix(raw_line, "RADIO LW ")) {
        int f = atoi(raw_line + 9);
        if (f >= 153 && f <= 279) {
            s_ui.lw_freq_khz = (uint16_t)f;
        }
        s_ui.mode = ATS_MODE_LW_TUNE;
        s_ui.dirty_radio = true;
        s_ui_redraw_req = true;
        prefs_mark_dirty_locked();
        handled = 1;
    } else if (ci_prefix(raw_line, "RADIO FREQ ")) {
        int f = atoi(raw_line + 11);
        if (f >= 153 && f <= 279) {
            s_ui.lw_freq_khz = (uint16_t)f;
            s_ui.mode = ATS_MODE_LW_TUNE;
            s_ui.dirty_radio = true;
            s_ui_redraw_req = true;
            prefs_mark_dirty_locked();
        }
        handled = 1;
    } else if (ci_prefix(raw_line, "BFO ")) {
        int b = atoi(raw_line + 4);
        if (b < SI4732_BFO_MIN_HZ) b = SI4732_BFO_MIN_HZ;
        if (b > SI4732_BFO_MAX_HZ) b = SI4732_BFO_MAX_HZ;
        s_ui.bfo_hz = (int16_t)b;
        s_ui.dirty_radio = true;
        s_ui_redraw_req = true;
        prefs_mark_dirty_locked();
        handled = 1;
    } else if (ci_prefix(raw_line, "VOL ")) {
        int v = atoi(raw_line + 4);
        if (v < 0) v = 0;
        if (v > (int)SI4732_VOL_MAX) v = (int)SI4732_VOL_MAX;
        s_ui.volume = (uint8_t)v;
        s_ui.dirty_radio = true;
        s_ui_redraw_req = true;
        prefs_mark_dirty_locked();
        handled = 1;
    } else if (ci_prefix(raw_line, "SPK ")) {
        s_ui.speaker_on = ci_prefix(raw_line + 4, "ON") || raw_line[4] == '1';
        s_ui.dirty_radio = true;
        s_ui_redraw_req = true;
        prefs_mark_dirty_locked();
        handled = 1;
    } else if (ci_prefix(raw_line, "BL ")) {
        int bl = atoi(raw_line + 3);
        if (bl < 10) bl = 10;
        if (bl > 100) bl = 100;
        s_ui.backlight_pct = (uint8_t)bl;
        s_ui.dirty_backlight = true;
        s_ui_redraw_req = true;
        prefs_mark_dirty_locked();
        handled = 1;
    } else if (ci_prefix(raw_line, "VIEW ")) {
        const char *v = raw_line + 5;
        /* Leaving the current screen discards any unconfirmed draft value */
        s_ui.menu_editing = false;
        s_ui.eczas_editing = false;
        s_ui.cal_editing = false;
        if (ci_prefix(v, "RADIO")) {
            s_ui.view = ATS_VIEW_RADIO;
            s_ui.prev_view = ATS_VIEW_RADIO;
        } else if (ci_prefix(v, "ANT") || ci_prefix(v, "DIAG")) {
            s_ui.view = ATS_VIEW_ANTENNA;
            s_ui.prev_view = ATS_VIEW_ANTENNA;
        } else if (ci_prefix(v, "ECZAS")) {
            s_ui.view = ATS_VIEW_ECZAS_TAB;
        } else if (ci_prefix(v, "MENU")) {
            s_ui.view = ATS_VIEW_MENU;
        } else if (ci_prefix(v, "CAL")) {
            s_ui.view = ATS_VIEW_CAL;
        } else {
            s_ui.view = ATS_VIEW_CLOCK;
            s_ui.prev_view = ATS_VIEW_CLOCK;
        }
        s_ui_redraw_req = true;
        handled = 1;
    }
    xSemaphoreGive(s_lock);
    if (handled) {
        ats_mini_emit_telemetry();
    }
    return handled;
}

static void ant_set_progress(uint8_t pct)
{
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
        if (s_tel.ant_tune_pct != pct) {
            s_tel.ant_tune_pct = pct;
            s_ui_redraw_req = true;
        }
        xSemaphoreGive(s_lock);
    }
}

static void ant_start(ant_exec_t *a, uint8_t req, const ats_ui_state_t *ui, uint16_t lo, uint16_t hi,
                      uint16_t step, uint16_t settle_ms)
{
    char msg[128];
    memset(a, 0, sizeof(*a));
    if (!ats_si4732_is_ok()) {
        (void)eczas_hal_diag_write_line("ERR ANT TUNE si4732_not_ready\n");
        return;
    }
    bool ssb = ats_si4732_is_ssb_active();
    if (req == (uint8_t)ANT_REQ_SWEEP) {
        ats_ant_tune_begin_sweep(&a->plan, lo, hi, step);
    } else {
        ats_ant_tune_begin(&a->plan, ssb);
    }
    a->active = true;
    a->verbose = (req != (uint8_t)ANT_REQ_TUNE);
    a->settle_ms = (req == (uint8_t)ANT_REQ_SWEEP && settle_ms != 0u) ? settle_ms
                   : (ssb ? (uint16_t)ATS_ANT_SSB_SETTLE_MS : (uint16_t)ATS_ANT_AM_SETTLE_MS);
    a->mode = ui->mode;
    a->freq = ats_ui_tuned_freq_khz(ui, ats_si4732_is_ssb_active());
    a->start_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
    a->next_ms = a->start_ms;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
        s_ui.ant_tune_busy = true;
        s_tel.ant_tune_pct = 0u;
        s_tel.ant_res = (uint8_t)ATS_ANT_RES_NONE;
        s_ui_redraw_req = true;
        xSemaphoreGive(s_lock);
    }
    snprintf(msg, sizeof(msg), "ANT %s start mode=%s freq=%u %s pts=%u settle_ms=%u antcap=%u\n",
             req == (uint8_t)ANT_REQ_SWEEP ? "SWEEP" : "TUNE", ats_mode_name(a->mode),
             (unsigned)a->freq, ssb ? "ssb" : "am", (unsigned)a->plan.total_pts,
             (unsigned)a->settle_ms, (unsigned)ui->antcap);
    (void)eczas_hal_diag_write_line(msg);
}

static uint8_t avg_db(uint16_t sum, uint32_t n)
{
    return (uint8_t)((sum + n / 2u) / n);
}

static void ant_finish(ant_exec_t *a, ats_ant_result_t res)
{
    char msg[200];
    uint32_t ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS) - a->start_ms;
    bool sweep = a->plan.sweep_only;
    uint16_t cap = a->plan.result_cap;
    const uint32_t n1 = ATS_ANT_SAMPLES;
    const uint32_t nv = ATS_ANT_SAMPLES * ATS_ANT_VERIFY_ROUNDS;
    if (res == ATS_ANT_RES_NONE) {
        res = (sweep || cap == 0u) ? ATS_ANT_RES_AUTO : ATS_ANT_RES_MANUAL;
    }
    a->active = false;
    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
        s_ui.ant_tune_busy = false;
        s_tel.ant_tune_pct = 0u;
        if (!sweep) {
            if (res == ATS_ANT_RES_MANUAL || res == ATS_ANT_RES_AUTO) {
                s_ui.antcap = (res == ATS_ANT_RES_MANUAL) ? cap : 0u;
                prefs_mark_dirty_locked();
            }
            s_tel.ant_res = (uint8_t)res;
            s_tel.ant_res_cap = (res == ATS_ANT_RES_MANUAL) ? cap : 0u;
            s_tel.ant_res_rssi = avg_db(res == ATS_ANT_RES_MANUAL ? a->plan.v_best_rssi_sum
                                                                  : a->plan.v_auto_rssi_sum, nv);
            s_tel.ant_res_snr = avg_db(res == ATS_ANT_RES_MANUAL ? a->plan.v_best_snr_sum
                                                                 : a->plan.v_auto_snr_sum, nv);
            s_tel.ant_auto_rssi = avg_db(a->plan.v_auto_rssi_sum, nv);
            s_tel.ant_auto_snr = avg_db(a->plan.v_auto_snr_sum, nv);
        }
        /* Re-tune to the chosen (or restored) ANTCAP through the normal apply path */
        s_ui.dirty_radio = true;
        s_ui_redraw_req = true;
        xSemaphoreGive(s_lock);
    }
    if (res == ATS_ANT_RES_CANCEL || res == ATS_ANT_RES_FAIL) {
        snprintf(msg, sizeof(msg), "ANT %s %s after %u/%u pts (%lu ms), previous antcap restored\n",
                 sweep ? "SWEEP" : "TUNE", res == ATS_ANT_RES_FAIL ? "err si4732" : "cancelled",
                 (unsigned)a->plan.done_pts, (unsigned)a->plan.total_pts, (unsigned long)ms);
    } else if (sweep) {
        snprintf(msg, sizeof(msg), "ANT SWEEP done best_antcap=%u rssi=%u snr=%u pts=%u ms=%lu\n",
                 (unsigned)a->plan.best_cap, (unsigned)avg_db(a->plan.best_rssi_sum, n1),
                 (unsigned)avg_db(a->plan.best_snr_sum, n1), (unsigned)a->plan.done_pts, (unsigned long)ms);
    } else {
        snprintf(msg, sizeof(msg),
                 "ANT TUNE done best_antcap=%u rssi=%u snr=%u (auto_rssi=%u auto_snr=%u auto_rd=%u) "
                 "-> %s%s%u pts=%u ms=%lu\n",
                 (unsigned)a->plan.best_cap, (unsigned)avg_db(a->plan.v_best_rssi_sum, nv),
                 (unsigned)avg_db(a->plan.v_best_snr_sum, nv), (unsigned)avg_db(a->plan.v_auto_rssi_sum, nv),
                 (unsigned)avg_db(a->plan.v_auto_snr_sum, nv), (unsigned)a->auto_rd,
                 res == ATS_ANT_RES_MANUAL ? "antcap=" : "AUTO kept",
                 res == ATS_ANT_RES_MANUAL ? "" : " rd=",
                 res == ATS_ANT_RES_MANUAL ? (unsigned)cap : (unsigned)a->auto_rd,
                 (unsigned)a->plan.done_pts, (unsigned long)ms);
    }
    (void)eczas_hal_diag_write_line(msg);
}

/* One non-blocking scan step per ats_ui_task loop: tune a point, then sample. */
static void ant_step(ant_exec_t *a)
{
    char msg[112];
    uint32_t now = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
    if (!a->active || (int32_t)(now - a->next_ms) < 0) {
        return;
    }
    if (!a->tuned) {
        uint16_t rd = 0u;
        if (ats_si4732_tune_antcap(a->plan.cap, &rd) != 0) {
            ant_finish(a, ATS_ANT_RES_FAIL);
            return;
        }
        a->point_rd = rd;
        if (a->plan.cap == SI4732_ANTCAP_AUTO) {
            a->auto_rd = rd;
        }
        a->tuned = true;
        a->samples = 0u;
        a->rssi_sum = 0u;
        a->snr_sum = 0u;
        a->next_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS) + a->settle_ms;
        return;
    }
    si4732_rsq_t rsq;
    if (!ats_si4732_poll_rsq(&rsq)) {
        if (++a->rsq_errors >= ANT_MAX_RSQ_ERRORS) {
            ant_finish(a, ATS_ANT_RES_FAIL);
        } else {
            a->next_ms = now + ANT_SAMPLE_GAP_MS;
        }
        return;
    }
    a->rsq_errors = 0u;
    a->rssi_sum = (uint16_t)(a->rssi_sum + rsq.rssi_dbuv);
    a->snr_sum = (uint16_t)(a->snr_sum + rsq.snr_db);
    if (++a->samples < ATS_ANT_SAMPLES) {
        a->next_ms = now + ANT_SAMPLE_GAP_MS;
        return;
    }
    if (a->verbose) {
        snprintf(msg, sizeof(msg), "ANT PT ph=%u cap=%u rd=%u rssi=%u.%02u snr=%u.%02u\n",
                 (unsigned)a->plan.phase, (unsigned)a->plan.cap, (unsigned)a->point_rd,
                 (unsigned)(a->rssi_sum / ATS_ANT_SAMPLES), (unsigned)((a->rssi_sum % ATS_ANT_SAMPLES) * 25u),
                 (unsigned)(a->snr_sum / ATS_ANT_SAMPLES), (unsigned)((a->snr_sum % ATS_ANT_SAMPLES) * 25u));
        (void)eczas_hal_diag_write_line(msg);
    }
    a->tuned = false;
    a->next_ms = now;
    if (ats_ant_tune_feed(&a->plan, a->rssi_sum, a->snr_sum)) {
        ant_finish(a, ATS_ANT_RES_NONE);
    } else {
        ant_set_progress(ats_ant_tune_progress_pct(&a->plan));
    }
}

static void ats_ui_task(void *arg)
{
    (void)arg;
    uint32_t last_lcd_ms = 0u;
    uint32_t last_rsq_ms = 0u;
    uint32_t last_bat_ms = 0u;
    uint32_t last_tel_ms = 0u;
    ant_exec_t ant;
    memset(&ant, 0, sizeof(ant));

    for (;;) {
        uint32_t now_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
        int32_t isr_steps = __atomic_exchange_n(&s_enc_isr_steps, 0, __ATOMIC_ACQ_REL);
        if (isr_steps > 16) isr_steps = 16;
        if (isr_steps < -16) isr_steps = -16;
        ats_btn_event_t bev = ats_encoder_update_btn(&s_enc,
                                                     gpio_get_level((gpio_num_t)ATS_PIN_ENC_SW) == 0,
                                                     now_ms);

        bool do_radio = false;
        bool do_bl = false;
        bool do_rot = false;
        bool do_draw = false;
        bool do_save_prefs = false;
        bool do_save_site = false;
        bool do_patch_clear = false;
        si4732_patch_slot_t clear_slot = SI4732_PATCH_SLOT_SSB;
        bool do_bootloader = false;
        uint8_t ant_req = (uint8_t)ANT_REQ_NONE;
        uint16_t sweep_lo = 0u, sweep_hi = 0u, sweep_step = 0u, sweep_settle = 0u;
        int do_usb_mode = -1;
        uint8_t do_usb_mask = USB_CUST_DEFAULT;
        uint8_t *commit_buf = NULL;
        size_t commit_len = 0u;
        uint32_t commit_crc = 0u;
        si4732_patch_slot_t commit_slot = SI4732_PATCH_SLOT_SSB;
        ats_ui_state_t ui_snap;
        ats_ui_telemetry_t tel_snap;

        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(10)) == pdTRUE) {
            now_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
            if (isr_steps != 0) {
                int8_t dir = (isr_steps > 0) ? 1 : -1;
                int32_t cnt = (isr_steps > 0) ? isr_steps : -isr_steps;
                for (int32_t k = 0; k < cnt; ++k) {
                    (void)ats_ui_on_rotate(&s_ui, dir);
                }
                s_ui_redraw_req = true;
            }
            if (bev != ATS_BTN_NONE) {
                (void)ats_ui_on_button(&s_ui, bev);
                s_ui_redraw_req = true;
            }
            uint32_t acts = ats_ui_take_actions(&s_ui);
            if ((acts & (uint32_t)ATS_ACT_WIFI_TOGGLE) != 0u) {
                s_ctrl_req.has_wifi_req = true;
                s_ctrl_req.wifi_on = s_ui.wifi_on;
            }
            if ((acts & (uint32_t)ATS_ACT_DNR_TOGGLE) != 0u) {
                s_ctrl_req.has_dnr_req = true;
                s_ctrl_req.dnr_on = s_ui.dnr_on;
            }
            if ((acts & (uint32_t)ATS_ACT_USB_MODE_APPLY) != 0u) {
                do_usb_mode = (int)s_ui.usb_mode;
                do_usb_mask = s_ui.usb_custom_mask;
            }
            if ((acts & (uint32_t)ATS_ACT_BOOTLOADER) != 0u) {
                do_bootloader = true;
            }
            if ((acts & (uint32_t)ATS_ACT_ANT_TUNE) != 0u) {
                ant_req = ant.active ? (uint8_t)ANT_REQ_CANCEL : (uint8_t)ANT_REQ_TUNE;
            } else if (s_ant_req != (uint8_t)ANT_REQ_NONE) {
                ant_req = s_ant_req;
                sweep_lo = s_ant_sweep_lo;
                sweep_hi = s_ant_sweep_hi;
                sweep_step = s_ant_sweep_step;
                sweep_settle = s_ant_sweep_settle;
            }
            s_ant_req = (uint8_t)ANT_REQ_NONE;
            /* Reboot pending (LCD, CLI, 1200 baud, patch auto-switch): show the notice */
            {
                usb_dev_reboot_t rb = usb_dev_pending_reboot();
                uint8_t want = (rb == USB_DEV_REBOOT_BOOTLOADER) ? (uint8_t)ATS_USB_REBOOT_BOOTLOADER :
                               (rb == USB_DEV_REBOOT_MODE)       ? (uint8_t)ATS_USB_REBOOT_MODE :
                                                                   (uint8_t)ATS_USB_REBOOT_NONE;
                if (s_tel.usb_reboot != want) {
                    s_tel.usb_reboot = want;
                    if (rb == USB_DEV_REBOOT_MODE) {
                        s_ui.usb_mode = (uint8_t)usb_dev_pending_mode();
                        s_ui.usb_custom_mask = usb_dev_pending_custom_mask();
                    }
                    s_ui_redraw_req = true;
                }
            }
            if ((acts & (uint32_t)ATS_ACT_ENCODER_APPLY) != 0u) {
                __atomic_store_n(&s_enc_isr_half_step, s_ui.enc_half_step ? 1 : 0, __ATOMIC_RELAXED);
            }
            if ((acts & (uint32_t)(ATS_ACT_RADIO_APPLY | ATS_ACT_BACKLIGHT_APPLY |
                                   ATS_ACT_ROTATION_APPLY | ATS_ACT_MODE_CHANGED |
                                   ATS_ACT_SPEAKER_TOGGLE | ATS_ACT_ENCODER_APPLY |
                                   ATS_ACT_LANG_APPLY)) != 0u) {
                s_prefs_dirty = true;
                s_prefs_dirty_since_ms = now_ms;
            }
            if ((acts & (uint32_t)ATS_ACT_CAL_APPLY) != 0u || s_ui.dirty_cal) {
                site_commit_locked();
                s_ui.dirty_cal = false;
            }
            /* M2: Pick up deferred NVS patch commit / clear work to execute outside s_lock */
            if (s_patch_clear_req) {
                do_patch_clear = true;
                clear_slot = s_patch_clear_slot;
                s_patch_clear_req = false;
            } else if (s_patch_commit_buf != NULL) {
                commit_buf = s_patch_commit_buf;
                commit_len = s_patch_commit_len;
                commit_crc = s_patch_commit_crc;
                commit_slot = s_patch_commit_slot;
                s_patch_commit_buf = NULL;
                s_patch_commit_len = 0u;
                s_patch_commit_crc = 0u;
            }
            do_radio = s_ui.dirty_radio;
            do_bl = s_ui.dirty_backlight;
            do_rot = s_ui.dirty_rotation;
            s_ui.dirty_radio = false;
            s_ui.dirty_backlight = false;
            s_ui.dirty_rotation = false;
            if (s_prefs_dirty && (uint32_t)(now_ms - s_prefs_dirty_since_ms) >= PREFS_DEBOUNCE_MS) {
                do_save_prefs = true;
                s_prefs_dirty = false;
            }
            if (s_site_dirty) {
                do_save_site = true;
                s_site_dirty = false;
            }
            if (s_ui_redraw_req || do_rot || (uint32_t)(now_ms - last_lcd_ms) >= 200u) {
                do_draw = true;
                s_ui_redraw_req = false;
            }
            s_tel.adc_rms_pct = (uint8_t)__atomic_load_n(&s_adc_rms_atomic, __ATOMIC_RELAXED);
            s_tel.si4732_ok = ats_si4732_is_ok();
            s_tel.ssb_active = ats_si4732_is_ssb_active();
            s_tel.am_patch_active = ats_si4732_is_am_patch_active();
            s_tel.patch_loaded = (s_patch_len > 0u);
            s_tel.am_patch_loaded = (s_am_patch_len > 0u);
            s_tel.patch_crc = s_patch_crc;
            s_tel.am_patch_crc = s_am_patch_crc;
            s_tel.patch_bytes = (uint32_t)s_patch_len;
            s_tel.am_patch_bytes = (uint32_t)s_am_patch_len;
            s_tel.antcap_read = ats_si4732_read_antcap();
            ui_snap = s_ui;
            tel_snap = s_tel;
            xSemaphoreGive(s_lock);
        } else {
            vTaskDelay(pdMS_TO_TICKS(2));
            continue;
        }
        __atomic_store_n(&s_radio_mode_atomic, (uint32_t)ui_snap.mode, __ATOMIC_RELAXED);

        if (do_usb_mode >= 0 || do_bootloader) {
            char msg[112];
            /* Keep radio/display prefs that are still inside the 3 s debounce. */
            (void)prefs_save_to_nvs(&ui_snap);
            s_prefs_dirty = false;
            if (do_bootloader) {
                (void)eczas_hal_diag_write_line(
                    "USB BOOTLOADER (LCD menu; ROM USB download mode, USB JTAG/serial 303A:1001)\n");
                usb_dev_request_bootloader(USB_REBOOT_DELAY_MS);
            } else if (usb_dev_request_config((eczas_usb_mode_t)do_usb_mode, do_usb_mask,
                                              USB_REBOOT_DELAY_MS) == 0) {
                snprintf(msg, sizeof(msg), "USB MODE %s mask=%u (LCD menu; rebooting)\n",
                         usb_mode_info((eczas_usb_mode_t)do_usb_mode)->cmd_name, (unsigned)do_usb_mask);
                (void)eczas_hal_diag_write_line(msg);
            } else {
                (void)eczas_hal_diag_write_line("ERR USB MODE nvs_write\n");
            }
        }

        if (do_patch_clear) {
            patch_clear_nvs(clear_slot);
            if (clear_slot == SI4732_PATCH_SLOT_AM) {
                s_am_patch_len = 0u;
                s_am_patch_crc = 0u;
            } else {
                s_patch_len = 0u;
                s_patch_crc = 0u;
            }
            if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
                if (clear_slot == SI4732_PATCH_SLOT_AM) {
                    s_tel.am_patch_loaded = false;
                    s_tel.am_patch_active = false;
                    s_tel.am_patch_crc = 0u;
                    s_tel.am_patch_bytes = 0u;
                } else {
                    s_tel.patch_loaded = false;
                    s_tel.patch_crc = 0u;
                    s_tel.patch_bytes = 0u;
                    if (s_ui.mode == ATS_MODE_ECZAS_SSB) {
                        s_ui.mode = ATS_MODE_JEDYNKA_AM;
                    }
                    prefs_mark_dirty_locked();
                }
                s_ui.dirty_radio = true;
                s_ui_redraw_req = true;
                ui_snap = s_ui;
                tel_snap = s_tel;
                xSemaphoreGive(s_lock);
            }
            do_radio = true;
        } else if (commit_buf != NULL) {
            bool saved = patch_save_to_nvs(commit_slot, commit_buf, commit_len, commit_crc);
            if (saved && commit_len <= SI4732_MAX_PATCH_BYTES) {
                if (commit_slot == SI4732_PATCH_SLOT_AM) {
                    s_am_patch_len = commit_len;
                    s_am_patch_crc = commit_crc;
                    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
                        s_tel.am_patch_loaded = true;
                        s_tel.am_patch_bytes = (uint32_t)commit_len;
                        s_ui.dirty_radio = true;
                        s_ui_redraw_req = true;
                        ui_snap = s_ui;
                        tel_snap = s_tel;
                        xSemaphoreGive(s_lock);
                    }
                    if (ui_snap.mode != ATS_MODE_ECZAS_SSB) {
                        (void)apply_si4732_with_patch(&ui_snap, commit_buf, commit_len,
                                                      SI4732_PATCH_SLOT_AM);
                        do_radio = false;
                    }
                    {
                        char saved[72];
                        snprintf(saved, sizeof saved, "PATCH AM ok saved bytes=%lu crc=%08lX\n",
                                 (unsigned long)commit_len, (unsigned long)commit_crc);
                        (void)eczas_hal_diag_write_line(saved);
                    }
                } else {
                    s_patch_len = commit_len;
                    s_patch_crc = commit_crc;
                    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(20)) == pdTRUE) {
                        s_tel.patch_loaded = true;
                        s_tel.patch_bytes = (uint32_t)commit_len;
                        s_ui.mode = ATS_MODE_ECZAS_SSB;
                        s_ui.speaker_on = false;
                        s_ui.dirty_radio = true;
                        s_ui_redraw_req = true;
                        prefs_mark_dirty_locked();
                        ui_snap = s_ui;
                        tel_snap = s_tel;
                        xSemaphoreGive(s_lock);
                    }
                    (void)apply_si4732_with_patch(&ui_snap, commit_buf, commit_len,
                                                  SI4732_PATCH_SLOT_SSB);
                    do_radio = false;
                    {
                        char saved[72];
                        snprintf(saved, sizeof saved, "PATCH ok saved_and_active bytes=%lu crc=%08lX\n",
                                 (unsigned long)commit_len, (unsigned long)commit_crc);
                        (void)eczas_hal_diag_write_line(saved);
                    }
                    /* Web Serial is no longer needed after a verified patch: Monitor
                     * switches itself to Plug & Play Zegar NTP (USB-NCM 192.168.7.1);
                     * Zegar NTP stays. Prefs (PCSK-225) are saved before reboot. */
                    eczas_usb_mode_t next = usb_mode_after_patch(usb_dev_mode(), true);
                    if (next != usb_dev_mode()) {
                        (void)prefs_save_to_nvs(&ui_snap);
                        s_prefs_dirty = false;
                        if (usb_dev_request_mode(next, USB_REBOOT_DELAY_MS) == 0) {
                            (void)eczas_hal_diag_write_line("USB MODE NTP (auto after patch; rebooting into USB-NCM " ECZAS_USB_NET_IP_STR ")\n");
                        } else {
                            (void)eczas_hal_diag_write_line("ERR USB MODE nvs_write\n");
                        }
                    }
                }
            } else {
                (void)eczas_hal_diag_write_line(commit_slot == SI4732_PATCH_SLOT_AM
                                                    ? "PATCH AM err nvs_write\n"
                                                    : "PATCH err nvs_write\n");
            }
            free(commit_buf);
        }

        if (ant_req == (uint8_t)ANT_REQ_CANCEL) {
            if (ant.active) {
                ant_finish(&ant, ATS_ANT_RES_CANCEL);
            }
        } else if (ant_req != (uint8_t)ANT_REQ_NONE) {
            if (ant.active) {
                (void)eczas_hal_diag_write_line("ERR ANT busy (ANT STOP cancels)\n");
            } else {
                ant_start(&ant, ant_req, &ui_snap, sweep_lo, sweep_hi, sweep_step, sweep_settle);
            }
        }
        if (do_radio && ant.active) {
            /* Mode/frequency change aborts the scan; volume/BFO/speaker keep the scan's ANTCAP */
            if (ui_snap.mode != ant.mode ||
                ats_ui_tuned_freq_khz(&ui_snap, ats_si4732_is_ssb_active()) != ant.freq) {
                ant_finish(&ant, ATS_ANT_RES_CANCEL);
            } else {
                ui_snap.antcap = ats_si4732_applied_antcap();
            }
        }
        if (do_radio) {
            (void)apply_si4732_with_patch(&ui_snap, NULL, 0u, SI4732_PATCH_SLOT_SSB);
        }
        ant_step(&ant);
        if (do_bl) {
            ats_lcd_set_backlight(ui_snap.backlight_pct);
        }
        if (do_rot) {
            ats_lcd_set_rotation(ui_snap.rotate_180);
        }
        if (do_save_prefs) {
            (void)prefs_save_to_nvs(&ui_snap);
        }
        if (do_save_site) {
            (void)site_save_to_nvs();
        }
        if ((uint32_t)(now_ms - last_rsq_ms) >= 500u) {
            si4732_rsq_t rsq;
            last_rsq_ms = now_ms;
            if (ats_si4732_poll_rsq(&rsq) &&
                xSemaphoreTake(s_lock, pdMS_TO_TICKS(10)) == pdTRUE) {
                s_tel.rssi_dbuv = rsq.rssi_dbuv;
                s_tel.snr_db = rsq.snr_db;
                xSemaphoreGive(s_lock);
            }
        }
        if ((uint32_t)(now_ms - last_bat_ms) >= 2000u) {
            uint16_t mv = 0u;
            bool usb = false;
            last_bat_ms = now_ms;
            vbat_sample(&mv, &usb);
            if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(10)) == pdTRUE) {
                s_tel.vbat_mv = mv;
                s_tel.usb_power = usb;
                xSemaphoreGive(s_lock);
            }
        }
        if (do_draw) {
            last_lcd_ms = now_ms;
            ats_lcd_draw_frame(&ui_snap, &tel_snap);
        }
        if ((uint32_t)(now_ms - last_tel_ms) >= 1000u) {
            last_tel_ms = now_ms;
            ats_mini_emit_telemetry();
        }
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}

bool ats_mini_boot_button_held(void)
{
    gpio_config_t io;
    int low = 0;

    memset(&io, 0, sizeof(io));
    io.pin_bit_mask = 1ULL << ATS_PIN_ENC_SW;
    io.mode = GPIO_MODE_INPUT;
    io.pull_up_en = GPIO_PULLUP_ENABLE;
    if (gpio_config(&io) != ESP_OK) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(5));
    for (int i = 0; i < 5; ++i) {
        low += (gpio_get_level((gpio_num_t)ATS_PIN_ENC_SW) == 0) ? 1 : 0;
        vTaskDelay(pdMS_TO_TICKS(4));
    }
    return low == 5;
}

ats_radio_mode_t ats_mini_get_radio_mode(void)
{
    return (ats_radio_mode_t)__atomic_load_n(&s_radio_mode_atomic, __ATOMIC_RELAXED);
}

int ats_mini_board_start(void)
{
    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        (void)nvs_flash_erase();
        (void)nvs_flash_init();
    }

    s_lock = xSemaphoreCreateMutex();
    if (!s_lock) {
        return -1;
    }

    ats_ui_init(&s_ui);
    memset(&s_tel, 0, sizeof(s_tel));
    patch_load_from_nvs();
    if (s_patch_len > 0u) {
        s_ui.mode = ATS_MODE_ECZAS_SSB;
        s_ui.speaker_on = false;
        s_tel.patch_loaded = true;
        s_tel.patch_bytes = (uint32_t)s_patch_len;
    }
    if (s_am_patch_len > 0u) {
        s_tel.am_patch_loaded = true;
        s_tel.am_patch_bytes = (uint32_t)s_am_patch_len;
    }
    (void)prefs_load_from_nvs();
    (void)site_load_from_nvs();
    site_to_ui_locked();
    s_site_apply_pending = true;
    /* Opt-in Wi-Fi, DNR, USB Audio are ALWAYS strictly OFF at boot */
    s_ui.wifi_on = false;
    s_ui.dnr_on = false;
    s_ui.usb_audio_on = false;
    s_ui.usb_mode = (uint8_t)usb_dev_mode();
    s_ui.usb_custom_mask = usb_dev_custom_mask();
    __atomic_store_n(&s_radio_mode_atomic, (uint32_t)s_ui.mode, __ATOMIC_RELAXED);

    /* Power on rail + SI4732 first so LCD LDO is active before LCD init */
    (void)ats_si4732_init();
    (void)ats_lcd_init();
    ats_lcd_set_backlight(s_ui.backlight_pct);
    ats_lcd_set_rotation(s_ui.rotate_180);
    snprintf(s_tel.panel_name, sizeof(s_tel.panel_name), "%s", ats_lcd_panel_name());
    s_tel.si4732_ok = ats_si4732_is_ok();

    encoder_gpio_init();
    vbat_adc_init();
    vbat_sample(&s_tel.vbat_mv, &s_tel.usb_power);

    (void)apply_si4732_with_patch(&s_ui, NULL, 0u, SI4732_PATCH_SLOT_SSB);
    s_tel.si4732_ok = ats_si4732_is_ok();
    s_tel.ssb_active = ats_si4732_is_ssb_active();
    s_ui.dirty_radio = false;
    s_ui.dirty_backlight = false;
    s_ui.dirty_rotation = false;
    (void)ats_ui_take_actions(&s_ui);
    ats_lcd_draw_frame(&s_ui, &s_tel);

    if (xTaskCreatePinnedToCore(ats_ui_task, "ats_ui", 8192, NULL, 6, NULL, 0) != pdPASS) {
        ESP_LOGE(TAG, "ats_ui task create failed");
        return -1;
    }
    ESP_LOGI(TAG, "ATS-Mini V4 board ready (panel=%s, si4732=%d, ssb_patch=%u B, am_patch=%u B)",
             s_tel.panel_name, s_tel.si4732_ok ? 1 : 0, (unsigned)s_patch_len,
             (unsigned)s_am_patch_len);
    return 0;
}

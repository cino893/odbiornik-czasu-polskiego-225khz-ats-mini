#ifndef ECZAS_ATS_MINI_BOARD_H
#define ECZAS_ATS_MINI_BOARD_H

#include "ats_mini_ui.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Verified ATS-Mini V4 encoder & battery GPIOs */
#define ATS_PIN_ENC_B     1
#define ATS_PIN_ENC_A     2
#define ATS_PIN_ENC_SW    21
#define ATS_PIN_VBAT_MON  4  /* ADC1_CH3 */

typedef struct {
    bool has_wifi_req;
    bool wifi_on;
    bool has_dnr_req;
    bool dnr_on;
} ats_board_ctrl_req_t;

/* Reads the persisted USB mode from usb_device.c (call after usb_dev_start). */
int ats_mini_board_start(void);
/* Encoder button (IO21) pressed at power-on -> USB mode falls back to Monitor. */
bool ats_mini_boot_button_held(void);
/* Lock-free copy of the SI4732 radio mode for the dsp task. */
ats_radio_mode_t ats_mini_get_radio_mode(void);
/* Last SI4732 RSQ reading (HTTP /api/status). */
void ats_mini_get_signal(uint8_t *rssi_dbuv, uint8_t *snr_db);
/* NVS patch slots for HTTP /api/status. Either pointer may be NULL. */
void ats_mini_get_patch_loaded(bool *ssb_loaded, bool *am_loaded);
/* CRC-32 of the loaded SSB and AM slots. Empty slots report 0. Either pointer may be NULL. */
void ats_mini_get_patch_crc(uint32_t *ssb_crc, uint32_t *am_crc);
/* Byte length of the loaded SSB and AM slots. Empty slots report 0. Either pointer may be NULL. */
void ats_mini_get_patch_len(size_t *ssb_len, size_t *am_len);
/* 1 when the SI4732 is currently running the user SSB patch. */
void ats_mini_get_ssb_patch_active(bool *active);
/* 1 when the SI4732 is currently running the user AM patch. */
void ats_mini_get_am_patch_active(bool *active);
void ats_mini_get_power(bool *usb_power, bool *si4732_ok, uint16_t *vbat_mv);
void ats_mini_update_adc_rms(uint8_t rms_pct);
void ats_mini_set_wifi_paused(bool paused);
/* xx:57 time-listen window state for the LCD (Wi-Fi paused, ADC2/IO11 listening). */
void ats_mini_set_sync_state(bool window_active, uint16_t rem_s, bool auto_on);
void ats_mini_update_time(int64_t posix_us, bool has_fix, bool frame_sync, float cnr_db, float f_if_hz);
bool ats_mini_poll_ctrl_req(ats_board_ctrl_req_t *out);
void ats_mini_sync_system_state(ats_wifi_state_t wifi_state,
                                const char *ip,
                                const char *ssid,
                                bool ntp_active,
                                uint32_t ntp_requests,
                                bool wifi_on,
                                bool dnr_on,
                                bool usb_audio_on);
int ats_mini_handle_cmd(const char *raw_line);
void ats_mini_emit_telemetry(void);
void ats_mini_update_ppm(float ppm);
void ats_mini_update_clock(float ppm, float ppm_unc, int64_t loop_phase_ns,
                           int64_t local_ns, int64_t sync_age_s, const char *time_src);
void ats_mini_update_si_ppm(float si_ppm);
/* SI4732 LO error from the measured IF, the live BFO, and the tune frequency.
 * Reports 0 when the SSB patch is not running, because the USB beat formula
 * does not apply to the AM fallback. */
void ats_mini_update_si_from_if(float f_if_hz, float esp_ppm);
/* Copy a pending site-calibration apply (boot, CLI or encoder). True if pending. */
bool ats_mini_poll_site_apply(double *lat_deg, double *lon_deg,
                              int32_t *analog_delay_us, int32_t *prop_delay_us,
                              int64_t *prop_delay_ns);

#ifdef __cplusplus
}
#endif

#endif /* ECZAS_ATS_MINI_BOARD_H */

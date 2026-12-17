#ifndef ECZAS_USB_DEVICE_H
#define ECZAS_USB_DEVICE_H

/* ESP32-S3 USB-OTG (TinyUSB) device for the three Plug-and-Play USB modes:
 * Monitor (CDC-ACM 303A:4001), Zegar NTP (CDC-NCM 303A:4002, data path in
 * usb_net.c) and the opt-in Własny composite (303A:4003: any valid mix of
 * CDC-NCM, UAC1 radio and CDC-ACM NMEA). Pure-C policy (PIDs, masks, parsing,
 * MACs) lives in usb_mode_proto.{h,c}, the UAC1 DSP in usb_audio_proto.{h,c}. */

#include "usb_mode_proto.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    USB_DEV_REBOOT_NONE = 0,
    USB_DEV_REBOOT_MODE = 1,       /* persisted a new mode / Własny mask -> esp_restart() */
    USB_DEV_REBOOT_BOOTLOADER = 2  /* ROM USB download mode (USB-Serial/JTAG 303A:1001) */
} usb_dev_reboot_t;

/* NVS namespace "eczas_usb", key "usb_mode" (u8). Initialises NVS if needed.
 * Missing or corrupt values -> USB_MODE_MONITOR; v2.2 values are migrated
 * (usb_mode_from_nvs) and written back once. */
eczas_usb_mode_t usb_dev_load_mode(void);
int usb_dev_save_mode(eczas_usb_mode_t mode);
/* Same namespace, key "custom_mask" (u8): missing -> USB_CUST_DEFAULT
 * (NTP + Radio), corrupt -> usb_custom_sanitize(). */
uint8_t usb_dev_load_custom_mask(void);
int usb_dev_save_custom_mask(uint8_t mask);

/* Take the internal PHY for USB-OTG and start TinyUSB with the descriptor set
 * of `mode` (Własny: of `custom_mask`; call once from app_main). Routes
 * ESP_LOG to the CDC port in Monitor mode only. */
int usb_dev_start(eczas_usb_mode_t mode, uint8_t custom_mask);

eczas_usb_mode_t usb_dev_mode(void);
/* Stored Własny mask (the enumerated one while Własny is active). */
uint8_t usb_dev_custom_mask(void);
/* Interface layout really enumerated (usb_mode_resolve of mode + mask). */
const eczas_usb_mode_info_t *usb_dev_info(void);
bool usb_dev_mounted(void);

/* CDC-ACM (Monitor CLI, or the Własny NMEA port). All calls are non-blocking. */
size_t usb_dev_cdc_read(uint8_t *buf, size_t cap);
size_t usb_dev_cdc_write(const uint8_t *buf, size_t n);
void usb_dev_cdc_flush(void);
/* One NMEA burst per second: stale unsent bytes are discarded first so a
 * host that was not reading never receives an old timestamp. */
void usb_dev_cdc_write_nmea(const uint8_t *buf, size_t n);

/* UAC1 (Własny + Radio): true while the host has the 16 kHz stream open. */
bool usb_dev_uac_streaming(void);
/* dsp task only: one 8 kHz sample -> 2x upsampler -> lock-free ring. */
void usb_dev_uac_push_8k(int16_t pcm);
uint32_t usb_dev_uac_dropped(void);
/* Times the stream ran dry and re-primed (32 ms) since boot. */
uint32_t usb_dev_uac_underruns(void);

/* Persist `mode` now and reboot after delay_ms so replies / LCD notices / HTTP
 * answers reach the user before the USB device disappears and re-enumerates.
 * Safe from any task (atomics + NVS). The Własny mask is kept. */
int usb_dev_request_mode(eczas_usb_mode_t mode, uint32_t delay_ms);
/* Persist `mode` and the Własny mask (sanitized) together, then reboot. */
int usb_dev_request_config(eczas_usb_mode_t mode, uint8_t custom_mask, uint32_t delay_ms);
void usb_dev_request_bootloader(uint32_t delay_ms);
usb_dev_reboot_t usb_dev_pending_reboot(void);
/* Mode / Własny mask a pending USB_DEV_REBOOT_MODE will boot into. */
eczas_usb_mode_t usb_dev_pending_mode(void);
uint8_t usb_dev_pending_custom_mask(void);

#endif /* ECZAS_USB_DEVICE_H */

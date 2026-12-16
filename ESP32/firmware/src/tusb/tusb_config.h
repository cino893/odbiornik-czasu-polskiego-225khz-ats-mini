#ifndef ECZAS_TUSB_CONFIG_H
#define ECZAS_TUSB_CONFIG_H

/* TinyUSB configuration for the PCSK-225 receiver (ESP32-S3 USB-OTG,
 * internal full-speed PHY on GPIO19/20). Injected into the espressif/tinyusb
 * component's include path by src/CMakeLists.txt. One firmware serves two
 * descriptor sets (usb_device.c): CDC-ACM (Monitor) and CDC-NCM (Zegar NTP),
 * so both class drivers are compiled in; only one is in each configuration. */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CFG_TUSB_MCU
#define CFG_TUSB_MCU                 OPT_MCU_ESP32S3
#endif
#define CFG_TUSB_OS                  OPT_OS_FREERTOS
#define CFG_TUSB_OS_INC_PATH         freertos/
#define CFG_TUSB_DEBUG               0
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN           __attribute__((aligned(4)))

#define CFG_TUD_ENABLED              1
#define CFG_TUD_MAX_SPEED            OPT_MODE_FULL_SPEED
#define CFG_TUD_ENDPOINT0_SIZE       64

#define CFG_TUD_CDC                  1
#define CFG_TUD_NCM                  1
#define CFG_TUD_ECM_RNDIS            0
#define CFG_TUD_MSC                  0
#define CFG_TUD_HID                  0
#define CFG_TUD_MIDI                 0
#define CFG_TUD_VENDOR               0
#define CFG_TUD_AUDIO                0

/* CDC-ACM: Monitor telemetry incl. the optional Web Serial AUD stream
 * (~11 kB/s) needs a few kB of TX FIFO; RX carries CLI lines and SSB patch
 * hex chunks. */
#define CFG_TUD_CDC_RX_BUFSIZE       1024
#define CFG_TUD_CDC_TX_BUFSIZE       4096
#define CFG_TUD_CDC_EP_BUFSIZE       64

/* CDC-NCM: one 2048 B NTB per direction (the CDC-NCM 1.0 minimum, Table 6-4)
 * holds one full 1514 B Ethernet frame. NTP / HTTP traffic is tiny, so the
 * 2 x 2 KB of static SRAM is all the USB network needs. */
#define CFG_TUD_NET_MTU                      1514
#define CFG_TUD_NCM_IN_NTB_MAX_SIZE          2048
#define CFG_TUD_NCM_OUT_NTB_MAX_SIZE         2048
#define CFG_TUD_NCM_IN_NTB_N                 1
#define CFG_TUD_NCM_OUT_NTB_N                1

#ifdef __cplusplus
}
#endif

#endif /* ECZAS_TUSB_CONFIG_H */

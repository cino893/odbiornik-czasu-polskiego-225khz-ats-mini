#ifndef ECZAS_USB_MODE_PROTO_H
#define ECZAS_USB_MODE_PROTO_H

/* Pure-C (host-testable) core of the two TinyUSB Plug-and-Play USB modes:
 * mode enum + NVS-safe (legacy-aware) validation, USB descriptor metadata
 * (VID/PID/product/serial), USB-Serial / HTTP command parsing, CDC line-state
 * bootloader triggers and the USB-NCM network constants (192.168.7.1/24,
 * locally administered host MAC). No ESP-IDF / TinyUSB / FreeRTOS headers. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    USB_MODE_MONITOR = 0, /* CDC-ACM: CLI + telemetry (Web Monitor) — fresh-flash default */
    USB_MODE_NTP = 1,     /* CDC-NCM: USB network 192.168.7.1, NTP Stratum 1 + HTTP dashboard */
    USB_MODE_COUNT = 2
} eczas_usb_mode_t;

#define USB_MODE_DEFAULT        USB_MODE_MONITOR

/* Espressif VID with one PID per interface layout: Windows caches the driver
 * binding per (VID, PID), so Monitor (usbser) and Zegar NTP (UsbNcm) never
 * share one. */
#define ECZAS_USB_VID           0x303Au
#define ECZAS_USB_PID_MONITOR   0x4001u
#define ECZAS_USB_PID_NTP       0x4002u
#define ECZAS_USB_BCD_DEVICE    0x0300u /* v3.0.0: also keeps clear of TinyUSB examples (0x0100) */
#define ECZAS_USB_MANUFACTURER  "cino893 PCSK-225"

/* USB-NCM point-to-point network. The device owns 192.168.7.1/24 and its
 * DHCP server leases 192.168.7.2..9 with NO router and NO DNS option, so the
 * computer never gets a default route (its Wi-Fi/Ethernet internet stays). */
#define ECZAS_USB_NET_O1        192u
#define ECZAS_USB_NET_O2        168u
#define ECZAS_USB_NET_O3        7u
#define ECZAS_USB_NET_DEV       1u
#define ECZAS_USB_NET_POOL_FIRST 2u
#define ECZAS_USB_NET_POOL_LAST 9u
#define ECZAS_USB_NET_IP_STR    "192.168.7.1"
#define ECZAS_USB_NET_MASK_STR  "255.255.255.0"
#define ECZAS_USB_NET_MTU       1500u

typedef struct {
    eczas_usb_mode_t mode;
    const char *token;         /* "monitor" | "ntp" (telemetry / JSON / HTTP) */
    const char *cmd_name;      /* "MONITOR" | "NTP" (USB MODE ...) */
    const char *label_pl;      /* LCD label (Polish, fits 320x170) */
    const char *product;       /* ASCII iProduct string */
    const char *profile;       /* "CDC-ACM" | "CDC-NCM" (no spaces) */
    const char *serial_suffix; /* appended to the MAC serial ("" | "NCM") */
    uint16_t pid;
    bool has_cdc;
    bool has_ncm;
} eczas_usb_mode_info_t;

bool usb_mode_is_valid(int mode);
/* Any out-of-range value falls back to Monitor. */
eczas_usb_mode_t usb_mode_sanitize(int mode);
/* NVS value written by any firmware generation -> current mode. v2.2.x had
 * 0=Monitor, 1=Czas NMEA, 2=Radio UAC1, 3=Radio+Czas: both time modes become
 * Zegar NTP, the audio-only mode and anything corrupt become Monitor. */
eczas_usb_mode_t usb_mode_from_nvs(int stored);
const eczas_usb_mode_info_t *usb_mode_info(eczas_usb_mode_t mode);
const char *usb_mode_token(eczas_usb_mode_t mode);
const char *usb_mode_label_pl(eczas_usb_mode_t mode);
uint16_t usb_mode_pid(eczas_usb_mode_t mode);
eczas_usb_mode_t usb_mode_next(eczas_usb_mode_t mode, int delta);

/* Mode the SSB patch upload should switch to: Monitor -> Zegar NTP, the NTP
 * mode stays as it is. */
eczas_usb_mode_t usb_mode_after_patch(eczas_usb_mode_t current, bool patch_ok);

typedef enum {
    USB_CMD_NONE = 0,
    USB_CMD_SET_MODE = 1,    /* USB MODE MONITOR|NTP (aliases: 0/1, TIME, CZAS, ZEGAR, NCM) */
    USB_CMD_STATUS = 2,      /* USB STATUS / USB MODE */
    USB_CMD_BOOTLOADER = 3,  /* BOOTLOADER / USB BOOT */
    USB_CMD_BAD_MODE = 4     /* USB MODE <unknown> */
} usb_cmd_kind_t;

usb_cmd_kind_t usb_mode_parse_cmd(const char *line, eczas_usb_mode_t *mode_out);

/* Single target word (HTTP `POST /api/usb?mode=...`): a mode name or alias
 * -> USB_CMD_SET_MODE, "boot"/"bootloader" -> USB_CMD_BOOTLOADER, anything
 * else (incl. NULL / empty) -> USB_CMD_BAD_MODE. Case-insensitive. */
usb_cmd_kind_t usb_mode_parse_target(const char *word, eczas_usb_mode_t *mode_out);

/* "USB mode=ntp pid=0x4002 vid=0x303A profile=CDC-NCM cdc=0 ncm=1
 *  ip=192.168.7.1 product=\"...\"" (no '\n'; ip=- in Monitor). */
size_t usb_mode_format_status(char *out, size_t cap, eczas_usb_mode_t mode);

/* iSerialNumber: 12 upper-case hex MAC digits + the mode suffix. The NTP
 * mode gets its own serial, so a host that once bound a different function
 * to PID 0x4002 (v2.2 CDC NMEA) creates a fresh device node for UsbNcm. */
size_t usb_mode_serial(char *out, size_t cap, const uint8_t mac[6], eczas_usb_mode_t mode);

/* Host-side MAC for the NCM iMACAddress string: locally administered,
 * unicast and always different from the device netif MAC. */
void usb_net_host_mac(const uint8_t dev_mac[6], uint8_t host_mac[6]);
/* 12 upper-case hex digits + NUL (iMACAddress format). */
void usb_net_mac_string(const uint8_t mac[6], char out[13]);

/* CDC-ACM line-state bootloader triggers (Arduino-compatible):
 *  - 1200-baud touch: DTR falls while the line coding is 1200 baud;
 *  - esptool/esptool-js classic reset: (DTR=0,RTS=1) then (DTR=1,RTS=0)
 *    within 1 s (only when esptool_reset is enabled, i.e. Monitor mode). */
typedef enum {
    USB_LINE_ACT_NONE = 0,
    USB_LINE_ACT_BOOTLOADER = 1
} usb_line_action_t;

#define USB_LINE_TOUCH_BAUD     1200u
#define USB_LINE_ESPTOOL_WIN_MS 1000u

typedef struct {
    bool dtr;
    bool rts;
    bool esptool_reset;
    bool armed;
    uint32_t baud;
    uint32_t arm_ms;
} usb_line_tracker_t;

void usb_line_init(usb_line_tracker_t *t, bool esptool_reset);
usb_line_action_t usb_line_on_coding(usb_line_tracker_t *t, uint32_t baud, uint32_t now_ms);
usb_line_action_t usb_line_on_state(usb_line_tracker_t *t, bool dtr, bool rts, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* ECZAS_USB_MODE_PROTO_H */

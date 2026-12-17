#ifndef ECZAS_USB_MODE_PROTO_H
#define ECZAS_USB_MODE_PROTO_H

/* Pure-C (host-testable) core of the three TinyUSB Plug-and-Play USB modes
 * (Monitor, Zegar NTP and the opt-in Własny composite): mode enum + NVS-safe
 * (legacy-aware) validation, the Własny function mask and its ESP32-S3
 * endpoint budget, USB descriptor metadata (VID/PID/product/serial), USB-Serial
 * / HTTP command parsing, CDC line-state bootloader triggers and the USB-NCM
 * network constants (192.168.7.1/24, locally administered host MAC).
 * No ESP-IDF / TinyUSB / FreeRTOS headers. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    USB_MODE_MONITOR = 0, /* CDC-ACM: CLI + telemetry (Web Monitor) — fresh-flash default */
    USB_MODE_NTP = 1,     /* CDC-NCM: USB network 192.168.7.1, NTP Stratum 1 + HTTP dashboard */
    USB_MODE_CUSTOM = 2,  /* Własny: composite of the functions in the custom mask (opt-in) */
    USB_MODE_COUNT = 3
} eczas_usb_mode_t;

#define USB_MODE_DEFAULT        USB_MODE_MONITOR

/* Espressif VID with one PID per interface layout family: Windows caches the
 * driver binding per (VID, PID), so Monitor (usbser), Zegar NTP (UsbNcm) and
 * Własny (usbccgp composite) never share one. Every Własny mask also gets its
 * own iSerialNumber (<MAC>K<mask>), i.e. its own Windows device node. */
#define ECZAS_USB_VID           0x303Au
#define ECZAS_USB_PID_MONITOR   0x4001u
#define ECZAS_USB_PID_NTP       0x4002u
#define ECZAS_USB_PID_CUSTOM    0x4003u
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

/* Własny (USB_MODE_CUSTOM) function mask, NVS "eczas_usb"/"custom_mask" (u8). */
#define USB_CUST_NTP            0x01u /* NTP + WWW: CDC-NCM 192.168.7.1 (2 IN endpoints) */
#define USB_CUST_AUDIO          0x02u /* Radio: UAC1 microphone 16 kHz / 16-bit mono (1 ISO IN) */
#define USB_CUST_NMEA           0x04u /* Czas: CDC-ACM NMEA $GPZDA + $GPRMC @ 1 Hz (2 IN) */
#define USB_CUST_ALL            0x07u
#define USB_CUST_DEFAULT        (USB_CUST_NTP | USB_CUST_AUDIO)
#define USB_CUST_FALLBACK       USB_CUST_NTP
/* Functions that carry a command channel (HTTP POST /api/usb or the CLI on the
 * NMEA port). Every Własny mask needs one of them, so the radio can always be
 * switched back from the computer: Radio (UAC1) alone is never accepted. */
#define USB_CUST_CONTROL        (USB_CUST_NTP | USB_CUST_NMEA)

/* ESP32-S3 USB-OTG FS (TinyUSB dwc2_esp32.h: ep_in_count = 5 incl. EP0 IN,
 * 4 dedicated TX FIFOs / DIEPTXF1..4, 256-word = 1 KB shared FIFO RAM). The
 * Własny functions may use at most 4 IN endpoints, numbered 0x81..0x84:
 * NTP+NMEA+Radio would need 5, so that one mask is never accepted. */
#define ECZAS_USB_EP_IN_MAX     4u
#define ECZAS_USB_FIFO_WORDS    256u

/* UAC1 stream: 16 kHz, 16-bit signed PCM, mono. Nominal 32 B per 1 ms frame;
 * wMaxPacketSize 34 B leaves room for the +1 sample async flow control. */
#define ECZAS_UAC_RATE_HZ       16000u
#define ECZAS_UAC_BYTES_PER_MS  32u
#define ECZAS_UAC_EP_SIZE       34u
#define ECZAS_AUDIO_IN_RATE_HZ  8000u

typedef struct {
    eczas_usb_mode_t mode;
    const char *token;         /* "monitor" | "ntp" | "custom" (telemetry / JSON / HTTP) */
    const char *cmd_name;      /* "MONITOR" | "NTP" | "CUSTOM" (USB MODE ...) */
    const char *label_pl;      /* LCD label (Polish, fits 320x170) */
    const char *product;       /* ASCII iProduct string */
    const char *profile;       /* "CDC-ACM" | "CDC-NCM" | "NCM+UAC1" ... (no spaces) */
    const char *serial_suffix; /* appended to the MAC serial ("" | "NCM" | "K<mask>") */
    uint16_t pid;
    bool has_cdc;
    bool has_ncm;
    bool has_uac;
    bool cdc_is_nmea;          /* CDC carries only NMEA (+ explicit command replies) */
} eczas_usb_mode_info_t;

bool usb_mode_is_valid(int mode);
/* Any out-of-range value falls back to Monitor. */
eczas_usb_mode_t usb_mode_sanitize(int mode);
/* NVS value written by any firmware generation -> current mode. v3.0 stored
 * 0=Monitor / 1=Zegar NTP; v2.2.x had 0=Monitor, 1=Czas NMEA, 2=Radio UAC1,
 * 3=Radio+Czas: 1 and 3 become Zegar NTP, 2 becomes Własny (its default mask
 * keeps the UAC1 radio), anything corrupt becomes Monitor. */
eczas_usb_mode_t usb_mode_from_nvs(int stored);
/* Generic row (labels / tokens). For the USB functions of Własny use
 * usb_mode_resolve(): this row has no function flags set. */
const eczas_usb_mode_info_t *usb_mode_info(eczas_usb_mode_t mode);
/* Interface layout really enumerated: Monitor / Zegar NTP rows, or the Własny
 * row of usb_custom_sanitize(mask) (own profile, product and serial suffix). */
const eczas_usb_mode_info_t *usb_mode_resolve(eczas_usb_mode_t mode, int custom_mask);
const char *usb_mode_token(eczas_usb_mode_t mode);
const char *usb_mode_label_pl(eczas_usb_mode_t mode);
uint16_t usb_mode_pid(eczas_usb_mode_t mode);
eczas_usb_mode_t usb_mode_next(eczas_usb_mode_t mode, int delta);

/* Mode the SSB patch upload should switch to: Monitor -> Zegar NTP, the NTP
 * mode stays as it is. */
eczas_usb_mode_t usb_mode_after_patch(eczas_usb_mode_t current, bool patch_ok);

/* IN endpoints (excluding EP0) the Własny functions of `mask` need. */
unsigned usb_custom_in_eps(int mask);
/* Valid Własny masks: 1 NTP, 3 NTP+Radio, 4 NMEA, 5 NTP+NMEA, 6 Radio+NMEA
 * (only known bits, a USB_CUST_CONTROL function, <= ECZAS_USB_EP_IN_MAX IN EPs). */
bool usb_custom_mask_valid(int mask);
/* Never invalid: 0 / unknown bits -> USB_CUST_FALLBACK (NTP), the 5-IN mask
 * NTP+Radio+NMEA -> NTP+Radio, Radio alone -> NTP+Radio. Valid masks are
 * returned unchanged. */
uint8_t usb_custom_sanitize(int mask);
/* Menu checkbox / CLI toggle of one function. Switching off the last function
 * or the last command channel (NTP / NMEA) is refused (mask unchanged).
 * Switching one on where the result would need 5 IN endpoints drops a
 * partner: NMEA <-> NTP are mutually exclusive in that case (enabling NMEA
 * drops NTP, enabling NTP or Radio drops NMEA). */
uint8_t usb_custom_set(int mask, uint8_t bit, bool on);
/* "NTP+Radio+NMEA" style list (only the set bits, "-" for 0). */
size_t usb_custom_format(char *out, size_t cap, int mask);
/* Function list: a number 1..7, or words NTP/WWW/NCM/NET, AUDIO/RADIO/UAC,
 * NMEA/CZAS/TIME/COM separated by spaces, '+' or ','. Case-insensitive.
 * Returns false for unknown words, an empty list or an invalid mask
 * (Radio alone, NTP+Radio+NMEA). */
bool usb_custom_parse_list(const char *text, uint8_t *mask_out);

typedef enum {
    USB_CMD_NONE = 0,
    USB_CMD_SET_MODE = 1,    /* USB MODE MONITOR|NTP|CUSTOM (aliases: 0/1/2, TIME, CZAS, ZEGAR, NCM, WLASNY) */
    USB_CMD_STATUS = 2,      /* USB STATUS / USB MODE / USB CUSTOM */
    USB_CMD_BOOTLOADER = 3,  /* BOOTLOADER / USB BOOT */
    USB_CMD_BAD_MODE = 4,    /* USB MODE <unknown> */
    USB_CMD_SET_CUSTOM = 5,  /* USB CUSTOM <ntp audio nmea ...> | USB CUSTOM MASK <1|3|4|5|6>: mask + Własny */
    USB_CMD_BAD_CUSTOM = 6   /* USB CUSTOM <unknown / empty / Radio alone / 5 IN endpoints> */
} usb_cmd_kind_t;

/* mask_out is written only for USB_CMD_SET_CUSTOM (may be NULL). */
usb_cmd_kind_t usb_mode_parse_cmd(const char *line, eczas_usb_mode_t *mode_out, uint8_t *mask_out);

/* Single target word (HTTP `POST /api/usb?mode=...`): a mode name or alias
 * -> USB_CMD_SET_MODE, "boot"/"bootloader" -> USB_CMD_BOOTLOADER, anything
 * else (incl. NULL / empty) -> USB_CMD_BAD_MODE. Case-insensitive. */
usb_cmd_kind_t usb_mode_parse_target(const char *word, eczas_usb_mode_t *mode_out);

/* "USB mode=ntp pid=0x4002 vid=0x303A profile=CDC-NCM cdc=0 ncm=1 uac=0
 *  nmea=0 mask=3 ip=192.168.7.1 product=\"...\"" (no '\n'; ip=- without NCM).
 * mask= is the stored Własny mask (also shown while another mode is active). */
size_t usb_mode_format_status(char *out, size_t cap, eczas_usb_mode_t mode, int custom_mask);

/* iSerialNumber: 12 upper-case hex MAC digits + the mode suffix. The NTP
 * mode gets its own serial, so a host that once bound a different function
 * to PID 0x4002 (v2.2 CDC NMEA) creates a fresh device node for UsbNcm, and
 * every Własny mask gets "K<mask>" so Windows never reuses the driver set of
 * another interface layout under PID 0x4003. */
size_t usb_mode_serial(char *out, size_t cap, const uint8_t mac[6], eczas_usb_mode_t mode, int custom_mask);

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

/* Build "$GPZDA,hhmmss.00,dd,mm,yyyy,00,00*CS\r\n" from a "$GPRMC,..." line.
 * Returns the length, or 0 when the RMC carries no valid ('A') time. */
size_t usb_nmea_zda_from_rmc(const char *rmc, size_t rmc_len, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* ECZAS_USB_MODE_PROTO_H */

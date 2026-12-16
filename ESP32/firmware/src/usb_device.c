#include "usb_device.h"
#include "hal_esp32.h"
#include "usb_net.h"

#include "tusb.h"

#include "esp_err.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_private/usb_phy.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/soc.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "usb";

#define USB_NVS_NS       "eczas_usb"
#define USB_NVS_KEY      "usb_mode"

#define EP_NOTIF         0x81
#define EP_DATA_OUT      0x02
#define EP_DATA_IN       0x82

/* bMS_VendorCode of the MS OS 2.0 platform capability (BOS). */
#define MS_OS_20_VENDOR_CODE 0x01

enum {
    STRID_LANGID = 0,
    STRID_MANUFACTURER,
    STRID_PRODUCT,
    STRID_SERIAL,
    STRID_FUNC,
    STRID_MAC,
    STRID_COUNT
};

/* ---------------------------------------------------------------- descriptors */

#define CFG_LEN_CDC    (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)
#define CFG_LEN_NCM    (TUD_CONFIG_DESC_LEN + TUD_CDC_NCM_DESC_LEN)

/* Monitor (0x4001): CDC-ACM, interfaces 0+1. */
static const uint8_t s_cfg_cdc[] = {
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, CFG_LEN_CDC, 0x00, 500),
    TUD_CDC_DESCRIPTOR(0, STRID_FUNC, EP_NOTIF, 8, EP_DATA_OUT, EP_DATA_IN, CFG_TUD_CDC_EP_BUFSIZE),
};

/* Zegar NTP (0x4002): CDC-NCM (IAD: communication itf 0 + data itf 1). */
static const uint8_t s_cfg_ncm[] = {
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, CFG_LEN_NCM, 0x00, 500),
    TUD_CDC_NCM_DESCRIPTOR(0, STRID_FUNC, STRID_MAC, EP_NOTIF, 64, EP_DATA_OUT, EP_DATA_IN, 64,
                           CFG_TUD_NET_MTU, 50,
                           (uint8_t)((uint8_t)NCM_NETWORK_CAPS_ETH_FILTER |
                                     (uint8_t)NCM_NETWORK_CAPS_NTB_INPUT_SIZE)),
};

_Static_assert(sizeof(s_cfg_cdc) == CFG_LEN_CDC, "CDC configuration length");
_Static_assert(sizeof(s_cfg_ncm) == CFG_LEN_NCM, "NCM configuration length");

/* Windows 10/11 (incl. ARM64): the MS OS 2.0 compatible ID "WINNCM" binds the
 * inbox UsbNcm.sys to the NCM function without any .inf; Linux (cdc_ncm) and
 * macOS match the CDC class/subclass directly. */
#define MS_OS_20_DESC_LEN (10 + 8 + 8 + 20)
#define BOS_TOTAL_LEN     (TUD_BOS_DESC_LEN + TUD_BOS_MICROSOFT_OS_DESC_LEN)

static const uint8_t s_bos_ncm[] = {
    TUD_BOS_DESCRIPTOR(BOS_TOTAL_LEN, 1),
    TUD_BOS_MS_OS_20_DESCRIPTOR(MS_OS_20_DESC_LEN, MS_OS_20_VENDOR_CODE),
};

static const uint8_t s_ms_os_20_ncm[] = {
    /* Set header: length, type, Windows version (8.1+), total length */
    U16_TO_U8S_LE(0x000A), U16_TO_U8S_LE(MS_OS_20_SET_HEADER_DESCRIPTOR), U32_TO_U8S_LE(0x06030000),
    U16_TO_U8S_LE(MS_OS_20_DESC_LEN),
    /* Configuration subset header: length, type, configuration index, reserved, total length */
    U16_TO_U8S_LE(0x0008), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_CONFIGURATION), 0, 0,
    U16_TO_U8S_LE(MS_OS_20_DESC_LEN - 10),
    /* Function subset header: length, type, first interface, reserved, subset length */
    U16_TO_U8S_LE(0x0008), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_FUNCTION), 0, 0,
    U16_TO_U8S_LE(MS_OS_20_DESC_LEN - 10 - 8),
    /* Compatible ID: "WINNCM" + 8-byte empty sub-compatible ID */
    U16_TO_U8S_LE(0x0014), U16_TO_U8S_LE(MS_OS_20_FEATURE_COMPATBLE_ID),
    'W', 'I', 'N', 'N', 'C', 'M', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

_Static_assert(sizeof(s_bos_ncm) == BOS_TOTAL_LEN, "BOS length");
_Static_assert(sizeof(s_ms_os_20_ncm) == MS_OS_20_DESC_LEN, "MS OS 2.0 descriptor set length");

static tusb_desc_device_t s_dev_desc;
static char s_serial[24];
static char s_mac_str[13];
static uint16_t s_str_buf[33];

/* ---------------------------------------------------------------- state */

static eczas_usb_mode_t s_mode = USB_MODE_DEFAULT;
static const eczas_usb_mode_info_t *s_info;
static usb_phy_handle_t s_phy;
static TaskHandle_t s_usb_task;
static usb_line_tracker_t s_line;

static uint32_t s_reboot_kind;      /* usb_dev_reboot_t */
static uint32_t s_reboot_mode;
static uint32_t s_reboot_at_ms;

/* ---------------------------------------------------------------- NVS */

static void nvs_ready(void)
{
    esp_err_t err = nvs_flash_init();

    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        (void)nvs_flash_erase();
        (void)nvs_flash_init();
    }
}

eczas_usb_mode_t usb_dev_load_mode(void)
{
    nvs_handle_t h;
    uint8_t v = (uint8_t)USB_MODE_DEFAULT;
    bool found = false;
    eczas_usb_mode_t m;

    nvs_ready();
    if (nvs_open(USB_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        found = nvs_get_u8(h, USB_NVS_KEY, &v) == ESP_OK;
        nvs_close(h);
    }
    if (!found)
        return USB_MODE_DEFAULT;
    m = usb_mode_from_nvs((int)v);
    if ((uint8_t)m != v)
        (void)usb_dev_save_mode(m);
    return m;
}

int usb_dev_save_mode(eczas_usb_mode_t mode)
{
    nvs_handle_t h;
    bool ok;

    nvs_ready();
    if (nvs_open(USB_NVS_NS, NVS_READWRITE, &h) != ESP_OK)
        return -1;
    ok = nvs_set_u8(h, USB_NVS_KEY, (uint8_t)usb_mode_sanitize((int)mode)) == ESP_OK &&
         nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok ? 0 : -1;
}

/* ---------------------------------------------------------------- TinyUSB descriptor callbacks */

uint8_t const *tud_descriptor_device_cb(void)
{
    return (uint8_t const *)&s_dev_desc;
}

uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    return s_info->has_ncm ? s_cfg_ncm : s_cfg_cdc;
}

uint8_t const *tud_descriptor_bos_cb(void)
{
    return s_info->has_ncm ? s_bos_ncm : NULL;
}

/* TinyUSB task context: MS OS 2.0 descriptor set request (Windows, NCM only). */
bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request)
{
    if (stage != CONTROL_STAGE_SETUP)
        return true;
    if (s_info->has_ncm && request->bmRequestType_bit.type == TUSB_REQ_TYPE_VENDOR &&
        request->bRequest == MS_OS_20_VENDOR_CODE && request->wIndex == 7u)
        return tud_control_xfer(rhport, request, (void *)(uintptr_t)s_ms_os_20_ncm, sizeof s_ms_os_20_ncm);
    return false;
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    const char *str;
    size_t n;

    (void)langid;
    if (index == STRID_LANGID) {
        s_str_buf[1] = 0x0409;
        s_str_buf[0] = (uint16_t)((TUSB_DESC_STRING << 8) | 4u);
        return s_str_buf;
    }
    switch (index) {
    case STRID_MANUFACTURER: str = ECZAS_USB_MANUFACTURER; break;
    case STRID_PRODUCT:      str = s_info->product; break;
    case STRID_SERIAL:       str = s_serial; break;
    case STRID_FUNC:         str = s_info->has_ncm ? "PCSK-225 NTP " ECZAS_USB_NET_IP_STR : "PCSK-225 Monitor CLI"; break;
    case STRID_MAC:          str = s_mac_str; break;
    default:                 return NULL;
    }
    n = strlen(str);
    if (n > 32u)
        n = 32u;
    for (size_t i = 0u; i < n; ++i)
        s_str_buf[1u + i] = (uint8_t)str[i];
    s_str_buf[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2u * n + 2u));
    return s_str_buf;
}

/* ---------------------------------------------------------------- CDC */

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000LL);
}

void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const *p_line_coding)
{
    (void)itf;
    if (p_line_coding != NULL)
        (void)usb_line_on_coding(&s_line, p_line_coding->bit_rate, now_ms());
}

/* TinyUSB task context. 1200-baud touch and the esptool / esptool-js classic
 * reset enter the ROM USB download mode. */
void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts)
{
    (void)itf;
    if (usb_line_on_state(&s_line, dtr, rts, now_ms()) == USB_LINE_ACT_BOOTLOADER)
        usb_dev_request_bootloader(20u);
}

size_t usb_dev_cdc_read(uint8_t *buf, size_t cap)
{
    if (!s_info || !s_info->has_cdc || buf == NULL || cap == 0u || !tud_mounted())
        return 0u;
    if (tud_cdc_available() == 0u)
        return 0u;
    return (size_t)tud_cdc_read(buf, (uint32_t)cap);
}

size_t usb_dev_cdc_write(const uint8_t *buf, size_t n)
{
    if (!s_info || !s_info->has_cdc || buf == NULL || n == 0u || !tud_mounted())
        return 0u;
    return (size_t)tud_cdc_write(buf, (uint32_t)n);
}

void usb_dev_cdc_flush(void)
{
    if (s_info && s_info->has_cdc && tud_mounted())
        (void)tud_cdc_write_flush();
}

/* ---------------------------------------------------------------- reboot */

usb_dev_reboot_t usb_dev_pending_reboot(void)
{
    return (usb_dev_reboot_t)__atomic_load_n(&s_reboot_kind, __ATOMIC_ACQUIRE);
}

eczas_usb_mode_t usb_dev_pending_mode(void)
{
    return usb_mode_sanitize((int)__atomic_load_n(&s_reboot_mode, __ATOMIC_ACQUIRE));
}

static void arm_reboot(usb_dev_reboot_t kind, uint32_t delay_ms)
{
    __atomic_store_n(&s_reboot_at_ms, now_ms() + delay_ms, __ATOMIC_RELEASE);
    __atomic_store_n(&s_reboot_kind, (uint32_t)kind, __ATOMIC_RELEASE);
    if (s_usb_task == NULL) {
        /* TinyUSB never started (PHY error): reboot right away. */
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
        if (kind == USB_DEV_REBOOT_BOOTLOADER)
            REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
        esp_restart();
    }
}

int usb_dev_request_mode(eczas_usb_mode_t mode, uint32_t delay_ms)
{
    eczas_usb_mode_t m = usb_mode_sanitize((int)mode);

    if (usb_dev_pending_reboot() == USB_DEV_REBOOT_BOOTLOADER)
        return -1;
    if (usb_dev_save_mode(m) != 0)
        return -1;
    __atomic_store_n(&s_reboot_mode, (uint32_t)m, __ATOMIC_RELEASE);
    arm_reboot(USB_DEV_REBOOT_MODE, delay_ms);
    return 0;
}

void usb_dev_request_bootloader(uint32_t delay_ms)
{
    arm_reboot(USB_DEV_REBOOT_BOOTLOADER, delay_ms);
}

static void do_reboot(usb_dev_reboot_t kind)
{
    /* Drop D+ so the host sees a clean unplug before the new PID appears. */
    (void)tud_disconnect();
    vTaskDelay(pdMS_TO_TICKS(30));
    if (kind == USB_DEV_REBOOT_BOOTLOADER) {
        /* Hand the internal PHY back to USB-Serial/JTAG (the ROM download
         * mode lives there) and force download boot on the next reset. */
#ifdef RTC_CNTL_USB_PAD_ENABLE
        CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG,
                            RTC_CNTL_SW_HW_USB_PHY_SEL | RTC_CNTL_SW_USB_PHY_SEL | RTC_CNTL_USB_PAD_ENABLE);
#else
        CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG, RTC_CNTL_SW_HW_USB_PHY_SEL | RTC_CNTL_SW_USB_PHY_SEL);
#endif
        REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
    }
    esp_restart();
}

static void service_reboot(void)
{
    uint32_t kind = __atomic_load_n(&s_reboot_kind, __ATOMIC_ACQUIRE);

    if (kind == (uint32_t)USB_DEV_REBOOT_NONE)
        return;
    if ((int32_t)(now_ms() - __atomic_load_n(&s_reboot_at_ms, __ATOMIC_ACQUIRE)) < 0)
        return;
    do_reboot((usb_dev_reboot_t)kind);
}

/* ---------------------------------------------------------------- ESP_LOG routing */

static int usb_log_vprintf(const char *fmt, va_list ap)
{
    char line[192];
    int n;

    if (s_mode != USB_MODE_MONITOR)
        return 0;
    n = vsnprintf(line, sizeof line, fmt, ap);
    if (n <= 0)
        return n;
    if ((size_t)n >= sizeof line) {
        line[sizeof line - 2u] = '\n';
        line[sizeof line - 1u] = '\0';
    }
    (void)eczas_hal_diag_write_line(line);
    return n;
}

/* ---------------------------------------------------------------- start */

static void usb_task(void *arg)
{
    tusb_rhport_init_t init;

    (void)arg;
    memset(&init, 0, sizeof init);
    init.role = TUSB_ROLE_DEVICE;
    init.speed = TUSB_SPEED_FULL;
    if (!tusb_init(0, &init)) {
        ESP_LOGE(TAG, "tusb_init failed");
        s_usb_task = NULL;
        vTaskDelete(NULL);
        return;
    }
    if (s_info->has_ncm)
        usb_net_tusb_ready();
    for (;;) {
        /* NCM TX is kicked through usbd_defer_func, so 10 ms only bounds
         * the reboot / held-frame retry latency. */
        tud_task_ext(10u, false);
        if (s_info->has_ncm)
            usb_net_tusb_poll();
        service_reboot();
    }
}

int usb_dev_start(eczas_usb_mode_t mode)
{
    usb_phy_config_t phy;
    uint8_t mac[6] = { 0 };
    esp_err_t err;

    s_mode = usb_mode_sanitize((int)mode);
    s_info = usb_mode_info(s_mode);
    usb_line_init(&s_line, s_mode == USB_MODE_MONITOR);

    (void)esp_efuse_mac_get_default(mac);
    (void)usb_mode_serial(s_serial, sizeof s_serial, mac, s_mode);
    if (s_info->has_ncm) {
        uint8_t host_mac[6];

        usb_net_prepare(host_mac);
        usb_net_mac_string(host_mac, s_mac_str);
    } else {
        s_mac_str[0] = '\0';
    }

    memset(&s_dev_desc, 0, sizeof s_dev_desc);
    s_dev_desc.bLength = sizeof(tusb_desc_device_t);
    s_dev_desc.bDescriptorType = TUSB_DESC_DEVICE;
    /* 2.01 announces the BOS descriptor (MS OS 2.0) — NCM only, so the
     * Monitor COM-port binding stays exactly as before. */
    s_dev_desc.bcdUSB = s_info->has_ncm ? 0x0201 : 0x0200;
    /* Both functions are IAD-wrapped CDC. */
    s_dev_desc.bDeviceClass = TUSB_CLASS_MISC;
    s_dev_desc.bDeviceSubClass = MISC_SUBCLASS_COMMON;
    s_dev_desc.bDeviceProtocol = MISC_PROTOCOL_IAD;
    s_dev_desc.bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE;
    s_dev_desc.idVendor = ECZAS_USB_VID;
    s_dev_desc.idProduct = s_info->pid;
    s_dev_desc.bcdDevice = ECZAS_USB_BCD_DEVICE;
    s_dev_desc.iManufacturer = STRID_MANUFACTURER;
    s_dev_desc.iProduct = STRID_PRODUCT;
    s_dev_desc.iSerialNumber = STRID_SERIAL;
    s_dev_desc.bNumConfigurations = 1;

    (void)esp_log_set_vprintf(usb_log_vprintf);

    memset(&phy, 0, sizeof phy);
    phy.controller = USB_PHY_CTRL_OTG;
    phy.target = USB_PHY_TARGET_INT;
    phy.otg_mode = USB_OTG_MODE_DEVICE;
    err = usb_new_phy(&phy, &s_phy);
    if (err != ESP_OK)
        return -1;
    if (xTaskCreatePinnedToCore(usb_task, "usb", 4096, NULL, 17, &s_usb_task, 0) != pdPASS) {
        s_usb_task = NULL;
        return -1;
    }
    return 0;
}

eczas_usb_mode_t usb_dev_mode(void)
{
    return s_mode;
}

const eczas_usb_mode_info_t *usb_dev_info(void)
{
    return usb_mode_info(s_mode);
}

bool usb_dev_mounted(void)
{
    return s_usb_task != NULL && tud_mounted();
}

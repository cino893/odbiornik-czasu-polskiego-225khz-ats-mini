#ifndef ECZAS_USB_NET_H
#define ECZAS_USB_NET_H

/* Zegar NTP USB mode: TinyUSB CDC-NCM <-> esp_netif glue.
 *
 *  - esp_netif "USB_NCM" (lwIP ethernetif) with the static address
 *    192.168.7.1/24 and an LwIP DHCP server that leases 192.168.7.2..9
 *    WITHOUT router / DNS options, so the computer never gets a default
 *    route or DNS server from the radio (its own internet keeps working);
 *  - shares the HTTP (:80) + NTP Stratum 1 (UDP:123) services of
 *    wifi_services.c (they listen on INADDR_ANY, so USB-NCM and Wi-Fi can be
 *    up at the same time and WIFI OFF never stops them while USB-NCM is up);
 *  - the Wi-Fi radio is never touched.
 *
 * Every tud_network_* call happens in the TinyUSB task: lwIP TX frames are
 * copied into a queue and handed over through usbd_defer_func(). */

#include <stdbool.h>
#include <stdint.h>

/* esp_netif_init() + esp_event_loop_create_default(), idempotent
 * (ESP_ERR_INVALID_STATE is success). Shared with wifi_server.c. */
int eczas_netif_stack_init(void);

/* usb_device.c, before tusb_init: derive the device netif MAC (ESP_MAC_ETH)
 * and the host-side MAC reported in iMACAddress. */
void usb_net_prepare(uint8_t host_mac_out[6]);
/* usb_device.c (TinyUSB task): tusb_init done / once per task loop. */
void usb_net_tusb_ready(void);
void usb_net_tusb_poll(void);

/* app_task, after wifi_server_init(): create the netif, start the DHCP server
 * and take a reference on the HTTP/NTP services. Returns 0 on success. */
int usb_net_start(void);

typedef struct usb_net_info {
    bool up;              /* netif + DHCP server running */
    bool host_link;       /* host opened the NCM data interface */
    uint32_t rx_frames;
    uint32_t tx_frames;
    uint32_t tx_drops;
    uint32_t leases;      /* DHCP leases handed out since boot */
} usb_net_info_t;

void usb_net_get_info(usb_net_info_t *out);
bool usb_net_is_up(void);

#endif /* ECZAS_USB_NET_H */

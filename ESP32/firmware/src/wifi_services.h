#ifndef ECZAS_WIFI_SERVICES_H
#define ECZAS_WIFI_SERVICES_H

#include "net_proto.h"

/* Internal Core 0 HTTP (:80) dashboard / JSON API / WAV audio + Stratum-1 NTP
 * (UDP:123) services. Both sockets listen on INADDR_ANY, so one instance
 * serves every up interface (Wi-Fi STA/AP and the USB-NCM 192.168.7.1 link).
 * The services run while at least one owner holds a reference. */

#define WIFI_SVC_OWNER_WIFI 1u /* wifi_server.c: Wi-Fi STA / SoftAP up */
#define WIFI_SVC_OWNER_USB  2u /* usb_net.c: USB-NCM (Zegar NTP USB mode) up */

/* Callbacks provided by wifi_server.c to read shared state safely. */
void wifi_server_get_ntp_clock(net_ntp_clock_t *out);
void wifi_server_get_status_snapshot(net_status_snapshot_t *out);
pcm_ringbuf_t *wifi_server_audio_ringbuf(void);

/* Take / drop one owner reference (app_task). The first acquire starts HTTP
 * + NTP pinned to Core 0; the last release stops them cleanly, so `WIFI OFF`
 * never stops the servers while USB-NCM still needs them. */
void wifi_services_acquire(unsigned owner);
void wifi_services_release(unsigned owner);

/* 1 while any owner holds the services. */
int wifi_services_active(void);

/* Returns 1 if UDP:123 NTP server task is currently active. */
int wifi_services_ntp_active(void);

/* Returns count of NTPv4 replies served since boot. */
uint32_t wifi_services_ntp_requests(void);

#endif

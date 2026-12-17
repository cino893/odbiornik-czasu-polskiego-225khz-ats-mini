#ifndef ECZAS_USB_AUDIO_PROTO_H
#define ECZAS_USB_AUDIO_PROTO_H

/* Pure-C (host-testable) UAC1 helpers of the Własny "Radio (Audio USB)"
 * function: 2x upsampler (8 kHz ADC2 -> 16 kHz UAC1), the 988.7 Hz PCSK-225
 * carrier notch and a lock-free SPSC PCM ring (GCC/Clang __atomic builtins).
 * No ESP-IDF / TinyUSB / FreeRTOS headers. */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* PCSK-225 carrier after the SI4732 224 kHz USB demod (nominal IF). */
#define ECZAS_NOTCH_HZ          988.7f
#define ECZAS_NOTCH_Q           4.0f

/* 2x linear-interpolation upsampler: one 8 kHz sample -> two 16 kHz samples. */
typedef struct {
    int16_t prev;
} usb_up2_t;

void usb_up2_init(usb_up2_t *st);
void usb_up2_process(usb_up2_t *st, int16_t in, int16_t out[2]);

/* RBJ biquad notch (direct form I, float). */
typedef struct {
    float b0, b1, b2, a1, a2;
    float x1, x2, y1, y2;
} usb_notch_t;

void usb_notch_init(usb_notch_t *st, float fs_hz, float f0_hz, float q);
void usb_notch_reset(usb_notch_t *st);
int16_t usb_notch_process(usb_notch_t *st, int16_t in);

/* Lock-free single-producer / single-consumer int16 PCM ring of 8 kHz samples
 * (no heap inside; the firmware allocates one only when the host first opens
 * the UAC1 stream). Producer: dsp task (DC removal + notch). Consumer: TinyUSB
 * UAC TX callback, which upsamples to 16 kHz in integer math. 4096 samples =
 * 512 ms: the dsp task can stall for ~0.2 s inside one PCSK-225 demod pass, so
 * the stream starts (and restarts after an underrun) with a 250 ms cushion. */
#define USB_PCM_RING_LEN 4096u
#define USB_PCM_PRIME_SAMPLES 2000u
_Static_assert((USB_PCM_RING_LEN & (USB_PCM_RING_LEN - 1u)) == 0u, "ring length must be 2^n");

typedef struct {
    int16_t buf[USB_PCM_RING_LEN];
    uint32_t head;           /* producer-owned */
    uint32_t tail;           /* consumer-owned */
    uint32_t dropped;        /* producer-owned overflow counter */
} usb_pcm_ring_t;

void usb_pcm_ring_init(usb_pcm_ring_t *r);
uint32_t usb_pcm_ring_count(const usb_pcm_ring_t *r);
/* Push one sample. Returns false (and counts) when full. */
bool usb_pcm_ring_push(usb_pcm_ring_t *r, int16_t s);
/* Pop up to max samples. Returns the number copied. */
uint32_t usb_pcm_ring_pop(usb_pcm_ring_t *r, int16_t *dst, uint32_t max);
/* Consumer-side discard of everything queued. */
void usb_pcm_ring_flush(usb_pcm_ring_t *r);

#ifdef __cplusplus
}
#endif

#endif /* ECZAS_USB_AUDIO_PROTO_H */

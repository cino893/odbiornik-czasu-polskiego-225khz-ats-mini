#include "usb_audio_proto.h"

#include <math.h>
#include <string.h>

void usb_up2_init(usb_up2_t *st)
{
    if (st != NULL)
        st->prev = 0;
}

void usb_up2_process(usb_up2_t *st, int16_t in, int16_t out[2])
{
    int32_t mid = ((int32_t)st->prev + (int32_t)in) / 2;

    out[0] = (int16_t)mid;
    out[1] = in;
    st->prev = in;
}

void usb_notch_init(usb_notch_t *st, float fs_hz, float f0_hz, float q)
{
    const float pi = 3.14159265358979f;
    float w0;
    float alpha;
    float c;
    float a0;

    if (st == NULL)
        return;
    memset(st, 0, sizeof *st);
    if (fs_hz <= 0.0f || f0_hz <= 0.0f || f0_hz >= fs_hz * 0.5f || q <= 0.0f) {
        st->b0 = 1.0f;
        return;
    }
    w0 = 2.0f * pi * f0_hz / fs_hz;
    alpha = sinf(w0) / (2.0f * q);
    c = cosf(w0);
    a0 = 1.0f + alpha;
    st->b0 = 1.0f / a0;
    st->b1 = -2.0f * c / a0;
    st->b2 = 1.0f / a0;
    st->a1 = -2.0f * c / a0;
    st->a2 = (1.0f - alpha) / a0;
}

void usb_notch_reset(usb_notch_t *st)
{
    if (st == NULL)
        return;
    st->x1 = st->x2 = st->y1 = st->y2 = 0.0f;
}

int16_t usb_notch_process(usb_notch_t *st, int16_t in)
{
    float x = (float)in;
    float y = st->b0 * x + st->b1 * st->x1 + st->b2 * st->x2 - st->a1 * st->y1 - st->a2 * st->y2;

    st->x2 = st->x1;
    st->x1 = x;
    st->y2 = st->y1;
    st->y1 = y;
    if (y > 32767.0f)
        return 32767;
    if (y < -32768.0f)
        return -32768;
    return (int16_t)lrintf(y);
}

void usb_pcm_ring_init(usb_pcm_ring_t *r)
{
    if (r != NULL)
        memset(r, 0, sizeof *r);
}

uint32_t usb_pcm_ring_count(const usb_pcm_ring_t *r)
{
    uint32_t h = __atomic_load_n(&r->head, __ATOMIC_ACQUIRE);
    uint32_t t = __atomic_load_n(&r->tail, __ATOMIC_ACQUIRE);

    return h - t;
}

bool usb_pcm_ring_push(usb_pcm_ring_t *r, int16_t s)
{
    uint32_t h = __atomic_load_n(&r->head, __ATOMIC_RELAXED);
    uint32_t t = __atomic_load_n(&r->tail, __ATOMIC_ACQUIRE);

    if (h - t >= USB_PCM_RING_LEN) {
        r->dropped++;
        return false;
    }
    r->buf[h & (USB_PCM_RING_LEN - 1u)] = s;
    __atomic_store_n(&r->head, h + 1u, __ATOMIC_RELEASE);
    return true;
}

uint32_t usb_pcm_ring_pop(usb_pcm_ring_t *r, int16_t *dst, uint32_t max)
{
    uint32_t t = __atomic_load_n(&r->tail, __ATOMIC_RELAXED);
    uint32_t h = __atomic_load_n(&r->head, __ATOMIC_ACQUIRE);
    uint32_t n = h - t;

    if (n > max)
        n = max;
    for (uint32_t i = 0u; i < n; ++i)
        dst[i] = r->buf[(t + i) & (USB_PCM_RING_LEN - 1u)];
    __atomic_store_n(&r->tail, t + n, __ATOMIC_RELEASE);
    return n;
}

void usb_pcm_ring_flush(usb_pcm_ring_t *r)
{
    uint32_t h = __atomic_load_n(&r->head, __ATOMIC_ACQUIRE);

    __atomic_store_n(&r->tail, h, __ATOMIC_RELEASE);
}

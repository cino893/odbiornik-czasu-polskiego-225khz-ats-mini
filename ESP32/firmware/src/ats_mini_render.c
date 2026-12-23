#include "ats_mini_ui.h"
#include "ats_mini_font.h"
#include "eczas_app/cal.h"
#include "usb_mode_proto.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* RGB565 helper (5-6-5) */
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8u) << 8) | (((g) & 0xFCu) << 3) | (((b) & 0xF8u) >> 3)))

#define COL_BG         RGB565(9, 15, 29)
#define COL_HDR        RGB565(16, 30, 56)
#define COL_CARD       RGB565(19, 34, 62)
#define COL_CARD_HI    RGB565(26, 48, 86)
#define COL_BORDER     RGB565(48, 78, 122)
#define COL_TEXT       RGB565(244, 248, 255)
#define COL_MUTED      RGB565(152, 168, 192)
#define COL_CYAN       RGB565(56, 189, 248)
#define COL_GREEN      RGB565(34, 197, 94)
#define COL_AMBER      RGB565(251, 191, 36)
#define COL_RED        RGB565(239, 68, 68)
#define COL_PURPLE     RGB565(168, 85, 247)
#define COL_OFF_PILL   RGB565(51, 65, 85)
#define COL_DARK_BAR   RGB565(30, 43, 66)

typedef struct {
    int y0;
    int h;
    uint16_t *buf;
    bool swap_bytes;
    ats_lang_t lang;
} strip_ctx_t;

/* Every LCD string in Polski / English / 中文 (Flash .rodata). Entries named
 * *_FMT are printf formats: all three languages use the same conversions in
 * the same order (checked by test_ats_mini.c). */
typedef enum {
    T_PILL_LISTEN,
    T_PILL_WIFI_ON,
    T_PILL_SYNC,
    T_PILL_RX,
    T_PILL_SEARCH,
    T_NET_LISTEN_FMT,
    T_NET_CONNECTING,
    T_NET_OFF,
    T_SYNC_HINT,
    T_MENU_TITLE,
    T_WIFI_IN_FMT,
    T_OFF,
    T_ON,
    T_WAIT_FRAME,
    T_WIFI_PAUSES_ADC,
    T_AM_NEEDS_PATCH,
    T_NO_PATCH,
    T_SSB_IDLE,
    T_FOOT_FIXED_ADC,
    T_FOOT_HOLD_MENU,
    T_FOOT_VOL_BFO_FMT,
    T_FOOT_CLICK_HOLD,
    T_FOOT_VOL_AM_FMT,
    T_FOOT_VOL_LW_FMT,
    T_RADIO_LW_FMT,
    T_RADIO_JEDYNKA,
    T_SIGNAL_QUALITY,
    T_SPEAKER_FMT,
    T_VOLUME_FMT,
    T_DNR_TITLE,
    T_DNR_ON,
    T_DNR_OFF,
    T_USB_MODE_TITLE,
    T_TIME_LISTEN,
    T_WIFI_IN_LONG_FMT,
    T_SRV_ON,
    T_SRV_USB,
    T_SRV,
    T_WIFI_STARTING,
    T_SRV_DISABLED,
    T_FOOT_TURN_VOL_FMT,
    T_ANT_TITLE,
    T_ANT_CNR,
    T_ANT_ADC,
    T_ADC_LISTEN_FMT,
    T_ADC_PAUSED,
    T_ADC_OK_FMT,
    T_ADC_WEAK_FMT,
    T_ADC_NONE,
    T_ERROR,
    T_PATCH_LOADED,
    T_PATCH_NONE,
    T_PATCH_BOTH_FMT,
    T_PATCH_YES,
    T_PATCH_NO,
    T_FOOT_TURN_LW_FMT,
    T_FOOT_TURN_BFO_FMT,
    T_EDIT_HINT,
    T_EDIT_HINT_USB,
    T_IO11_PAUSED,
    T_TAB_LISTEN_FMT,
    T_TAB_FOOT,
    T_TAB_FOOT_HOLD,
    T_ANT_SCAN_FMT,
    T_ANT_RES_MANUAL_FMT,
    T_ANT_RES_AUTO_FMT,
    T_ANT_CANCEL,
    T_ANT_FAIL,
    T_ANT_MANUAL_FMT,
    T_ANT_HINT,
    T_OPEN,
    T_NO_PATCH_MODE,
    T_ENC_HALF,
    T_ENC_FULL,
    T_ENTER,
    T_SCAN_PCT_FMT,
    T_MENU_FOOT,
    T_BOOT_TITLE,
    T_BOOT_FLASH,
    T_BOOT_PORT,
    T_BOOT_EXIT,
    T_USB_TITLE,
    T_USB_RESTART_FMT,
    T_USB_DETECT,
    T_CAL_TITLE,
    T_CAL_PPM_FMT,
    T_CAL_AUTO_ON,
    T_CAL_AUTO_OFF,
    T_CAL_FOOT,
    T_CAL_EDIT_HINT,
    T_COUNT
} txt_id_t;

static const char *const TXT[T_COUNT][ATS_LANG_COUNT] = {
    [T_PILL_LISTEN]        = { "NASŁUCH", "LISTEN", "授时" },
    [T_PILL_WIFI_ON]       = { "Wi-Fi WŁ", "Wi-Fi ON", "Wi-Fi 开" },
    [T_PILL_SYNC]          = { "SYNCHR.", "SYNC", "已同步" },
    [T_PILL_RX]            = { "ODBIÓR", "RX", "接收" },
    [T_PILL_SEARCH]        = { "SZUKAM", "SEARCH", "搜索" },
    [T_NET_LISTEN_FMT]     = { "NASŁUCH CZASU 225 kHz (Wi-Fi za %u:%02u)", "TIME LISTEN 225 kHz (Wi-Fi in %u:%02u)",
                               "接收授时 225 kHz (Wi-Fi 余 %u:%02u)" },
    [T_NET_CONNECTING]     = { "Wi-Fi: Łączenie / start serwera...", "Wi-Fi: connecting / starting server...",
                               "Wi-Fi: 正在连接 / 启动服务器..." },
    [T_NET_OFF]            = { "Serwer HTTP/Wi-Fi: WYŁ (Menu → włącz)", "HTTP/Wi-Fi server: OFF (Menu → enable)",
                               "HTTP/Wi-Fi 服务器: 关 (菜单 → 开启)" },
    [T_SYNC_HINT]          = { "Synchr. :57", "Sync :57", "同步 :57" },
    [T_MENU_TITLE]         = { "MENU PROJEKTU", "PROJECT MENU", "项目菜单" },
    [T_WIFI_IN_FMT]        = { "za %u:%02u", "in %u:%02u", "余 %u:%02u" },
    [T_OFF]                = { "WYŁ", "OFF", "关" },
    [T_ON]                 = { "WŁ", "ON", "开" },
    [T_WAIT_FRAME]         = { "Oczekiwanie na ramkę PCSK-225...", "Waiting for a PCSK-225 frame...",
                               "等待 PCSK-225 时间帧..." },
    [T_WIFI_PAUSES_ADC]    = { "Wi-Fi WŁ — odbiór ADC2 (IO11) wstrzymany", "Wi-Fi ON — ADC2 (IO11) reception paused",
                               "Wi-Fi 开 — ADC2 (IO11) 接收已暂停" },
    [T_AM_NEEDS_PATCH]     = { "Tryb AM — czas PCSK-225 wymaga patcha SSB", "AM mode — PCSK-225 time needs the SSB patch",
                               "AM 模式 — PCSK-225 授时需要 SSB 补丁" },
    [T_NO_PATCH]           = { "Brak patcha SSB — wgraj w Web Monitorze", "No SSB patch — upload it in Web Monitor",
                               "无 SSB 补丁 — 请在 Web Monitor 上传" },
    [T_SSB_IDLE]           = { "Patch SSB wgrany, ale nieaktywny", "SSB patch loaded, but not active",
                               "SSB 补丁已加载 — 关" },
    [T_FOOT_FIXED_ADC]     = { "Poziom ADC stały (58) | Głośnik: WYŁ", "Fixed ADC level (58) | Speaker: OFF",
                               "ADC 固定电平 (58) | 扬声器: 关" },
    [T_FOOT_HOLD_MENU]     = { "Długi:Menu", "Hold:Menu", "长按:菜单" },
    [T_FOOT_VOL_BFO_FMT]   = { "Głośn: %2u | BFO: %+d Hz", "Vol: %2u | BFO: %+d Hz", "音量: %2u | BFO: %+d Hz" },
    [T_FOOT_CLICK_HOLD]    = { "Klik:Ekran | Długi:Menu", "Click:Screen | Hold:Menu", "单击:切屏 | 长按:菜单" },
    [T_FOOT_VOL_AM_FMT]    = { "Głośn: %2u | %u kHz AM", "Vol: %2u | %u kHz AM", "音量: %2u | %u kHz AM" },
    [T_FOOT_VOL_LW_FMT]    = { "Głośn: %2u | %u kHz", "Vol: %2u | %u kHz", "音量: %2u | %u kHz" },
    [T_RADIO_LW_FMT]       = { "FALE DŁUGIE %u kHz AM", "LONGWAVE %u kHz AM", "长波 %u kHz AM" },
    [T_RADIO_JEDYNKA]      = { "PR JEDYNKA 225 kHz AM", "PR JEDYNKA 225 kHz AM", "波兰一台 225 kHz AM" },
    [T_SIGNAL_QUALITY]     = { "Jakość sygnału", "Signal quality", "信号质量" },
    [T_SPEAKER_FMT]        = { "Głośnik: %s", "Speaker: %s", "扬声器: %s" },
    [T_VOLUME_FMT]         = { "Głośność: %u/63", "Volume: %u/63", "音量: %u/63" },
    [T_DNR_TITLE]          = { "Filtr szumów USB", "USB noise filter", "USB 降噪滤波" },
    [T_DNR_ON]             = { "DNR (USB): WŁ", "DNR (USB): ON", "DNR (USB): 开" },
    [T_DNR_OFF]            = { "DNR (USB): WYŁ", "DNR (USB): OFF", "DNR (USB): 关" },
    [T_USB_MODE_TITLE]     = { "Tryb USB", "USB mode", "USB 模式" },
    [T_TIME_LISTEN]        = { "NASŁUCH CZASU", "TIME LISTEN", "接收授时" },
    [T_WIFI_IN_LONG_FMT]   = { "Wi-Fi za %u:%02u", "Wi-Fi in %u:%02u", "Wi-Fi 余 %u:%02u" },
    [T_SRV_ON]             = { "Serwer HTTP/NTP: WŁ", "HTTP/NTP server: ON", "HTTP/NTP 服务器: 开" },
    [T_SRV_USB]            = { "Serwer HTTP/NTP: USB", "HTTP/NTP server: USB", "HTTP/NTP 服务器: USB" },
    [T_SRV]                = { "Serwer HTTP/NTP", "HTTP/NTP server", "HTTP/NTP 服务器" },
    [T_WIFI_STARTING]      = { "Uruchamianie Wi-Fi...", "Starting Wi-Fi...", "正在启动 Wi-Fi..." },
    [T_SRV_DISABLED]       = { "Wyłączony (WYŁ)", "Disabled (OFF)", "已关闭 (关)" },
    [T_FOOT_TURN_VOL_FMT]  = { "Obrót: Głośność %u/63", "Turn: Volume %u/63", "旋转: 音量 %u/63" },
    [T_ANT_TITLE]          = { "STROJENIE ANTENY 225 kHz", "ANTENNA TUNING 225 kHz", "天线调谐 225 kHz" },
    [T_ANT_CNR]            = { "Jakość PCSK-225 (CNR)", "PCSK-225 quality (CNR)", "PCSK-225 信号质量 (CNR)" },
    [T_ANT_ADC]            = { "Wejście ADC (IO11)", "ADC input (IO11)", "ADC 输入 (IO11)" },
    [T_ADC_LISTEN_FMT]     = { "NASŁUCH CZASU %u%%", "TIME LISTEN %u%%", "接收授时 %u%%" },
    [T_ADC_PAUSED]         = { "WSTRZ. (Wi-Fi)", "PAUSED (Wi-Fi)", "暂停 (Wi-Fi)" },
    [T_ADC_OK_FMT]         = { "SYGNAŁ OK %u%%", "SIGNAL OK %u%%", "信号正常 %u%%" },
    [T_ADC_WEAK_FMT]       = { "SŁABY %u%%", "WEAK %u%%", "信号弱 %u%%" },
    [T_ADC_NONE]           = { "BRAK IO11", "NO IO11", "IO11 无信号" },
    [T_ERROR]              = { "BŁĄD", "ERROR", "错误" },
    [T_PATCH_LOADED]       = { "Patch SSB: WGRANY (NVS)", "SSB patch: LOADED (NVS)", "SSB 补丁: 已加载 (NVS)" },
    [T_PATCH_NONE]         = { "Patch SSB: BRAK (wgraj w Web Monitorze)", "SSB patch: NONE (upload in Web Monitor)",
                               "SSB 补丁: 无 (请在 Web Monitor 上传)" },
    [T_PATCH_BOTH_FMT]     = { "SSB: %s | AM: %s", "SSB: %s | AM: %s", "SSB: %s | AM: %s" },
    [T_PATCH_YES]          = { "WGRANY", "LOADED", "已加载" },
    [T_PATCH_NO]           = { "BRAK", "NONE", "无" },
    [T_FOOT_TURN_LW_FMT]   = { "Obrót: %u kHz (±1)", "Turn: %u kHz (±1)", "旋转: %u kHz (±1)" },
    [T_FOOT_TURN_BFO_FMT]  = { "Obrót: BFO %+d Hz (±%d)", "Turn: BFO %+d Hz (±%d)", "旋转: BFO %+d Hz (±%d)" },
    [T_EDIT_HINT]          = { "Obrót: Zmień | Klik: Zatwierdź | Długi: Anuluj",
                               "Turn: change | Click: confirm | Hold: cancel",
                               "旋转: 更改 | 单击: 确认 | 长按: 取消" },
    [T_EDIT_HINT_USB]      = { "Obrót: Zmień | Klik: Restart USB | Długi: Anuluj",
                               "Turn: change | Click: restart USB | Hold: cancel",
                               "旋转: 更改 | 单击: 重启 USB | 长按: 取消" },
    [T_IO11_PAUSED]        = { "IO11: WSTRZ.", "IO11: PAUSED", "IO11: 暂停" },
    [T_TAB_LISTEN_FMT]     = { "NASŁUCH CZASU (Wi-Fi za %u:%02u)", "TIME LISTEN (Wi-Fi in %u:%02u)",
                               "接收授时 (Wi-Fi 余 %u:%02u)" },
    [T_TAB_FOOT]           = { "Klik: edytuj / otwórz", "Click: edit / open", "单击: 编辑 / 打开" },
    [T_TAB_FOOT_HOLD]      = { "Długi: Menu", "Hold: Menu", "长按: 菜单" },
    [T_ANT_SCAN_FMT]       = { "Skan ANTCAP %u%% | RSSI %u | Klik: przerwij", "ANTCAP scan %u%% | RSSI %u | Click: stop",
                               "ANTCAP 扫描 %u%% | RSSI %u | 单击: 停止" },
    [T_ANT_RES_MANUAL_FMT] = { "Wynik: %u RSSI %u SNR %u (AUTO %u/%u)", "Result: %u RSSI %u SNR %u (AUTO %u/%u)",
                               "结果: %u RSSI %u SNR %u (AUTO %u/%u)" },
    [T_ANT_RES_AUTO_FMT]   = { "Wynik: AUTO najlepsze (RSSI %u SNR %u)", "Result: AUTO is best (RSSI %u SNR %u)",
                               "结果: AUTO 最佳 (RSSI %u SNR %u)" },
    [T_ANT_CANCEL]         = { "Skan przerwany - przywrócono ustawienie", "Scan stopped - previous setting restored",
                               "扫描已中止 - 已恢复原设置" },
    [T_ANT_FAIL]           = { "Błąd SI4732 - skan przerwany", "SI4732 error - scan stopped", "SI4732 错误 - 扫描已中止" },
    [T_ANT_MANUAL_FMT]     = { "Ręcznie %u | Klik: powrót do AUTO", "Manual %u | Click: back to AUTO",
                               "手动 %u | 单击: 恢复 AUTO" },
    [T_ANT_HINT]           = { "Klik: skan ANTCAP (AUTO vs 1..6143)", "Click: ANTCAP scan (AUTO vs 1..6143)",
                               "单击: 扫描 ANTCAP (AUTO vs 1..6143)" },
    [T_OPEN]               = { "OTWÓRZ →", "OPEN →", "打开 →" },
    [T_NO_PATCH_MODE]      = { "PCSK-225 (brak patcha)", "PCSK-225 (no patch)", "PCSK-225 (无补丁)" },
    [T_ENC_HALF]           = { "Półkrok", "Half-step", "半步" },
    [T_ENC_FULL]           = { "Pełny", "Full-step", "全步" },
    [T_ENTER]              = { "WEJDŹ →", "ENTER →", "进入 →" },
    [T_SCAN_PCT_FMT]       = { "Skan... %u%%", "Scan... %u%%", "扫描... %u%%" },
    [T_MENU_FOOT]          = { "Klik: edytuj/otwórz | Długi: powrót", "Click: edit/open | Hold: back",
                               "单击: 编辑/打开 | 长按: 返回" },
    [T_BOOT_TITLE]         = { "TRYB BOOTLOADER...", "BOOTLOADER MODE...", "BOOTLOADER 模式..." },
    [T_BOOT_FLASH]         = { "Wgraj firmware w Web Flasherze", "Flash firmware in Web Flasher",
                               "请在 Web Flasher 中烧录固件" },
    [T_BOOT_PORT]          = { "port: USB JTAG/serial (303A:1001)", "port: USB JTAG/serial (303A:1001)",
                               "端口: USB JTAG/serial (303A:1001)" },
    [T_BOOT_EXIT]          = { "Wyjście: wyłącz i włącz zasilanie", "Exit: power off and on again", "退出: 断电后重新上电" },
    [T_USB_TITLE]          = { "ZMIANA TRYBU USB", "USB MODE CHANGE", "切换 USB 模式" },
    [T_USB_RESTART_FMT]    = { "Restart → %s", "Restart → %s", "重启 → %s" },
    [T_USB_DETECT]         = { "Komputer wykryje nowe urządzenie", "The PC will detect a new device", "电脑将识别到新设备" },
    [T_CAL_TITLE]          = { "KALIBRACJA", "CALIBRATION", "时间 CAL" },
    [T_CAL_PPM_FMT]        = { "PPM %+.2f", "PPM %+.2f", "PPM %+.2f" },
    [T_CAL_AUTO_ON]        = { "AUTO", "AUTO", "AUTO" },
    [T_CAL_AUTO_OFF]       = { "RĘCZNIE", "MANUAL", "MANUAL" },
    [T_CAL_FOOT]           = { "LOC: przybliżenie, podaj LAT/LON",
                               "LOC is approx. Enter LAT/LON",
                               "LOC LAT/LON" },
    [T_CAL_EDIT_HINT]      = { "Obrót: znak | Klik: dalej | Długi: Anuluj",
                               "Turn: digit | Click: next | Hold: cancel",
                               "旋转: 更改 | 单击: 确认 | 长按: 取消" },
};

unsigned ats_ui_text_count(void)
{
    return (unsigned)T_COUNT;
}

const char *ats_ui_text(ats_lang_t lang, unsigned id)
{
    if (id >= (unsigned)T_COUNT) {
        return NULL;
    }
    return TXT[id][ats_lang_sanitize((int)lang)];
}

#define TR(ctx, id) (TXT[(id)][(ctx)->lang])

#ifdef ATS_RENDER_TEXT_AUDIT
void (*ats_render_text_audit)(const ats_text_audit_t *t) = NULL;
#endif

/* snprintf() of a translated format into a line buffer (host audit: truncation). */
static void fmt_line(char *buf, size_t cap, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, cap, fmt, ap);
    va_end(ap);
#ifdef ATS_RENDER_TEXT_AUDIT
    if ((n < 0 || (size_t)n >= cap) && ats_render_text_audit != NULL) {
        ats_text_audit_t a = {0, 0, 0, 0, 1, buf, true};
        ats_render_text_audit(&a);
    }
#else
    (void)n;
#endif
}

static inline uint16_t encode_px(uint16_t c, bool swap_bytes)
{
    return swap_bytes ? (uint16_t)((c >> 8) | (c << 8)) : c;
}

static void fill_rect(strip_ctx_t *ctx, int x, int y, int w, int h, uint16_t col)
{
    int x1 = x < 0 ? 0 : x;
    int x2 = (x + w) > ATS_LCD_W ? ATS_LCD_W : (x + w);
    int y1 = y < ctx->y0 ? ctx->y0 : y;
    int y2 = (y + h) > (ctx->y0 + ctx->h) ? (ctx->y0 + ctx->h) : (y + h);
    if (x1 >= x2 || y1 >= y2) {
        return;
    }
    uint16_t px = encode_px(col, ctx->swap_bytes);
    for (int ry = y1; ry < y2; ++ry) {
        uint16_t *row = ctx->buf + (size_t)(ry - ctx->y0) * ATS_LCD_W + x1;
        for (int rx = x1; rx < x2; ++rx) {
            *row++ = px;
        }
    }
}

static void draw_rect_frame(strip_ctx_t *ctx, int x, int y, int w, int h, uint16_t col)
{
    fill_rect(ctx, x, y, w, 1, col);
    fill_rect(ctx, x, y + h - 1, w, 1, col);
    fill_rect(ctx, x, y, 1, h, col);
    fill_rect(ctx, x + w - 1, y, 1, h, col);
}

static void draw_bar(strip_ctx_t *ctx, int x, int y, int w, int h, int pct, uint16_t fill_col)
{
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    fill_rect(ctx, x, y, w, h, COL_DARK_BAR);
    int fw = (w * pct) / 100;
    if (fw > 0) {
        fill_rect(ctx, x, y, fw, h, fill_col);
    }
}

/* Crisp graphical 12x12 checkbox: green filled with dark checkmark when checked, empty frame when unchecked. */
static void draw_checkbox(strip_ctx_t *ctx, int x, int y, bool checked, bool focused)
{
    if (checked) {
        fill_rect(ctx, x, y, 12, 12, COL_GREEN);
        draw_rect_frame(ctx, x, y, 12, 12, focused ? COL_TEXT : COL_GREEN);
        /* Crisp 2px-thick checkmark inside 12x12 box */
        fill_rect(ctx, x + 2, y + 6, 2, 2, COL_BG);
        fill_rect(ctx, x + 3, y + 7, 2, 2, COL_BG);
        fill_rect(ctx, x + 4, y + 8, 2, 2, COL_BG);
        fill_rect(ctx, x + 5, y + 7, 2, 2, COL_BG);
        fill_rect(ctx, x + 6, y + 6, 2, 2, COL_BG);
        fill_rect(ctx, x + 7, y + 5, 2, 2, COL_BG);
        fill_rect(ctx, x + 8, y + 4, 2, 2, COL_BG);
        fill_rect(ctx, x + 9, y + 3, 2, 2, COL_BG);
    } else {
        fill_rect(ctx, x, y, 12, 12, COL_BG);
        draw_rect_frame(ctx, x, y, 12, 12, focused ? COL_CYAN : COL_MUTED);
    }
}

static void draw_glyph(strip_ctx_t *ctx, int x, int y, uint32_t cp, int scale, uint16_t col)
{
    int gh = ATS_FONT_H * scale;
    if (y + gh <= ctx->y0 || y >= ctx->y0 + ctx->h) {
        return;
    }
    const ats_glyph_t *g = ats_font_lookup(cp);
    for (int gy = 0; gy < ATS_FONT_H; ++gy) {
        uint8_t row = g->rows[gy];
        if (row == 0u) {
            continue;
        }
        int py = y + gy * scale;
        if (py + scale <= ctx->y0 || py >= ctx->y0 + ctx->h) {
            continue;
        }
        for (int gx = 0; gx < ATS_FONT_W; ++gx) {
            if ((row & (uint8_t)(1u << (ATS_FONT_W - 1 - gx))) != 0u) {
                fill_rect(ctx, x + gx * scale, py, scale, scale, col);
            }
        }
    }
}

static void draw_cjk_glyph(strip_ctx_t *ctx, int x, int y, const ats_cjk_glyph_t *g, int scale, uint16_t col)
{
    int gh = ATS_FONT_H * scale;
    if (y + gh <= ctx->y0 || y >= ctx->y0 + ctx->h) {
        return;
    }
    for (int gy = 0; gy < ATS_FONT_H; ++gy) {
        uint16_t row = g->rows[gy];
        if (row == 0u) {
            continue;
        }
        int py = y + gy * scale;
        if (py + scale <= ctx->y0 || py >= ctx->y0 + ctx->h) {
            continue;
        }
        for (int gx = 0; gx < ATS_FONT_CJK_W; ++gx) {
            if ((row & (uint16_t)(1u << (ATS_FONT_CJK_W - 1 - gx))) != 0u) {
                fill_rect(ctx, x + gx * scale, py, scale, scale, col);
            }
        }
    }
}

static void draw_text(strip_ctx_t *ctx, int x, int y, const char *utf8, int scale, uint16_t col)
{
    if (utf8 == NULL || scale <= 0) {
        return;
    }
#ifdef ATS_RENDER_TEXT_AUDIT
    if (ats_render_text_audit != NULL) {
        ats_text_audit_t a = {x, y, ats_font_measure_px(utf8, scale), ATS_FONT_H * scale, scale, utf8, false};
        ats_render_text_audit(&a);
    }
#endif
    const char *p = utf8;
    for (;;) {
        uint32_t cp = ats_utf8_next(&p);
        if (cp == 0u) {
            break;
        }
        const ats_cjk_glyph_t *cg = ats_font_lookup_cjk(cp);
        if (cg != NULL) {
            draw_cjk_glyph(ctx, x, y, cg, scale, col);
            x += ATS_FONT_CJK_ADV * scale;
        } else {
            draw_glyph(ctx, x, y, cp, scale, col);
            x += ATS_FONT_ADV * scale;
        }
        if (x >= ATS_LCD_W) {
            break;
        }
    }
}

static void draw_text_centered(strip_ctx_t *ctx, int cx, int y, const char *utf8, int scale, uint16_t col)
{
    int w = ats_font_measure_px(utf8, scale);
    draw_text(ctx, cx - (w / 2), y, utf8, scale, col);
}

static void draw_text_right(strip_ctx_t *ctx, int right_x, int y, const char *utf8, int scale, uint16_t col)
{
    int w = ats_font_measure_px(utf8, scale);
    draw_text(ctx, right_x - w, y, utf8, scale, col);
}

static int cnr_to_pct(float cnr_db)
{
    int pct = (int)((cnr_db + 5.0f) * (100.0f / 35.0f));
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

static int rssi_to_pct(uint8_t rssi_dbuv)
{
    int pct = ((int)rssi_dbuv * 100) / 80;
    if (pct > 100) pct = 100;
    return pct;
}

static void draw_battery_widget(strip_ctx_t *ctx, const ats_ui_telemetry_t *tel)
{
    uint8_t pct = ats_battery_mv_to_pct(tel->vbat_mv);
    uint16_t col = tel->usb_power ? COL_CYAN :
                   (pct >= 35u ? COL_GREEN : (pct >= 15u ? COL_AMBER : COL_RED));
    draw_rect_frame(ctx, 244, 6, 24, 12, col);
    fill_rect(ctx, 268, 9, 2, 6, col);
    int fw = tel->usb_power ? 20 : ((int)pct * 20) / 100;
    if (fw > 0) {
        fill_rect(ctx, 246, 8, fw, 8, col);
    }
    char bat_buf[12];
    if (tel->usb_power) {
        snprintf(bat_buf, sizeof(bat_buf), "USB");
    } else {
        snprintf(bat_buf, sizeof(bat_buf), "%u%%", (unsigned)pct);
    }
    draw_text(ctx, 274, 7, bat_buf, 1, col);
}

static void draw_sync_pill(strip_ctx_t *ctx, int x, const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    const char *st_txt;
    uint16_t st_bg;
    uint16_t st_fg = COL_BG;
    if (tel->wifi_sync_window) {
        /* xx:57 time-listen window: cyan pill with a 2 px amber frame */
        fill_rect(ctx, x, 3, 68, 18, COL_CYAN);
        draw_rect_frame(ctx, x, 3, 68, 18, COL_AMBER);
        draw_rect_frame(ctx, x + 1, 4, 66, 16, COL_AMBER);
        draw_text_centered(ctx, x + 34, 7, TR(ctx, T_PILL_LISTEN), 1, COL_BG);
        return;
    }
    if (tel->wifi_paused_adc || ui->wifi_on) {
        st_txt = TR(ctx, T_PILL_WIFI_ON);
        st_bg = COL_PURPLE;
        st_fg = COL_TEXT;
    } else if (tel->fix_ok) {
        st_txt = TR(ctx, T_PILL_SYNC);
        st_bg = COL_GREEN;
    } else if (tel->frame_sync) {
        st_txt = TR(ctx, T_PILL_RX);
        st_bg = COL_CYAN;
    } else {
        st_txt = TR(ctx, T_PILL_SEARCH);
        st_bg = COL_AMBER;
    }
    fill_rect(ctx, x, 3, 68, 18, st_bg);
    draw_text_centered(ctx, x + 34, 7, st_txt, 1, st_fg);
}

static void format_wifi_summary(const strip_ctx_t *ctx, char *out, size_t cap, const ats_ui_state_t *ui,
                                const ats_ui_telemetry_t *tel)
{
    if (tel->wifi_sync_window) {
        fmt_line(out, cap, TR(ctx, T_NET_LISTEN_FMT),
                 (unsigned)(tel->wifi_sync_rem_s / 60u), (unsigned)(tel->wifi_sync_rem_s % 60u));
    } else if (tel->wifi_state == ATS_WIFI_CONNECTED && tel->wifi_ip[0] != '\0') {
        fmt_line(out, cap, "HTTP/NTP: %s", tel->wifi_ip);
    } else if (tel->wifi_state == ATS_WIFI_AP) {
        const char *ssid = tel->wifi_ssid[0] ? tel->wifi_ssid : ATS_DEFAULT_HOSTNAME;
        const char *ip = tel->wifi_ip[0] ? tel->wifi_ip : "192.168.4.1";
        fmt_line(out, cap, "AP: %s  %s", ssid, ip);
    } else if (tel->wifi_state == ATS_WIFI_CONNECTING || ui->wifi_on) {
        fmt_line(out, cap, "%s", TR(ctx, T_NET_CONNECTING));
    } else if (usb_mode_resolve((eczas_usb_mode_t)ui->usb_mode, ui->usb_custom_mask)->has_ncm) {
        fmt_line(out, cap, "USB NTP: %s", ECZAS_USB_NET_IP_STR);
    } else {
        fmt_line(out, cap, "%s", TR(ctx, T_NET_OFF));
    }
}

static uint16_t net_color(const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    if (tel->wifi_sync_window) {
        return COL_CYAN;
    }
    if (tel->wifi_state == ATS_WIFI_OFF && !ui->wifi_on &&
        usb_mode_resolve((eczas_usb_mode_t)ui->usb_mode, ui->usb_custom_mask)->has_ncm) {
        return COL_GREEN;
    }
    return (tel->wifi_state == ATS_WIFI_CONNECTED) ? COL_GREEN :
           (tel->wifi_state == ATS_WIFI_AP ? COL_PURPLE :
           (ui->wifi_on ? COL_AMBER : COL_MUTED));
}

/* Network status line + right-aligned "Synchr. :57" hint (only if it fits without overlap). */
static void draw_net_line(strip_ctx_t *ctx, int x, int y, int right_x,
                          const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    char line[64];
    format_wifi_summary(ctx, line, sizeof(line), ui, tel);
    draw_text(ctx, x, y, line, 1, net_color(ui, tel));
    if (tel->wifi_sync_auto && !tel->wifi_sync_window && tel->has_time) {
        const char *hint = TR(ctx, T_SYNC_HINT);
        int lw = ats_font_measure_px(line, 1);
        int hw = ats_font_measure_px(hint, 1);
        if (x + lw + 12 <= right_x - hw) {
            draw_text_right(ctx, right_x, y, hint, 1, COL_CYAN);
        }
    }
}

static void render_header(strip_ctx_t *ctx, const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    fill_rect(ctx, 0, 0, ATS_LCD_W, 24, COL_HDR);
    fill_rect(ctx, 0, 24, ATS_LCD_W, 1, COL_BORDER);

    if (ui->view == ATS_VIEW_MENU) {
        char idx_buf[16];
        draw_text(ctx, 8, 2, TR(ctx, T_MENU_TITLE), 2, COL_CYAN);
        snprintf(idx_buf, sizeof(idx_buf), "%u/%u",
                 (unsigned)(ats_menu_item_row(ui, (ats_menu_item_t)ui->menu_cursor) + 1u),
                 (unsigned)ats_menu_row_count(ui));
        draw_text_right(ctx, 236, 7, idx_buf, 1, COL_MUTED);
        draw_battery_widget(ctx, tel);
        return;
    }
    if (ui->view == ATS_VIEW_ECZAS_TAB) {
        draw_text(ctx, 8, 2, "PCSK-225", 2, COL_CYAN);
        draw_sync_pill(ctx, 118, ui, tel);
        draw_battery_widget(ctx, tel);
        return;
    }
    if (ui->view == ATS_VIEW_CAL) {
        char ppm_buf[20];
        draw_text(ctx, 8, 2, TR(ctx, T_CAL_TITLE), 2, COL_CYAN);
        fmt_line(ppm_buf, sizeof(ppm_buf), TR(ctx, T_CAL_PPM_FMT), (double)tel->ppm);
        draw_text_right(ctx, 236, 7, ppm_buf, 1, COL_MUTED);
        draw_battery_widget(ctx, tel);
        return;
    }

    uint16_t mode_col = (ui->mode == ATS_MODE_ECZAS_SSB) ? COL_CYAN : COL_AMBER;
    fill_rect(ctx, 4, 3, 84, 18, COL_CARD);
    draw_rect_frame(ctx, 4, 3, 84, 18, mode_col);
    draw_text_centered(ctx, 46, 7, ats_mode_label(ui->mode, ctx->lang), 1, mode_col);

    draw_sync_pill(ctx, 93, ui, tel);

    bool sync_win = tel->wifi_sync_window;
    bool wifi_act = sync_win || ui->wifi_on || (tel->wifi_state != ATS_WIFI_OFF);
    uint16_t wf_col = sync_win ? COL_CYAN :
                      (tel->wifi_state == ATS_WIFI_CONNECTED) ? COL_GREEN :
                      (tel->wifi_state == ATS_WIFI_AP ? COL_PURPLE :
                      (wifi_act ? COL_AMBER : COL_MUTED));
    fill_rect(ctx, 166, 3, 72, 18, COL_CARD);
    draw_rect_frame(ctx, 166, 3, 72, 18, wifi_act ? wf_col : COL_BORDER);
    fill_rect(ctx, 171, 14, 2, 4, wf_col);
    fill_rect(ctx, 175, 11, 2, 7, wifi_act ? wf_col : COL_OFF_PILL);
    fill_rect(ctx, 179, 8, 2, 10,
              (tel->wifi_state == ATS_WIFI_CONNECTED || tel->wifi_state == ATS_WIFI_AP) ? wf_col : COL_OFF_PILL);
    if (sync_win) {
        char cd[16];
        fmt_line(cd, sizeof(cd), TR(ctx, T_WIFI_IN_FMT),
                 (unsigned)(tel->wifi_sync_rem_s / 60u), (unsigned)(tel->wifi_sync_rem_s % 60u));
        draw_text(ctx, 185, 7, cd, 1, wf_col);
    } else {
        draw_text(ctx, 185, 7, wifi_act ? "Wi-Fi" : TR(ctx, T_OFF), 1, wf_col);
    }

    draw_battery_widget(ctx, tel);
}

static void render_clock_screen(strip_ctx_t *ctx, const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    char line[64];

    if (tel->has_time) {
        snprintf(line, sizeof(line), "%02u:%02u:%02u",
                 (unsigned)tel->hour, (unsigned)tel->minute, (unsigned)tel->second);
        draw_text_centered(ctx, ATS_LCD_W / 2, 26, line, 4, tel->fix_ok ? COL_TEXT : COL_CYAN);

        fmt_line(line, sizeof(line), "%s %02u.%02u.%04u %s",
                 ats_weekday_name(tel->year, tel->month, tel->day, ctx->lang),
                 (unsigned)tel->day, (unsigned)tel->month, (unsigned)tel->year,
                 tel->is_cest ? "CEST" : "CET");
        draw_text_centered(ctx, ATS_LCD_W / 2, 69, line, 1, COL_TEXT);

        int sec_pct = ((int)tel->second * 100) / 59;
        draw_bar(ctx, 14, 83, 292, 7, sec_pct, tel->fix_ok ? COL_GREEN : COL_CYAN);
        fill_rect(ctx, 14 + 73, 83, 1, 7, COL_BG);
        fill_rect(ctx, 14 + 146, 83, 1, 7, COL_BG);
        fill_rect(ctx, 14 + 219, 83, 1, 7, COL_BG);
    } else {
        draw_text_centered(ctx, ATS_LCD_W / 2, 26, "--:--:--", 4, COL_MUTED);
        const char *msg = TR(ctx, T_WAIT_FRAME);
        uint16_t msg_col = COL_CYAN;
        if (tel->wifi_paused_adc) {
            msg = TR(ctx, T_WIFI_PAUSES_ADC);
            msg_col = COL_PURPLE;
        } else if (ui->mode != ATS_MODE_ECZAS_SSB) {
            msg = TR(ctx, T_AM_NEEDS_PATCH);
            msg_col = COL_AMBER;
        } else if (!tel->patch_loaded) {
            msg = TR(ctx, T_NO_PATCH);
            msg_col = COL_AMBER;
        } else if (!tel->ssb_active) {
            msg = TR(ctx, T_SSB_IDLE);
            msg_col = COL_AMBER;
        }
        draw_text_centered(ctx, ATS_LCD_W / 2, 69, msg, 1, msg_col);
        draw_bar(ctx, 14, 83, 292, 7, rssi_to_pct(tel->rssi_dbuv), COL_AMBER);
    }

    fill_rect(ctx, 6, 95, 308, 45, COL_CARD);
    draw_rect_frame(ctx, 6, 95, 308, 45, COL_BORDER);

    draw_text(ctx, 12, 100, "CNR", 1, COL_CYAN);
    draw_bar(ctx, 36, 102, 66, 7, cnr_to_pct(tel->cnr_db),
             tel->cnr_db >= 14.0f ? COL_GREEN : (tel->cnr_db >= 6.0f ? COL_AMBER : COL_RED));
    snprintf(line, sizeof(line), "%+4.1f dB", (double)tel->cnr_db);
    draw_text(ctx, 108, 100, line, 1, COL_TEXT);

    snprintf(line, sizeof(line), "RSSI %2u  SNR %2u", (unsigned)tel->rssi_dbuv, (unsigned)tel->snr_db);
    draw_text_right(ctx, 306, 100, line, 1, COL_AMBER);
    fill_rect(ctx, 10, 115, 300, 1, COL_BORDER);

    draw_net_line(ctx, 12, 122, 306, ui, tel);

    fill_rect(ctx, 0, 144, ATS_LCD_W, 26, COL_HDR);
    fill_rect(ctx, 0, 144, ATS_LCD_W, 1, COL_BORDER);
    if (ui->mode == ATS_MODE_ECZAS_SSB && tel->ssb_active && !ui->speaker_on) {
        draw_text(ctx, 8, 152, TR(ctx, T_FOOT_FIXED_ADC), 1, COL_TEXT);
        draw_text_right(ctx, 314, 152, TR(ctx, T_FOOT_HOLD_MENU), 1, COL_CYAN);
    } else if (ui->mode == ATS_MODE_ECZAS_SSB && tel->ssb_active) {
        fmt_line(line, sizeof(line), TR(ctx, T_FOOT_VOL_BFO_FMT), (unsigned)ui->volume, (int)ui->bfo_hz);
        draw_text(ctx, 8, 152, line, 1, COL_TEXT);
        draw_text_right(ctx, 314, 152, TR(ctx, T_FOOT_CLICK_HOLD), 1, COL_CYAN);
    } else if (ui->mode == ATS_MODE_ECZAS_SSB) {
        /* No active SSB patch: the SI4732 is on 225 kHz AM at the user volume. */
        fmt_line(line, sizeof(line), TR(ctx, T_FOOT_VOL_AM_FMT), (unsigned)ui->volume,
                 (unsigned)ats_ui_tuned_freq_khz(ui, false));
        draw_text(ctx, 8, 152, line, 1, COL_TEXT);
        draw_text_right(ctx, 314, 152, TR(ctx, T_FOOT_CLICK_HOLD), 1, COL_CYAN);
    } else if (ui->mode == ATS_MODE_LW_TUNE) {
        fmt_line(line, sizeof(line), TR(ctx, T_FOOT_VOL_LW_FMT), (unsigned)ui->volume, (unsigned)ui->lw_freq_khz);
        draw_text(ctx, 8, 152, line, 1, COL_TEXT);
        draw_text_right(ctx, 314, 152, TR(ctx, T_FOOT_CLICK_HOLD), 1, COL_CYAN);
    } else {
        fmt_line(line, sizeof(line), TR(ctx, T_FOOT_VOL_BFO_FMT), (unsigned)ui->volume, (int)ui->bfo_hz);
        draw_text(ctx, 8, 152, line, 1, COL_TEXT);
        draw_text_right(ctx, 314, 152, TR(ctx, T_FOOT_CLICK_HOLD), 1, COL_CYAN);
    }
}

static void render_radio_screen(strip_ctx_t *ctx, const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    char line[64];

    fill_rect(ctx, 6, 28, 308, 28, COL_CARD);
    draw_rect_frame(ctx, 6, 28, 308, 28, COL_AMBER);
    if (ui->mode == ATS_MODE_LW_TUNE) {
        fmt_line(line, sizeof(line), TR(ctx, T_RADIO_LW_FMT), (unsigned)ui->lw_freq_khz);
    } else {
        fmt_line(line, sizeof(line), "%s", TR(ctx, T_RADIO_JEDYNKA));
    }
    draw_text_centered(ctx, ATS_LCD_W / 2, 32, line, 2, COL_AMBER);

    draw_text(ctx, 8, 60, TR(ctx, T_SIGNAL_QUALITY), 1, COL_CYAN);
    snprintf(line, sizeof(line), "RSSI %2u dBµV | SNR %2u dB",
             (unsigned)tel->rssi_dbuv, (unsigned)tel->snr_db);
    draw_text_right(ctx, 312, 60, line, 1, COL_TEXT);
    uint16_t sm_col = tel->rssi_dbuv >= 35u ? COL_GREEN : (tel->rssi_dbuv >= 20u ? COL_AMBER : COL_RED);
    draw_bar(ctx, 8, 72, 304, 8, rssi_to_pct(tel->rssi_dbuv), sm_col);

    fill_rect(ctx, 6, 85, 151, 26, COL_CARD);
    draw_rect_frame(ctx, 6, 85, 151, 26, ui->speaker_on ? COL_GREEN : COL_BORDER);
    fmt_line(line, sizeof(line), TR(ctx, T_SPEAKER_FMT), ui->speaker_on ? TR(ctx, T_ON) : TR(ctx, T_OFF));
    draw_text(ctx, 12, 87, line, 1, ui->speaker_on ? COL_GREEN : COL_MUTED);
    fmt_line(line, sizeof(line), TR(ctx, T_VOLUME_FMT), (unsigned)ui->volume);
    draw_text(ctx, 12, 99, line, 1, COL_TEXT);

    fill_rect(ctx, 163, 85, 151, 26, COL_CARD);
    draw_rect_frame(ctx, 163, 85, 151, 26, ui->dnr_on ? COL_GREEN : COL_BORDER);
    draw_text(ctx, 169, 87, TR(ctx, T_DNR_TITLE), 1, COL_MUTED);
    draw_text(ctx, 169, 99, ui->dnr_on ? TR(ctx, T_DNR_ON) : TR(ctx, T_DNR_OFF), 1,
              ui->dnr_on ? COL_GREEN : COL_TEXT);

    bool usb_ncm = usb_mode_resolve((eczas_usb_mode_t)ui->usb_mode, ui->usb_custom_mask)->has_ncm;
    fill_rect(ctx, 6, 114, 151, 26, COL_CARD);
    draw_rect_frame(ctx, 6, 114, 151, 26, usb_ncm ? COL_CYAN : COL_BORDER);
    draw_text(ctx, 12, 116, TR(ctx, T_USB_MODE_TITLE), 1, COL_MUTED);
    if (usb_mode_sanitize((int)ui->usb_mode) == USB_MODE_CUSTOM) {
        char funcs[24];
        (void)usb_custom_format(funcs, sizeof(funcs), usb_custom_sanitize((int)ui->usb_custom_mask));
        fmt_line(line, sizeof(line), "%s: %s", ats_usb_mode_label(USB_MODE_CUSTOM, ctx->lang), funcs);
    } else {
        fmt_line(line, sizeof(line), "%s", ats_usb_mode_label((int)ui->usb_mode, ctx->lang));
    }
    draw_text(ctx, 12, 128, line, 1, usb_ncm ? COL_CYAN : COL_TEXT);

    bool sync_win = tel->wifi_sync_window;
    bool srv_on = !sync_win && (tel->wifi_state == ATS_WIFI_CONNECTED || tel->wifi_state == ATS_WIFI_AP);
    fill_rect(ctx, 163, 114, 151, 26, COL_CARD);
    draw_rect_frame(ctx, 163, 114, 151, 26,
                    sync_win ? COL_CYAN : (srv_on ? COL_PURPLE : ((usb_ncm && !ui->wifi_on) ? COL_GREEN : COL_BORDER)));
    if (sync_win) {
        draw_text(ctx, 169, 116, TR(ctx, T_TIME_LISTEN), 1, COL_CYAN);
        fmt_line(line, sizeof(line), TR(ctx, T_WIFI_IN_LONG_FMT),
                 (unsigned)(tel->wifi_sync_rem_s / 60u), (unsigned)(tel->wifi_sync_rem_s % 60u));
        draw_text(ctx, 169, 128, line, 1, COL_AMBER);
    } else if (srv_on) {
        const char *ip = tel->wifi_ip[0] ? tel->wifi_ip : "192.168.4.1";
        draw_text(ctx, 169, 116, TR(ctx, T_SRV_ON), 1, COL_PURPLE);
        snprintf(line, sizeof(line), "http://%s", ip);
        draw_text(ctx, 169, 128, line, 1, COL_GREEN);
    } else if (usb_ncm && !ui->wifi_on) {
        draw_text(ctx, 169, 116, TR(ctx, T_SRV_USB), 1, COL_GREEN);
        draw_text(ctx, 169, 128, "http://" ECZAS_USB_NET_IP_STR, 1, COL_GREEN);
    } else {
        draw_text(ctx, 169, 116, TR(ctx, T_SRV), 1, COL_MUTED);
        if (ui->wifi_on) {
            draw_text(ctx, 169, 128, TR(ctx, T_WIFI_STARTING), 1, COL_AMBER);
        } else {
            draw_text(ctx, 169, 128, TR(ctx, T_SRV_DISABLED), 1, COL_TEXT);
        }
    }

    fill_rect(ctx, 0, 144, ATS_LCD_W, 26, COL_HDR);
    fill_rect(ctx, 0, 144, ATS_LCD_W, 1, COL_BORDER);
    fmt_line(line, sizeof(line), TR(ctx, T_FOOT_TURN_VOL_FMT), (unsigned)ui->volume);
    draw_text(ctx, 8, 152, line, 1, COL_TEXT);
    draw_text_right(ctx, 314, 152, TR(ctx, T_FOOT_CLICK_HOLD), 1, COL_CYAN);
}

static void render_antenna_screen(strip_ctx_t *ctx, const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    char line[64];

    draw_text(ctx, 8, 27, TR(ctx, T_ANT_TITLE), 1, COL_CYAN);
    snprintf(line, sizeof(line), "LCD: %s", tel->panel_name[0] ? tel->panel_name : "AUTO");
    draw_text_right(ctx, 312, 27, line, 1, COL_MUTED);

    draw_text(ctx, 8, 40, TR(ctx, T_ANT_CNR), 1, COL_TEXT);
    snprintf(line, sizeof(line), "%+5.1f dB", (double)tel->cnr_db);
    uint16_t cnr_col = tel->cnr_db >= 14.0f ? COL_GREEN : (tel->cnr_db >= 6.0f ? COL_AMBER : COL_RED);
    draw_text_right(ctx, 312, 40, line, 1, cnr_col);
    draw_bar(ctx, 8, 51, 304, 8, cnr_to_pct(tel->cnr_db), cnr_col);

    draw_text(ctx, 8, 63, TR(ctx, T_ANT_ADC), 1, COL_TEXT);
    const char *adc_badge;
    uint16_t adc_col;
    if (tel->wifi_sync_window) {
        /* ADC2 (IO11) is running again during the xx:57 time-listen window */
        fmt_line(line, sizeof(line), TR(ctx, T_ADC_LISTEN_FMT), (unsigned)tel->adc_rms_pct);
        adc_badge = line;
        adc_col = COL_CYAN;
    } else if (tel->wifi_paused_adc) {
        adc_badge = TR(ctx, T_ADC_PAUSED);
        adc_col = COL_PURPLE;
    } else if (tel->adc_rms_pct >= 15u) {
        fmt_line(line, sizeof(line), TR(ctx, T_ADC_OK_FMT), (unsigned)tel->adc_rms_pct);
        adc_badge = line;
        adc_col = COL_GREEN;
    } else if (tel->adc_rms_pct >= 5u) {
        fmt_line(line, sizeof(line), TR(ctx, T_ADC_WEAK_FMT), (unsigned)tel->adc_rms_pct);
        adc_badge = line;
        adc_col = COL_AMBER;
    } else {
        adc_badge = TR(ctx, T_ADC_NONE);
        adc_col = COL_RED;
    }
    draw_text_right(ctx, 312, 63, adc_badge, 1, adc_col);
    draw_bar(ctx, 8, 74, 304, 8, (int)tel->adc_rms_pct, adc_col);

    draw_text(ctx, 8, 86, "SI4732 RSSI / SNR", 1, COL_TEXT);
    snprintf(line, sizeof(line), "%2u dBµV | %2u dB", (unsigned)tel->rssi_dbuv, (unsigned)tel->snr_db);
    uint16_t rssi_col = tel->rssi_dbuv >= 35u ? COL_GREEN : (tel->rssi_dbuv >= 20u ? COL_AMBER : COL_RED);
    draw_text_right(ctx, 312, 86, line, 1, COL_AMBER);
    draw_bar(ctx, 8, 97, 304, 8, rssi_to_pct(tel->rssi_dbuv), rssi_col);

    fill_rect(ctx, 6, 110, 308, 30, COL_CARD);
    draw_rect_frame(ctx, 6, 110, 308, 30, COL_BORDER);
    if (tel->f_if_hz > 100.0f) {
        snprintf(line, sizeof(line), "BFO: %+d Hz | IF: %.1f Hz",
                 (int)ui->bfo_hz, (double)tel->f_if_hz);
    } else {
        snprintf(line, sizeof(line), "BFO: %+d Hz  |  SI4732: %s",
                 (int)ui->bfo_hz, tel->si4732_ok ? "OK" : TR(ctx, T_ERROR));
    }
    draw_text(ctx, 12, 113, line, 1, COL_TEXT);
    {
        char ssb_slot[24];
        char am_slot[24];

        if (tel->patch_loaded && tel->patch_bytes > 0u)
            snprintf(ssb_slot, sizeof ssb_slot, tel->ssb_active ? "%08lX %lu ON" : "%08lX %lu",
                     (unsigned long)tel->patch_crc, (unsigned long)tel->patch_bytes);
        else if (tel->patch_loaded)
            snprintf(ssb_slot, sizeof ssb_slot, tel->ssb_active ? "%08lX ON" : "%08lX",
                     (unsigned long)tel->patch_crc);
        else
            snprintf(ssb_slot, sizeof ssb_slot, "%s", TR(ctx, T_PATCH_NO));
        if (tel->am_patch_loaded && tel->am_patch_bytes > 0u)
            snprintf(am_slot, sizeof am_slot, tel->am_patch_active ? "%08lX %lu ON" : "%08lX %lu",
                     (unsigned long)tel->am_patch_crc, (unsigned long)tel->am_patch_bytes);
        else if (tel->am_patch_loaded)
            snprintf(am_slot, sizeof am_slot, tel->am_patch_active ? "%08lX ON" : "%08lX",
                     (unsigned long)tel->am_patch_crc);
        else
            snprintf(am_slot, sizeof am_slot, "%s", TR(ctx, T_PATCH_NO));
        fmt_line(line, sizeof(line), TR(ctx, T_PATCH_BOTH_FMT), ssb_slot, am_slot);
    }
    draw_text(ctx, 12, 126, line, 1,
              (tel->patch_loaded || tel->am_patch_loaded) ? COL_GREEN : COL_AMBER);

    fill_rect(ctx, 0, 144, ATS_LCD_W, 26, COL_HDR);
    fill_rect(ctx, 0, 144, ATS_LCD_W, 1, COL_BORDER);
    if (ui->mode == ATS_MODE_LW_TUNE) {
        fmt_line(line, sizeof(line), TR(ctx, T_FOOT_TURN_LW_FMT), (unsigned)ui->lw_freq_khz);
    } else {
        fmt_line(line, sizeof(line), TR(ctx, T_FOOT_TURN_BFO_FMT), (int)ui->bfo_hz, ATS_BFO_UI_STEP_HZ);
    }
    draw_text(ctx, 8, 152, line, 1, COL_AMBER);
    draw_text_right(ctx, 314, 152, TR(ctx, T_FOOT_CLICK_HOLD), 1, COL_CYAN);
}

static void draw_scrollbar(strip_ctx_t *ctx, int y, int h, uint8_t scroll, uint8_t visible, uint8_t total)
{
    fill_rect(ctx, 314, y, 4, h, COL_DARK_BAR);
    if (total <= visible) {
        fill_rect(ctx, 314, y, 4, h, COL_CYAN);
        return;
    }
    int thumb_h = (h * (int)visible) / (int)total;
    if (thumb_h < 12) thumb_h = 12;
    int max_sc = (int)(total - visible);
    int thumb_y = y + ((h - thumb_h) * (int)scroll) / max_sc;
    fill_rect(ctx, 314, thumb_y, 4, thumb_h, COL_CYAN);
}

/* Amber draft-value pill on the right of a Zakładka PCSK-225 row */
static void draw_eczas_edit_pill(strip_ctx_t *ctx, int ry, const char *val)
{
    int vw = ats_font_measure_px(val, 1) + 10;
    fill_rect(ctx, 307 - vw, ry + 2, vw, 14, COL_AMBER);
    draw_text_right(ctx, 302, ry + 4, val, 1, COL_BG);
}

/* MENU PROJEKTU row value: amber draft pill while editing, plain text otherwise */
static void draw_menu_value(strip_ctx_t *ctx, int ry, const char *val, bool editing, uint16_t idle_col)
{
    if (editing) {
        int vw = ats_font_measure_px(val, 1) + 10;
        fill_rect(ctx, 306 - vw, ry + 3, vw, 15, COL_AMBER);
        draw_text_right(ctx, 301, ry + 6, val, 1, COL_BG);
    } else {
        draw_text_right(ctx, 304, ry + 6, val, 1, idle_col);
    }
}

static void render_eczas_tab_screen(strip_ctx_t *ctx, const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    char line[64];

    /* Compact live PCSK-225 view header card (y=26..58) */
    fill_rect(ctx, 4, 26, 312, 32, COL_CARD);
    draw_rect_frame(ctx, 4, 26, 312, 32, COL_BORDER);

    if (tel->has_time) {
        snprintf(line, sizeof(line), "%02u:%02u:%02u",
                 (unsigned)tel->hour, (unsigned)tel->minute, (unsigned)tel->second);
    } else {
        snprintf(line, sizeof(line), "--:--:--");
    }
    draw_text(ctx, 10, 29, line, 1, tel->has_time ? COL_TEXT : COL_MUTED);

    snprintf(line, sizeof(line), "CNR %+4.1fdB", (double)tel->cnr_db);
    draw_text(ctx, 78, 29, line, 1, tel->cnr_db >= 14.0f ? COL_GREEN : COL_AMBER);

    if (tel->wifi_paused_adc) {
        draw_text_right(ctx, 310, 29, TR(ctx, T_IO11_PAUSED), 1, COL_PURPLE);
    } else {
        snprintf(line, sizeof(line), "IO11: %u%%", (unsigned)tel->adc_rms_pct);
        draw_text_right(ctx, 310, 29, line, 1, tel->adc_rms_pct >= 15u ? COL_GREEN : COL_AMBER);
    }

    if (tel->wifi_sync_window) {
        fmt_line(line, sizeof(line), TR(ctx, T_TAB_LISTEN_FMT),
                 (unsigned)(tel->wifi_sync_rem_s / 60u), (unsigned)(tel->wifi_sync_rem_s % 60u));
        draw_text(ctx, 10, 44, line, 1, COL_CYAN);
    } else {
        draw_net_line(ctx, 10, 44, 310, ui, tel);
    }

    /* Scrollable graphical checkbox list (4 visible rows, y=61..140) */
    for (int slot = 0; slot < ATS_ECZAS_VISIBLE_ROWS; ++slot) {
        int idx = (int)ui->eczas_scroll + slot;
        if (idx >= ATS_ECZAS_TAB_COUNT) {
            break;
        }
        int ry = 61 + slot * 20;
        bool sel = (idx == (int)ui->eczas_cursor);
        fill_rect(ctx, 4, ry, 306, 18, sel ? COL_CARD_HI : COL_CARD);
        if (sel) {
            fill_rect(ctx, 4, ry, 3, 18, COL_CYAN);
            draw_rect_frame(ctx, 4, ry, 306, 18, COL_CYAN);
        }

        ats_eczas_tab_item_t item = (ats_eczas_tab_item_t)idx;
        bool editing = sel && ui->eczas_editing && item <= ATS_ECZAS_SPEAKER;
        if (editing) {
            fill_rect(ctx, 4, ry, 3, 18, COL_AMBER);
            draw_rect_frame(ctx, 4, ry, 306, 18, COL_AMBER);
        }
        if (item == ATS_ECZAS_USB_MODE) {
            const char *val = ats_usb_mode_label((int)(editing ? ui->edit_val : ui->usb_mode), ctx->lang);
            draw_text(ctx, 12, ry + 4, "•", 1, COL_CYAN);
            draw_text(ctx, 28, ry + 4, ats_eczas_tab_label(item, ctx->lang), 1, sel ? COL_TEXT : COL_MUTED);
            if (editing) {
                draw_eczas_edit_pill(ctx, ry, val);
            } else {
                draw_text_right(ctx, 304, ry + 4, val, 1, sel ? COL_AMBER : COL_TEXT);
            }
        } else if (item <= ATS_ECZAS_SPEAKER) {
            bool checked = editing                       ? (ui->edit_val != 0) :
                           (item == ATS_ECZAS_HTTP_WIFI) ? ui->wifi_on :
                           (item == ATS_ECZAS_DNR)       ? ui->dnr_on :
                                                           ui->speaker_on;
            draw_checkbox(ctx, 10, ry + 3, checked, sel);
            draw_text(ctx, 28, ry + 4, ats_eczas_tab_label(item, ctx->lang), 1, sel ? COL_TEXT : COL_MUTED);
            if (editing) {
                draw_eczas_edit_pill(ctx, ry, checked ? TR(ctx, T_ON) : TR(ctx, T_OFF));
            } else if (item == ATS_ECZAS_HTTP_WIFI && checked && tel->wifi_sync_window) {
                draw_text_right(ctx, 304, ry + 4, TR(ctx, T_PILL_LISTEN), 1, COL_CYAN);
            } else {
                draw_text_right(ctx, 304, ry + 4, checked ? TR(ctx, T_ON) : TR(ctx, T_OFF), 1,
                                checked ? COL_GREEN : COL_MUTED);
            }
        } else {
            const char *ico = (item == ATS_ECZAS_BACK) ? "←" : "→";
            draw_text(ctx, 12, ry + 4, ico, 1, COL_CYAN);
            draw_text(ctx, 28, ry + 4, ats_eczas_tab_label(item, ctx->lang), 1, sel ? COL_CYAN : COL_TEXT);
        }
    }

    draw_scrollbar(ctx, 61, 78, ui->eczas_scroll, ATS_ECZAS_VISIBLE_ROWS, ATS_ECZAS_TAB_COUNT);

    fill_rect(ctx, 0, 144, ATS_LCD_W, 26, COL_HDR);
    fill_rect(ctx, 0, 144, ATS_LCD_W, 1, COL_BORDER);
    if (ui->eczas_editing) {
        draw_text(ctx, 8, 152,
                  TR(ctx, (ui->eczas_cursor == (uint8_t)ATS_ECZAS_USB_MODE) ? T_EDIT_HINT_USB : T_EDIT_HINT),
                  1, COL_AMBER);
    } else {
        draw_text(ctx, 8, 152, TR(ctx, T_TAB_FOOT), 1, COL_TEXT);
        draw_text_right(ctx, 314, 152, TR(ctx, T_TAB_FOOT_HOLD), 1, COL_CYAN);
    }
}

static void render_ant_tune_footer(strip_ctx_t *ctx, const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    char line[64];
    uint16_t col = COL_TEXT;
    if (ui->ant_tune_busy) {
        fmt_line(line, sizeof(line), TR(ctx, T_ANT_SCAN_FMT),
                 (unsigned)tel->ant_tune_pct, (unsigned)tel->rssi_dbuv);
        col = COL_AMBER;
    } else if (tel->ant_res == (uint8_t)ATS_ANT_RES_MANUAL && ui->antcap == tel->ant_res_cap) {
        fmt_line(line, sizeof(line), TR(ctx, T_ANT_RES_MANUAL_FMT),
                 (unsigned)tel->ant_res_cap, (unsigned)tel->ant_res_rssi, (unsigned)tel->ant_res_snr,
                 (unsigned)tel->ant_auto_rssi, (unsigned)tel->ant_auto_snr);
        col = COL_GREEN;
    } else if (tel->ant_res == (uint8_t)ATS_ANT_RES_AUTO && ui->antcap == 0u) {
        fmt_line(line, sizeof(line), TR(ctx, T_ANT_RES_AUTO_FMT),
                 (unsigned)tel->ant_auto_rssi, (unsigned)tel->ant_auto_snr);
        col = COL_GREEN;
    } else if (tel->ant_res == (uint8_t)ATS_ANT_RES_CANCEL) {
        fmt_line(line, sizeof(line), "%s", TR(ctx, T_ANT_CANCEL));
        col = COL_AMBER;
    } else if (tel->ant_res == (uint8_t)ATS_ANT_RES_FAIL) {
        fmt_line(line, sizeof(line), "%s", TR(ctx, T_ANT_FAIL));
        col = COL_RED;
    } else if (ui->antcap != 0u) {
        fmt_line(line, sizeof(line), TR(ctx, T_ANT_MANUAL_FMT), (unsigned)ui->antcap);
        col = COL_CYAN;
    } else {
        fmt_line(line, sizeof(line), "%s", TR(ctx, T_ANT_HINT));
        col = COL_MUTED;
    }
    draw_text(ctx, 8, 152, line, 1, col);
}

static void render_menu_screen(strip_ctx_t *ctx, const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    char val_buf[32];

    int rows = (int)ats_menu_row_count(ui);
    for (int slot = 0; slot < ATS_MENU_VISIBLE_ROWS; ++slot) {
        int idx = (int)ui->menu_scroll + slot;
        if (idx >= rows) {
            break;
        }
        int ry = 26 + slot * 23;
        ats_menu_item_t item = ats_menu_row_item(ui, (uint8_t)idx);
        bool sel = ((int)item == (int)ui->menu_cursor);
        bool editing = sel && ui->menu_editing;
        uint8_t cust_bit = ats_menu_usb_cust_bit(item);

        fill_rect(ctx, 4, ry, 306, 21, sel ? COL_CARD_HI : COL_CARD);
        if (sel) {
            fill_rect(ctx, 4, ry, 4, 21, editing ? COL_AMBER : COL_CYAN);
            draw_rect_frame(ctx, 4, ry, 306, 21, editing ? COL_AMBER : COL_CYAN);
        }

        bool is_chk = (item == ATS_MENU_WIFI || item == ATS_MENU_DNR || item == ATS_MENU_SPEAKER ||
                       cust_bit != 0u);
        if (is_chk) {
            bool checked = editing                  ? (ui->edit_val != 0) :
                           (cust_bit != 0u)         ? ((usb_custom_sanitize((int)ui->usb_custom_mask) & cust_bit) != 0u) :
                           (item == ATS_MENU_WIFI)  ? ui->wifi_on :
                           (item == ATS_MENU_DNR)   ? ui->dnr_on :
                                                      ui->speaker_on;
            draw_checkbox(ctx, 10, ry + 4, checked, sel);
            draw_text(ctx, 28, ry + 6, ats_menu_item_label(item, ctx->lang), 1, sel ? COL_TEXT : COL_MUTED);
            fill_rect(ctx, 260, ry + 3, 44, 15, editing ? COL_AMBER : (checked ? COL_GREEN : COL_OFF_PILL));
            draw_text_centered(ctx, 282, ry + 6, checked ? TR(ctx, T_ON) : TR(ctx, T_OFF), 1,
                               (editing || checked) ? COL_BG : COL_TEXT);
        } else {
            uint16_t lbl_col = (item == ATS_MENU_ECZAS_TAB || item == ATS_MENU_CAL) ? COL_CYAN : (sel ? COL_TEXT : COL_MUTED);
            uint16_t idle_col = sel ? COL_AMBER : COL_TEXT;
            draw_text(ctx, 12, ry + 6, ats_menu_item_label(item, ctx->lang), 1, lbl_col);
            if (item == ATS_MENU_ECZAS_TAB || item == ATS_MENU_CAL) {
                draw_text_right(ctx, 304, ry + 6, TR(ctx, T_OPEN), 1, COL_CYAN);
            } else if (item == ATS_MENU_MODE) {
                ats_radio_mode_t m = editing ? (ats_radio_mode_t)ui->edit_val : ui->mode;
                const char *mlbl = (m == ATS_MODE_ECZAS_SSB && !tel->patch_loaded)
                                       ? TR(ctx, T_NO_PATCH_MODE)
                                       : ats_mode_label(m, ctx->lang);
                uint16_t mcol = (m == ATS_MODE_ECZAS_SSB && tel->patch_loaded && tel->ssb_active)
                                    ? COL_CYAN : COL_AMBER;
                draw_menu_value(ctx, ry, mlbl, editing, mcol);
            } else if (item == ATS_MENU_ROTATION) {
                bool r180 = editing ? (ui->edit_val != 0) : ui->rotate_180;
                draw_menu_value(ctx, ry, r180 ? "180°" : "0°", editing, idle_col);
            } else if (item == ATS_MENU_ENCODER) {
                bool half = editing ? (ui->edit_val != 0) : ui->enc_half_step;
                draw_menu_value(ctx, ry, half ? TR(ctx, T_ENC_HALF) : TR(ctx, T_ENC_FULL), editing, idle_col);
            } else if (item == ATS_MENU_LANG) {
                ats_lang_t lg = ats_lang_sanitize(editing ? (int)ui->edit_val : (int)ui->lang);
                draw_menu_value(ctx, ry, ats_lang_name(lg), editing, idle_col);
            } else if (item == ATS_MENU_BOOTLOADER) {
                draw_text_right(ctx, 304, ry + 6, TR(ctx, T_ENTER), 1, sel ? COL_AMBER : COL_MUTED);
            } else if (item == ATS_MENU_BACK) {
                draw_text_right(ctx, 304, ry + 6, "←", 1, sel ? COL_CYAN : COL_MUTED);
            } else if (item == ATS_MENU_ANT_TUNE) {
                uint16_t acol = sel ? COL_AMBER : COL_TEXT;
                if (ui->ant_tune_busy) {
                    fmt_line(val_buf, sizeof(val_buf), TR(ctx, T_SCAN_PCT_FMT), (unsigned)tel->ant_tune_pct);
                    acol = COL_AMBER;
                } else if (ui->antcap != 0u) {
                    snprintf(val_buf, sizeof(val_buf), "%u", (unsigned)ui->antcap);
                    acol = COL_CYAN;
                } else if (tel->antcap_read != 0u) {
                    snprintf(val_buf, sizeof(val_buf), "AUTO (%u)", (unsigned)tel->antcap_read);
                } else {
                    snprintf(val_buf, sizeof(val_buf), "AUTO");
                }
                draw_text_right(ctx, 304, ry + 6, val_buf, 1, acol);
            } else {
                if (item == ATS_MENU_USB_MODE) {
                    fmt_line(val_buf, sizeof(val_buf), "%s",
                             ats_usb_mode_label((int)(editing ? ui->edit_val : ui->usb_mode), ctx->lang));
                } else if (item == ATS_MENU_VOLUME) {
                    snprintf(val_buf, sizeof(val_buf), "%u/63", (unsigned)(editing ? ui->edit_val : ui->volume));
                } else if (item == ATS_MENU_BFO) {
                    snprintf(val_buf, sizeof(val_buf), "%+d Hz", (int)(editing ? ui->edit_val : ui->bfo_hz));
                } else if (item == ATS_MENU_LW_FREQ) {
                    snprintf(val_buf, sizeof(val_buf), "%u kHz",
                             (unsigned)(editing ? ui->edit_val : ui->lw_freq_khz));
                } else {
                    snprintf(val_buf, sizeof(val_buf), "%u%%",
                             (unsigned)(editing ? ui->edit_val : ui->backlight_pct));
                }
                draw_menu_value(ctx, ry, val_buf, editing, idle_col);
            }
        }
    }

    draw_scrollbar(ctx, 26, 113, ui->menu_scroll, ATS_MENU_VISIBLE_ROWS, (uint8_t)rows);

    fill_rect(ctx, 0, 144, ATS_LCD_W, 26, COL_HDR);
    fill_rect(ctx, 0, 144, ATS_LCD_W, 1, COL_BORDER);
    if (ui->menu_editing) {
        bool usb_row = (ui->menu_cursor == (uint8_t)ATS_MENU_USB_MODE) ||
                       ats_menu_usb_cust_bit((ats_menu_item_t)ui->menu_cursor) != 0u;
        draw_text(ctx, 8, 152, TR(ctx, usb_row ? T_EDIT_HINT_USB : T_EDIT_HINT), 1, COL_AMBER);
    } else if (ui->menu_cursor == (uint8_t)ATS_MENU_ANT_TUNE) {
        render_ant_tune_footer(ctx, ui, tel);
    } else if (ui->wifi_on || tel->wifi_state != ATS_WIFI_OFF) {
        char net_line[64];
        format_wifi_summary(ctx, net_line, sizeof(net_line), ui, tel);
        uint16_t nc = tel->wifi_sync_window ? COL_CYAN :
                      (tel->wifi_state == ATS_WIFI_CONNECTED) ? COL_GREEN :
                      (tel->wifi_state == ATS_WIFI_AP ? COL_PURPLE : COL_AMBER);
        draw_text(ctx, 8, 152, net_line, 1, nc);
    } else {
        draw_text(ctx, 8, 152, TR(ctx, T_MENU_FOOT), 1, COL_MUTED);
    }
}

static void cal_row_value(const ats_ui_state_t *ui, ats_cal_item_t item, char *dst, size_t cap)
{
    switch (item) {
        case ATS_CAL_LOCATOR:
            if (eczas_cal_format_locator(ui->cal_lat_deg, ui->cal_lon_deg, dst, cap) != 0) {
                snprintf(dst, cap, "------");
            }
            break;
        case ATS_CAL_LAT:
            if (eczas_cal_format_lat_edit(ui->cal_lat_deg, dst, cap) != 0) {
                snprintf(dst, cap, "+00.0000N");
            }
            break;
        case ATS_CAL_LON:
            if (eczas_cal_format_lon_edit(ui->cal_lon_deg, dst, cap) != 0) {
                snprintf(dst, cap, "+000.0000E");
            }
            break;
        case ATS_CAL_ANALOG:
            (void)eczas_cal_format_delay_edit(ui->cal_analog_us, dst, cap);
            break;
        case ATS_CAL_PROP:
            (void)eczas_cal_format_delay_edit(ui->cal_prop_us, dst, cap);
            break;
        default:
            dst[0] = 0;
            break;
    }
}

static void render_cal_screen(strip_ctx_t *ctx, const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    char loc[8];
    char summary[384];
    char val[16];
    int i;

    fill_rect(ctx, 4, 26, 312, 18, COL_CARD);
    draw_rect_frame(ctx, 4, 26, 312, 18, COL_BORDER);
    if (eczas_cal_format_locator(ui->cal_lat_deg, ui->cal_lon_deg, loc, sizeof loc) != 0) {
        snprintf(loc, sizeof loc, "------");
    }
    if (tel->f_if_hz > 100.0f) {
        snprintf(summary, sizeof summary, "LOC %s  A %ld  P %ld%s  SI %+.1f", loc,
                 (long)ui->cal_analog_us, (long)ui->cal_prop_us,
                 ui->cal_prop_auto ? " AUTO" : "", (double)tel->si_ppm);
    } else {
        snprintf(summary, sizeof summary, "LOC %s  A %ld  P %ld%s", loc,
                 (long)ui->cal_analog_us, (long)ui->cal_prop_us, ui->cal_prop_auto ? " AUTO" : "");
    }
    draw_text(ctx, 10, 30, summary, 1, COL_TEXT);

    if (ui->cal_editing) {
        int x = 16;
        fill_rect(ctx, 4, 48, 312, 92, COL_CARD);
        draw_rect_frame(ctx, 4, 48, 312, 92, COL_AMBER);
        draw_text(ctx, 12, 54, ats_cal_item_label((ats_cal_item_t)ui->cal_cursor, ctx->lang), 1, COL_AMBER);
        for (i = 0; i < (int)ui->cal_edit_len; ++i) {
            char cell[2] = { ui->cal_edit_text[i], 0 };
            bool cur = (i == (int)ui->cal_edit_cursor);
            int cw = 18;
            if (cur) {
                fill_rect(ctx, x - 2, 78, cw, 22, COL_AMBER);
                draw_text(ctx, x, 82, cell, 2, COL_BG);
            } else {
                draw_text(ctx, x, 82, cell, 2, COL_TEXT);
            }
            x += cw;
        }
    } else {
        for (int slot = 0; slot < ATS_CAL_VISIBLE_ROWS; ++slot) {
            int idx = (int)ui->cal_scroll + slot;
            int ry;
            bool sel;
            ats_cal_item_t item;
            if (idx >= ATS_CAL_COUNT) {
                break;
            }
            ry = 48 + slot * 18;
            sel = (idx == (int)ui->cal_cursor);
            item = (ats_cal_item_t)idx;
            fill_rect(ctx, 4, ry, 306, 16, sel ? COL_CARD_HI : COL_CARD);
            if (sel) {
                fill_rect(ctx, 4, ry, 3, 16, COL_CYAN);
                draw_rect_frame(ctx, 4, ry, 306, 16, COL_CYAN);
            }
            draw_text(ctx, 12, ry + 3, ats_cal_item_label(item, ctx->lang), 1, sel ? COL_TEXT : COL_MUTED);
            if (item == ATS_CAL_AUTO) {
                draw_text_right(ctx, 304, ry + 3,
                                ui->cal_prop_auto ? TR(ctx, T_CAL_AUTO_ON) : TR(ctx, T_CAL_AUTO_OFF),
                                1, ui->cal_prop_auto ? COL_GREEN : COL_MUTED);
            } else if (item == ATS_CAL_BACK) {
                draw_text_right(ctx, 304, ry + 3, "←", 1, sel ? COL_CYAN : COL_MUTED);
            } else {
                cal_row_value(ui, item, val, sizeof val);
                draw_text_right(ctx, 304, ry + 3, val, 1, sel ? COL_AMBER : COL_TEXT);
            }
        }
        draw_scrollbar(ctx, 48, 88, ui->cal_scroll, ATS_CAL_VISIBLE_ROWS, ATS_CAL_COUNT);
    }

    fill_rect(ctx, 0, 144, ATS_LCD_W, 26, COL_HDR);
    fill_rect(ctx, 0, 144, ATS_LCD_W, 1, COL_BORDER);
    draw_text(ctx, 8, 152, TR(ctx, ui->cal_editing ? T_CAL_EDIT_HINT : T_CAL_FOOT), 1,
              ui->cal_editing ? COL_AMBER : COL_TEXT);
}

static void render_usb_reboot_overlay(strip_ctx_t *ctx, const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel)
{
    char line[64];
    bool boot = (tel->usb_reboot == (uint8_t)ATS_USB_REBOOT_BOOTLOADER);
    uint16_t col = boot ? COL_AMBER : COL_CYAN;

    fill_rect(ctx, 14, 44, 292, 84, COL_CARD);
    draw_rect_frame(ctx, 14, 44, 292, 84, col);
    draw_rect_frame(ctx, 15, 45, 290, 82, col);
    if (boot) {
        draw_text_centered(ctx, ATS_LCD_W / 2, 52, TR(ctx, T_BOOT_TITLE), 2, col);
        draw_text_centered(ctx, ATS_LCD_W / 2, 80, TR(ctx, T_BOOT_FLASH), 1, COL_TEXT);
        draw_text_centered(ctx, ATS_LCD_W / 2, 94, TR(ctx, T_BOOT_PORT), 1, COL_MUTED);
        draw_text_centered(ctx, ATS_LCD_W / 2, 110, TR(ctx, T_BOOT_EXIT), 1, COL_MUTED);
    } else {
        const eczas_usb_mode_info_t *mi = usb_mode_resolve((eczas_usb_mode_t)ui->usb_mode, ui->usb_custom_mask);
        draw_text_centered(ctx, ATS_LCD_W / 2, 52, TR(ctx, T_USB_TITLE), 2, col);
        fmt_line(line, sizeof(line), TR(ctx, T_USB_RESTART_FMT), ats_usb_mode_label((int)mi->mode, ctx->lang));
        draw_text_centered(ctx, ATS_LCD_W / 2, 80, line, 1, COL_TEXT);
        snprintf(line, sizeof(line), "%s | PID 0x%04X", mi->profile, (unsigned)mi->pid);
        draw_text_centered(ctx, ATS_LCD_W / 2, 94, line, 1, COL_MUTED);
        draw_text_centered(ctx, ATS_LCD_W / 2, 110, TR(ctx, T_USB_DETECT), 1, COL_MUTED);
    }
}

void ats_ui_render_strip(const ats_ui_state_t *ui,
                         const ats_ui_telemetry_t *tel,
                         int y0,
                         int strip_h,
                         uint16_t *rgb565_buf,
                         bool swap_bytes)
{
    if (ui == NULL || tel == NULL || rgb565_buf == NULL || strip_h <= 0) {
        return;
    }
    if (y0 < 0 || y0 >= ATS_LCD_H) {
        return;
    }
    if (y0 + strip_h > ATS_LCD_H) {
        strip_h = ATS_LCD_H - y0;
    }

    strip_ctx_t ctx = {y0, strip_h, rgb565_buf, swap_bytes, ats_lang_sanitize((int)ui->lang)};
    fill_rect(&ctx, 0, y0, ATS_LCD_W, strip_h, COL_BG);

    render_header(&ctx, ui, tel);
    switch (ui->view) {
        case ATS_VIEW_RADIO:     render_radio_screen(&ctx, ui, tel); break;
        case ATS_VIEW_ANTENNA:   render_antenna_screen(&ctx, ui, tel); break;
        case ATS_VIEW_MENU:      render_menu_screen(&ctx, ui, tel); break;
        case ATS_VIEW_ECZAS_TAB: render_eczas_tab_screen(&ctx, ui, tel); break;
        case ATS_VIEW_CAL:       render_cal_screen(&ctx, ui, tel); break;
        case ATS_VIEW_CLOCK:
        default:                 render_clock_screen(&ctx, ui, tel); break;
    }
    if (tel->usb_reboot != (uint8_t)ATS_USB_REBOOT_NONE) {
        render_usb_reboot_overlay(&ctx, ui, tel);
    }
}

#include "ats_mini_font.h"
#include "ats_mini_ui.h"
#include "eczas_app/cal.h"
#include "usb_mode_proto.h"
#include "si4732_proto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                               \
    do {                                                                          \
        if (!(cond)) {                                                            \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
            exit(1);                                                              \
        }                                                                         \
    } while (0)

static void test_si4732_builders_and_parsers(void)
{
    uint8_t buf[8];

    CHECK(si4732_build_power_up_am(buf) == 3u);
    CHECK(buf[0] == 0x01u && buf[1] == 0x11u && buf[2] == 0x05u);

    CHECK(si4732_build_power_up_ssb_patch(buf) == 3u);
    CHECK(buf[0] == 0x01u && buf[1] == 0x31u && buf[2] == 0x05u);

    CHECK(si4732_build_power_down(buf) == 1u && buf[0] == 0x11u);
    CHECK(si4732_build_get_rev(buf) == 1u && buf[0] == 0x10u);
    CHECK(si4732_build_get_int_status(buf) == 1u && buf[0] == SI4732_CMD_GET_INT_STATUS);
    CHECK(si4732_status_has_stc(0x81u));
    CHECK(!si4732_status_has_stc(0x80u)); /* CTS without STCINT */
    CHECK(!si4732_status_has_stc(0x01u)); /* STCINT without CTS */
    CHECK(!si4732_status_has_stc(0xC1u)); /* ERR bit set */

    CHECK(si4732_build_am_deemphasis(buf, SI4732_AM_DEEMPHASIS_50US) == 6u);
    CHECK(buf[0] == 0x12u && buf[2] == 0x31u && buf[3] == 0x00u && buf[4] == 0x00u && buf[5] == 0x01u);

    CHECK(si4732_build_am_avc_max_gain(buf, SI4732_AM_AVC_MAX_GAIN_LW) == 6u);
    CHECK(buf[0] == 0x12u && buf[2] == 0x31u && buf[3] == 0x03u && buf[4] == 0x78u && buf[5] == 0x00u);

    CHECK(si4732_build_am_tune_freq(buf, 225u) == 6u);
    CHECK(buf[0] == 0x40u && buf[1] == 0x00u && buf[2] == 0x00u && buf[3] == 225u);

    CHECK(si4732_build_am_tune_freq(buf, 10u) == 6u);
    CHECK(buf[2] == 0x00u && buf[3] == 150u);
    CHECK(si4732_build_am_tune_freq(buf, 60000u) == 6u);
    CHECK(((uint16_t)buf[2] << 8 | buf[3]) == 30000u);

    CHECK(si4732_build_ssb_tune_freq(buf, 224u, true) == 6u);
    CHECK(buf[0] == 0x40u && buf[1] == 0x80u && buf[2] == 0x00u && buf[3] == 224u);
    CHECK(si4732_build_ssb_tune_freq(buf, 224u, false) == 6u);
    CHECK(buf[1] == 0x40u);

    CHECK(si4732_build_ssb_bfo(buf, -100) == 6u);
    CHECK(buf[0] == 0x12u && buf[2] == 0x01u && buf[3] == 0x00u);
    CHECK((int16_t)(((uint16_t)buf[4] << 8) | buf[5]) == -100);
    CHECK(si4732_build_ssb_bfo(buf, 25000) == 6u);
    CHECK((int16_t)(((uint16_t)buf[4] << 8) | buf[5]) == SI4732_BFO_MAX_HZ);

    CHECK(si4732_build_volume(buf, 99u) == 6u);
    CHECK(buf[5] == 63u);
    CHECK(si4732_build_hard_mute(buf, true, false) == 6u);
    CHECK(buf[5] == 0x02u);

    /* C2: Verified AN332 / pu2clr SSB_MODE (0x0101) bit layout */
    CHECK(SI4732_ECZAS_BFO_DEFAULT == -11);
    CHECK(SI4732_ECZAS_FIXED_VOL == 58u);
    CHECK(si4732_build_ssb_mode(buf, 1u, true, true) == 6u);
    uint16_t mode_val = (uint16_t)(((uint16_t)buf[4] << 8) | buf[5]);
    CHECK(mode_val == 0x9011u);
    CHECK((mode_val & SI4732_SSB_MODE_DSP_AFCDIS) != 0u);  /* bit 15 = 1 (SSB, AFC off) */
    CHECK((mode_val & SI4732_SSB_MODE_AVCEN) != 0u);       /* bit 12 = 1 */
    CHECK(((mode_val >> SI4732_SSB_MODE_SBCUTFLT_SH) & 0x0Fu) == 1u); /* bits 7:4 = 1 */
    CHECK((mode_val & SI4732_SSB_MODE_AUDIOBW_MASK) == 1u);/* bits 3:0 = 1 (2.2 kHz) */

    CHECK(si4732_build_ssb_mode(buf, 1u, false, true) == 6u);
    CHECK((uint16_t)(((uint16_t)buf[4] << 8) | buf[5]) == 0x8011u);

    CHECK(si4732_build_ssb_mode(buf, 1u, false, false) == 6u);
    CHECK((uint16_t)(((uint16_t)buf[4] << 8) | buf[5]) == 0x8001u);

    const uint8_t rev_ok[9] = {0x80u, 32u, '3', '0', 0x01u, 0x02u, '4', '0', 'A'};
    si4732_rev_t rev;
    CHECK(si4732_parse_rev(rev_ok, &rev));
    CHECK(rev.part_number == 32u && rev.patch_id == 0x0102u && rev.chip_rev == 'A');
    const uint8_t rev_err[9] = {0xC0u, 32u, 0, 0, 0, 0, 0, 0, 0};
    CHECK(!si4732_parse_rev(rev_err, &rev));

    const uint8_t rsq_ok[8] = {0x81u, 0x00u, 0x09u, 0x00u, 54u, 22u, 0x00u, 0x00u};
    si4732_rsq_t rsq;
    CHECK(si4732_parse_rsq(rsq_ok, &rsq));
    CHECK(rsq.valid && rsq.soft_mute && rsq.rssi_dbuv == 54u && rsq.snr_db == 22u);
}

static void test_si4732_patch_validation_and_hex(void)
{
    const uint8_t vec[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK(si4732_crc32(vec, sizeof(vec)) == 0xCBF43926u);

    /* LEN=7, one payload row, then the mandatory final LEN=0 header. */
    const uint8_t good_patch[24] = {
        0x15u, 0x00u, 0x00u, 0x07u, 0xCAu, 0x00u, 0x00u, 0x00u,
        0x16u, 0x11u, 0x22u, 0x33u, 0x44u, 0x55u, 0x66u, 0x77u,
        0x15u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    };
    uint32_t crc = si4732_crc32(good_patch, sizeof(good_patch));
    CHECK(si4732_patch_validate(good_patch, sizeof(good_patch), crc, true));
    CHECK(!si4732_patch_validate(good_patch, sizeof(good_patch), crc ^ 1u, true));
    CHECK(!si4732_patch_validate(good_patch, 16u, 0u, false));
    CHECK(!si4732_patch_framing_ok(good_patch, 16u));

    uint8_t bad_patch[24];
    memcpy(bad_patch, good_patch, sizeof(bad_patch));
    bad_patch[8] = 0x99u;
    CHECK(!si4732_patch_validate(bad_patch, sizeof(bad_patch), 0u, false));
    memcpy(bad_patch, good_patch, sizeof(bad_patch));
    bad_patch[3] = 0x04u; /* LEN=4 leaves nonzero padding in the payload row */
    CHECK(!si4732_patch_validate(bad_patch, sizeof(bad_patch), 0u, false));
    memcpy(bad_patch, good_patch, sizeof(bad_patch));
    bad_patch[16] = 0x16u; /* missing final LEN=0 header */
    CHECK(!si4732_patch_validate(bad_patch, sizeof(bad_patch), 0u, false));

    uint8_t decoded[16];
    int n = si4732_hex_decode("15 00:00,04 CA000000", decoded, sizeof(decoded));
    CHECK(n == 8);
    CHECK(decoded[0] == 0x15u && decoded[4] == 0xCAu);
    CHECK(si4732_hex_decode("123", decoded, sizeof(decoded)) == -1);
    CHECK(si4732_hex_decode("ZZ", decoded, sizeof(decoded)) == -1);

    CHECK(SI4732_MAX_PATCH_BYTES == 16384u);
    CHECK(si4732_patch_len_ok(8u));
    CHECK(si4732_patch_len_ok(16384u));
    CHECK(!si4732_patch_len_ok(0u));
    CHECK(!si4732_patch_len_ok(12u));
    CHECK(!si4732_patch_len_ok(16392u));

    uint8_t *big = (uint8_t *)malloc(16384u);
    CHECK(big != NULL);
    /* 16384 bytes: header, 2046 payload rows (LEN=14322), final LEN=0. */
    memset(big, 0, 16384u);
    big[0] = 0x15u;
    big[2] = (uint8_t)(14322u >> 8);
    big[3] = (uint8_t)(14322u & 0xFFu);
    for (size_t off = 8u; off < 16376u; off += 8u) {
        big[off] = 0x16u;
    }
    big[16376] = 0x15u;
    CHECK(si4732_patch_validate(big, 16384u, si4732_crc32(big, 16384u), true));
    /* 16376 bytes: header, 2045 payload rows (LEN=14315), final LEN=0. */
    memset(big, 0, 16384u);
    big[0] = 0x15u;
    big[2] = (uint8_t)(14315u >> 8);
    big[3] = (uint8_t)(14315u & 0xFFu);
    for (size_t off = 8u; off < 16368u; off += 8u) {
        big[off] = 0x16u;
    }
    big[16368] = 0x15u;
    CHECK(si4732_patch_validate(big, 16376u, 0u, false));
    big[8] = 0x99u;
    CHECK(!si4732_patch_validate(big, 16376u, 0u, false));
    free(big);

    uint8_t over[16392];
    memset(over, 0, sizeof(over));
    for (size_t off = 0u; off < sizeof(over); off += 8u) {
        over[off] = 0x16u;
    }
    CHECK(!si4732_patch_validate(over, sizeof(over), 0u, false));
}

static void test_si4732_patch_cli_and_slots(void)
{
    si4732_patch_cli_t cli;

    CHECK(si4732_patch_cli_parse("PATCH BEGIN 16 AABBCCDD", &cli));
    CHECK(cli.slot == SI4732_PATCH_SLOT_SSB && cli.cmd == SI4732_PATCH_CLI_BEGIN);
    CHECK(cli.begin_len == 16u && cli.begin_crc == 0xAABBCCDDu);

    CHECK(si4732_patch_cli_parse("patch ssb begin 16384 1", &cli));
    CHECK(cli.slot == SI4732_PATCH_SLOT_SSB && cli.cmd == SI4732_PATCH_CLI_BEGIN);
    CHECK(cli.begin_len == 16384u && cli.begin_crc == 1u);

    CHECK(si4732_patch_cli_parse("PATCH AM BEGIN 24 ff", &cli));
    CHECK(cli.slot == SI4732_PATCH_SLOT_AM && cli.cmd == SI4732_PATCH_CLI_BEGIN);
    CHECK(cli.begin_len == 24u && cli.begin_crc == 0xFFu);

    CHECK(si4732_patch_cli_parse("PATCH DATA 15000000", &cli));
    CHECK(cli.slot == SI4732_PATCH_SLOT_SSB && cli.cmd == SI4732_PATCH_CLI_DATA);
    CHECK(cli.data_hex != NULL && strcmp(cli.data_hex, "15000000") == 0);

    CHECK(si4732_patch_cli_parse("PATCH AM DATA 16 11", &cli));
    CHECK(cli.slot == SI4732_PATCH_SLOT_AM && cli.cmd == SI4732_PATCH_CLI_DATA);

    CHECK(si4732_patch_cli_parse("PATCH END", &cli) && cli.cmd == SI4732_PATCH_CLI_END);
    CHECK(si4732_patch_cli_parse("PATCH SSB END", &cli) && cli.slot == SI4732_PATCH_SLOT_SSB);
    CHECK(si4732_patch_cli_parse("PATCH AM END", &cli) && cli.slot == SI4732_PATCH_SLOT_AM);
    CHECK(si4732_patch_cli_parse("PATCH CLEAR", &cli) && cli.cmd == SI4732_PATCH_CLI_CLEAR);
    CHECK(si4732_patch_cli_parse("PATCH AM CLEAR", &cli) && cli.slot == SI4732_PATCH_SLOT_AM);
    CHECK(si4732_patch_cli_parse("PATCH STATUS", &cli) && cli.cmd == SI4732_PATCH_CLI_STATUS);
    CHECK(si4732_patch_cli_parse("PATCH SSB STATUS", &cli) && cli.slot == SI4732_PATCH_SLOT_SSB);
    CHECK(si4732_patch_cli_parse("PATCH AM STATUS", &cli) && cli.slot == SI4732_PATCH_SLOT_AM);

    CHECK(!si4732_patch_cli_parse("PATCH", &cli));
    CHECK(!si4732_patch_cli_parse("PATCH BEGIN 16", &cli));
    CHECK(!si4732_patch_cli_parse("PATCH AM DATA", &cli));
    CHECK(!si4732_patch_cli_parse("RADIO AM", &cli));
    CHECK(!si4732_patch_cli_parse(NULL, &cli));

    /* BEGIN parse accepts the numbers; length policy is checked separately. */
    CHECK(si4732_patch_cli_parse("PATCH BEGIN 12 AABBCCDD", &cli));
    CHECK(!si4732_patch_len_ok(cli.begin_len));
    CHECK(si4732_patch_cli_parse("PATCH AM BEGIN 16392 1", &cli));
    CHECK(!si4732_patch_len_ok(cli.begin_len));

    CHECK(strcmp(si4732_patch_nvs_ns(SI4732_PATCH_SLOT_SSB), "ssb_patch") == 0);
    CHECK(strcmp(si4732_patch_nvs_ns(SI4732_PATCH_SLOT_AM), "am_patch") == 0);

    /* SSB mode never selects the AM slot; AM/LW never selects the SSB slot. */
    CHECK(si4732_select_user_patch_boot(true, true, true) == SI4732_BOOT_SSB_USER_PATCH);
    CHECK(si4732_select_user_patch_boot(true, true, false) == SI4732_BOOT_SSB_USER_PATCH);
    CHECK(si4732_select_user_patch_boot(true, false, true) == SI4732_BOOT_AM_STOCK);
    CHECK(si4732_select_user_patch_boot(true, false, false) == SI4732_BOOT_AM_STOCK);
    CHECK(si4732_select_user_patch_boot(false, true, true) == SI4732_BOOT_AM_USER_PATCH);
    CHECK(si4732_select_user_patch_boot(false, false, true) == SI4732_BOOT_AM_USER_PATCH);
    CHECK(si4732_select_user_patch_boot(false, true, false) == SI4732_BOOT_AM_STOCK);
    CHECK(si4732_select_user_patch_boot(false, false, false) == SI4732_BOOT_AM_STOCK);
}

static int glyph_popcount(const ats_glyph_t *g)
{
    int px = 0;
    for (int r = 0; r < ATS_FONT_H; ++r) {
        uint8_t bits = g->rows[r];
        while (bits != 0u) {
            px += (int)(bits & 1u);
            bits >>= 1;
        }
    }
    return px;
}

static void test_polish_utf8_font(void)
{
    /* All 18 Polish diacritic letters + degree, plus-minus (M9), micro, right/left arrows */
    static const char *pl_all = "ĄĆĘŁŃÓŚŹŻąćęłńóśźż°±µ→←";
    static const uint32_t expected_cps[23] = {
        0x0104u, 0x0106u, 0x0118u, 0x0141u, 0x0143u, 0x00D3u, 0x015Au, 0x0179u, 0x017Bu,
        0x0105u, 0x0107u, 0x0119u, 0x0142u, 0x0144u, 0x00F3u, 0x015Bu, 0x017Au, 0x017Cu,
        0x00B0u, 0x00B1u, 0x00B5u, 0x2192u, 0x2190u
    };

    const ats_glyph_t *qmark = ats_font_lookup('?');
    const char *p = pl_all;
    for (int i = 0; i < 23; ++i) {
        uint32_t cp = ats_utf8_next(&p);
        CHECK(cp == expected_cps[i]);
        const ats_glyph_t *g = ats_font_lookup(cp);
        CHECK(g != NULL);
        CHECK(g != qmark);
        CHECK(glyph_popcount(g) >= 6);
    }
    CHECK(ats_utf8_next(&p) == 0u);

    /* UTF-8 character width measurement (Głośność = 8 glyphs, not 11 bytes!) */
    int w1 = ats_font_measure_px("Głośność", 1);
    CHECK(w1 == 8 * ATS_FONT_ADV - 1);
    int w2 = ats_font_measure_px("Głośność", 2);
    CHECK(w2 == (8 * ATS_FONT_ADV - 1) * 2);

    /* Malformed UTF-8 byte gracefully decodes to '?' without hanging */
    const char bad_utf8[3] = {(char)0xFF, 'A', '\0'};
    const char *bp = bad_utf8;
    CHECK(ats_utf8_next(&bp) == (uint32_t)'?');
    CHECK(ats_utf8_next(&bp) == (uint32_t)'A');
    CHECK(ats_utf8_next(&bp) == 0u);
}

static void test_polish_weekday_sakamoto(void)
{
    CHECK(strcmp(ats_polish_weekday(2026u, 1u, 4u),  "Niedziela") == 0);
    CHECK(strcmp(ats_polish_weekday(2026u, 6u, 15u), "Poniedziałek") == 0);
    CHECK(strcmp(ats_polish_weekday(2026u, 12u, 1u), "Wtorek") == 0);
    CHECK(strcmp(ats_polish_weekday(2026u, 7u, 15u), "Środa") == 0);
    CHECK(strcmp(ats_polish_weekday(2024u, 2u, 29u), "Czwartek") == 0); /* leap day */
    CHECK(strcmp(ats_polish_weekday(2026u, 5u, 1u),  "Piątek") == 0);
    CHECK(strcmp(ats_polish_weekday(2026u, 1u, 3u),  "Sobota") == 0);
}

static void test_encoder_hardware_and_screens(void)
{
    ats_encoder_t enc;
    ats_encoder_init(&enc, true, true, false); /* real pull-up detent rest state AB=11 */

    /* H6: One full CW detent from rest 11: 11 -> 01 -> 00 -> 10 -> 11 */
    CHECK(ats_encoder_update_quad(&enc, false, true) == 0);
    CHECK(ats_encoder_update_quad(&enc, false, false) == 0);
    CHECK(ats_encoder_update_quad(&enc, true, false) == 0);
    CHECK(ats_encoder_update_quad(&enc, true, true) == 1);

    /* One full CCW detent from rest 11: 11 -> 10 -> 00 -> 01 -> 11 */
    CHECK(ats_encoder_update_quad(&enc, true, false) == 0);
    CHECK(ats_encoder_update_quad(&enc, false, false) == 0);
    CHECK(ats_encoder_update_quad(&enc, false, true) == 0);
    CHECK(ats_encoder_update_quad(&enc, true, true) == -1);

    /* H6: Rest-state (11) bounce resync — repeated single-edge glitches never drift */
    for (int i = 0; i < 10; ++i) {
        CHECK(ats_encoder_update_quad(&enc, false, true) == 0);
        CHECK(ats_encoder_update_quad(&enc, true, true) == 0);
    }
    CHECK(enc.accum == 0);

    /* H6: Half-step encoder mode (±2 transitions per detent) */
    enc.half_step = true;
    CHECK(ats_encoder_update_quad(&enc, false, true) == 0);
    CHECK(ats_encoder_update_quad(&enc, false, false) == 1);
    CHECK(ats_encoder_update_quad(&enc, true, false) == 0);
    CHECK(ats_encoder_update_quad(&enc, true, true) == 1);
    enc.half_step = false;

    /* Short press (120 ms) with bounce rejection */
    CHECK(ats_encoder_update_btn(&enc, true, 100u) == ATS_BTN_NONE);
    CHECK(ats_encoder_update_btn(&enc, true, 130u) == ATS_BTN_NONE);
    CHECK(ats_encoder_update_btn(&enc, false, 200u) == ATS_BTN_NONE);
    CHECK(ats_encoder_update_btn(&enc, false, 230u) == ATS_BTN_SHORT);

    /* Long press (>= 650 ms) */
    CHECK(ats_encoder_update_btn(&enc, true, 1000u) == ATS_BTN_NONE);
    CHECK(ats_encoder_update_btn(&enc, true, 1030u) == ATS_BTN_NONE);
    CHECK(ats_encoder_update_btn(&enc, true, 1690u) == ATS_BTN_LONG);
    /* Release after long press must NOT also fire short press */
    CHECK(ats_encoder_update_btn(&enc, false, 1800u) == ATS_BTN_NONE);
    CHECK(ats_encoder_update_btn(&enc, false, 1850u) == ATS_BTN_NONE);

    /* Boot defaults: ALL optional toggles strictly OFF (WYŁ), default BFO = -11 Hz */
    ats_ui_state_t ui;
    ats_ui_init(&ui);
    CHECK(ui.view == ATS_VIEW_CLOCK);
    CHECK(ui.mode == ATS_MODE_JEDYNKA_AM);
    CHECK(ui.bfo_hz == -11);
    CHECK(ui.wifi_on == false);
    CHECK(ui.dnr_on == false);
    CHECK(ui.usb_audio_on == false);
    CHECK(ui.speaker_on == false); /* the speaker amplifier disturbs 225 kHz: opt-in */
    CHECK(ui.usb_mode == (uint8_t)USB_MODE_MONITOR);
    CHECK(ui.usb_custom_mask == (uint8_t)(USB_CUST_NTP | USB_CUST_AUDIO));
    CHECK(ats_menu_row_count(&ui) == ATS_MENU_ROWS_BASE);
    CHECK(ui.enc_half_step == false);
    CHECK(ats_ui_effective_freq_khz(&ui) == 225u);
    (void)ats_ui_take_actions(&ui);

    /* Clock screen: rotate adjusts volume */
    uint32_t act = ats_ui_on_rotate(&ui, 3);
    CHECK((act & ATS_ACT_RADIO_APPLY) != 0u);
    CHECK(ui.volume == 51u);

    /* Short click cycles live screens: CLOCK -> RADIO -> ANTENNA -> CLOCK */
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.view == ATS_VIEW_RADIO);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.view == ATS_VIEW_ANTENNA);

    /* H3: Antenna screen adjusts BFO in +/-5 Hz steps clamped to +/-100 Hz */
    act = ats_ui_on_rotate(&ui, 2);
    CHECK((act & ATS_ACT_RADIO_APPLY) != 0u);
    CHECK(ui.bfo_hz == SI4732_ECZAS_BFO_DEFAULT + 2 * ATS_BFO_UI_STEP_HZ);
    for (int i = 0; i < 40; ++i) {
        (void)ats_ui_on_rotate(&ui, 1);
    }
    CHECK(ui.bfo_hz == ATS_BFO_ANT_MAX_HZ);
    for (int i = 0; i < 60; ++i) {
        (void)ats_ui_on_rotate(&ui, -1);
    }
    CHECK(ui.bfo_hz == ATS_BFO_ANT_MIN_HZ);

    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.view == ATS_VIEW_CLOCK);
}

static void test_eczas_tab_and_menu_checkboxes(void)
{
    ats_ui_state_t ui;
    ats_ui_init(&ui);
    (void)ats_ui_take_actions(&ui);

    /* Long press from Clock opens MENU PROJEKTU at item 0 (Zakładka PCSK-225) */
    (void)ats_ui_on_button(&ui, ATS_BTN_LONG);
    CHECK(ui.view == ATS_VIEW_MENU);
    CHECK(ui.menu_cursor == ATS_MENU_ECZAS_TAB);

    /* Short click opens dedicated ZAKŁADKA PCSK-225 */
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.view == ATS_VIEW_ECZAS_TAB);
    CHECK(ui.eczas_cursor == ATS_ECZAS_HTTP_WIFI);

    /* Every setting uses the same two-click model: 1st click = edit (no action),
     * rotation = draft only, 2nd click = commit, long press = cancel (stay). */
    uint32_t act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(act == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.eczas_editing == true);
    CHECK(ui.wifi_on == false);
    CHECK(ui.edit_val == 0);
    act = ats_ui_on_rotate(&ui, 1);
    CHECK(act == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.eczas_cursor == ATS_ECZAS_HTTP_WIFI); /* rotation edits the value, not the cursor */
    CHECK(ui.edit_val == 1);
    CHECK(ui.wifi_on == false);                    /* nothing applied while rotating */
    CHECK(ats_ui_take_actions(&ui) == (uint32_t)ATS_ACT_NONE);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.eczas_editing == false);
    CHECK(ui.wifi_on == true);
    CHECK(act == (uint32_t)ATS_ACT_WIFI_TOGGLE);
    /* Long press cancels the draft and stays in the tab */
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, -1);
    CHECK(ui.edit_val == 0);
    act = ats_ui_on_button(&ui, ATS_BTN_LONG);
    CHECK(act == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.eczas_editing == false);
    CHECK(ui.wifi_on == true);
    CHECK(ui.view == ATS_VIEW_ECZAS_TAB);
    /* Rotating back to the committed value: confirm emits nothing */
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, 1);
    (void)ats_ui_on_rotate(&ui, 1);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(act == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.wifi_on == true);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, 1);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.wifi_on == false);
    CHECK(act == (uint32_t)ATS_ACT_WIFI_TOGGLE);

    /* Item 1: Wycinanie szumów (DNR) */
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.eczas_cursor == ATS_ECZAS_DNR);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_NONE);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.dnr_on == false);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.dnr_on == true);
    CHECK(act == (uint32_t)ATS_ACT_DNR_TOGGLE);

    /* Item 2: Tryb USB — click starts the selection, rotate picks, click applies */
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.eczas_cursor == ATS_ECZAS_USB_MODE);
    CHECK(ui.usb_mode == 0u); /* Monitor after a fresh flash */
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.eczas_editing == true);
    CHECK(act == (uint32_t)ATS_ACT_NONE);
    (void)ats_ui_on_rotate(&ui, 1);
    (void)ats_ui_on_rotate(&ui, 1);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.edit_val == 0); /* three modes: Monitor -> Zegar NTP -> Własny -> Monitor */
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.eczas_cursor == ATS_ECZAS_USB_MODE);
    CHECK(ui.edit_val == 1);
    CHECK(ui.usb_mode == 0u);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.eczas_editing == false);
    CHECK(ui.usb_mode == 1u); /* Zegar NTP */
    CHECK(act == (uint32_t)ATS_ACT_USB_MODE_APPLY);
    /* Same value again: no reboot request */
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(act == (uint32_t)ATS_ACT_NONE);
    /* Rotating backwards wraps Monitor -> Własny */
    ui.usb_mode = 0u;
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, -1);
    CHECK(ui.edit_val == 2);
    /* Long press cancels the selection and stays in the tab */
    (void)ats_ui_on_button(&ui, ATS_BTN_LONG);
    CHECK(ui.eczas_editing == false);
    CHECK(ui.usb_mode == 0u);
    CHECK(ui.view == ATS_VIEW_ECZAS_TAB);
    CHECK(ui.eczas_cursor == ATS_ECZAS_USB_MODE);
    (void)ats_ui_take_actions(&ui);

    /* Item 3: Głośnik wewnętrzny (speaker stays OFF until the 2nd click) */
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.eczas_cursor == ATS_ECZAS_SPEAKER);
    ui.dirty_radio = false;
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_NONE);
    CHECK(ats_ui_on_rotate(&ui, 1) == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.speaker_on == false);
    CHECK(ui.dirty_radio == false);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.speaker_on == true);
    CHECK(ui.dirty_radio == true);
    CHECK((act & ATS_ACT_SPEAKER_TOGGLE) != 0u);
    CHECK((act & ATS_ACT_RADIO_APPLY) != 0u);

    /* Scroll down to Strojenie Anteny (verifies eczas_scroll) & jump there */
    (void)ats_ui_on_rotate(&ui, 1); /* ATS_ECZAS_OPEN_CLOCK */
    (void)ats_ui_on_rotate(&ui, 1); /* ATS_ECZAS_OPEN_ANTENNA */
    CHECK(ui.eczas_cursor == ATS_ECZAS_OPEN_ANTENNA);
    CHECK(ui.eczas_scroll >= 2u);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.view == ATS_VIEW_ANTENNA);

    /* Long press re-enters Menu -> PCSK-225 tab -> Long press exits back to MENU */
    (void)ats_ui_on_button(&ui, ATS_BTN_LONG);
    CHECK(ui.view == ATS_VIEW_MENU);
    CHECK(ui.prev_view == ATS_VIEW_ANTENNA);
    CHECK(ui.menu_editing == false);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.view == ATS_VIEW_ECZAS_TAB);
    (void)ats_ui_on_button(&ui, ATS_BTN_LONG);
    CHECK(ui.view == ATS_VIEW_MENU);

    /* In MENU: Tryb pracy draft (AM -> LW -> PCSK-225 defaults speaker OFF — H2!) */
    (void)ats_ui_on_rotate(&ui, 1); /* ATS_MENU_MODE */
    ui.speaker_on = true;
    ui.dirty_radio = false;
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.menu_editing == true);
    CHECK(ats_ui_on_rotate(&ui, 1) == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.menu_cursor == ATS_MENU_MODE);
    CHECK(ui.edit_val == (int16_t)ATS_MODE_LW_TUNE);
    CHECK(ui.mode == ATS_MODE_JEDYNKA_AM); /* not retuned while rotating */
    CHECK(ui.dirty_radio == false);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.menu_editing == false);
    CHECK(ui.mode == ATS_MODE_LW_TUNE);
    CHECK(ui.speaker_on == true);
    CHECK(act == (uint32_t)(ATS_ACT_RADIO_APPLY | ATS_ACT_MODE_CHANGED));
    /* Draft cycles through all modes and wraps */
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.edit_val == (int16_t)ATS_MODE_ECZAS_SSB);
    (void)ats_ui_on_rotate(&ui, -1);
    (void)ats_ui_on_rotate(&ui, 1);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.mode == ATS_MODE_ECZAS_SSB);
    CHECK(ui.speaker_on == false); /* H2: entering PCSK-225 turns speaker off by default */
    CHECK((act & ATS_ACT_MODE_CHANGED) != 0u);
    /* Long press in edit mode cancels and stays in the menu */
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_LONG) == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.view == ATS_VIEW_MENU);
    CHECK(ui.menu_editing == false);
    CHECK(ui.mode == ATS_MODE_ECZAS_SSB);

    (void)ats_ui_on_rotate(&ui, 1); /* ATS_MENU_WIFI */
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_NONE);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.wifi_on == false);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.wifi_on == true);
    CHECK(act == (uint32_t)ATS_ACT_WIFI_TOGGLE);

    /* Głośność (ATS_MENU_VOLUME = 6): draft clamps 0..63, cancel keeps the old value */
    for (int i = 0; i < 4; ++i) {
        (void)ats_ui_on_rotate(&ui, 1);
    }
    CHECK(ui.menu_cursor == ATS_MENU_VOLUME);
    uint8_t vol0 = ui.volume;
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    for (int i = 0; i < 40; ++i) {
        CHECK(ats_ui_on_rotate(&ui, 1) == (uint32_t)ATS_ACT_NONE);
    }
    CHECK(ui.edit_val == 63);
    CHECK(ui.volume == vol0);
    (void)ats_ui_on_button(&ui, ATS_BTN_LONG);
    CHECK(ui.volume == vol0);
    CHECK(ui.view == ATS_VIEW_MENU);

    /* Scroll down to Jasność ekranu (ATS_MENU_BACKLIGHT = 10) and edit */
    for (int i = 0; i < 4; ++i) {
        (void)ats_ui_on_rotate(&ui, 1);
    }
    CHECK(ui.menu_cursor == ATS_MENU_BACKLIGHT);
    CHECK(ui.menu_scroll == 6u);
    ui.dirty_backlight = false;
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT); /* enter edit */
    CHECK(ui.menu_editing == true);
    act = ats_ui_on_rotate(&ui, 2); /* draft 80% -> 100% */
    CHECK(act == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.edit_val == 100);
    CHECK(ui.backlight_pct == 80u);
    CHECK(ui.dirty_backlight == false);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT); /* commit */
    CHECK(ui.menu_editing == false);
    CHECK(ui.backlight_pct == 100u);
    CHECK(ui.dirty_backlight == true);
    CHECK(act == (uint32_t)ATS_ACT_BACKLIGHT_APPLY);

    /* Move to Obrót ekranu (ATS_MENU_ROTATION = 11) and toggle 0° <-> 180° */
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.menu_cursor == ATS_MENU_ROTATION);
    CHECK(strcmp(ats_menu_item_label_pl(ATS_MENU_ROTATION), "Obrót ekranu") == 0);
    ui.dirty_rotation = false;
    CHECK(ui.rotate_180 == false);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.rotate_180 == false); /* the LCD does not flip while rotating */
    CHECK(ui.dirty_rotation == false);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.rotate_180 == true);
    CHECK(ui.dirty_rotation == true);
    CHECK(act == (uint32_t)ATS_ACT_ROTATION_APPLY);
    ui.dirty_rotation = false;
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, -1);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.rotate_180 == false);
    CHECK(ui.dirty_rotation == true);
    CHECK(act == (uint32_t)ATS_ACT_ROTATION_APPLY);

    /* H6: Move to Enkoder (ATS_MENU_ENCODER = 12) and toggle Pełny <-> Półkrok */
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.menu_cursor == ATS_MENU_ENCODER);
    CHECK(strcmp(ats_menu_item_label_pl(ATS_MENU_ENCODER), "Enkoder") == 0);
    CHECK(ui.enc_half_step == false);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.enc_half_step == false);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.enc_half_step == true);
    CHECK(act == (uint32_t)ATS_ACT_ENCODER_APPLY);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, 1);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.enc_half_step == false);
    CHECK(act == (uint32_t)ATS_ACT_ENCODER_APPLY);

    /* Język (ATS_MENU_LANG = 13): two-click edit Polski -> English -> 中文 (wraps), long press cancels */
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.menu_cursor == ATS_MENU_LANG);
    CHECK(strcmp(ats_menu_item_label_pl(ATS_MENU_LANG), "Język") == 0);
    CHECK(strcmp(ats_menu_item_label(ATS_MENU_LANG, ATS_LANG_EN), "Language") == 0);
    CHECK(strcmp(ats_menu_item_label(ATS_MENU_LANG, ATS_LANG_ZH), "语言") == 0);
    CHECK(ui.lang == (uint8_t)ATS_LANG_PL);
    (void)ats_ui_take_actions(&ui);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.menu_editing && ui.edit_val == (int16_t)ATS_LANG_PL);
    CHECK(ats_ui_on_rotate(&ui, 1) == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.edit_val == (int16_t)ATS_LANG_EN && ui.lang == (uint8_t)ATS_LANG_PL); /* draft only */
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.edit_val == (int16_t)ATS_LANG_ZH);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.edit_val == (int16_t)ATS_LANG_PL); /* wraps around */
    (void)ats_ui_on_rotate(&ui, -1);
    CHECK(ui.edit_val == (int16_t)ATS_LANG_ZH);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_LONG) == (uint32_t)ATS_ACT_NONE); /* cancel */
    CHECK(!ui.menu_editing && ui.lang == (uint8_t)ATS_LANG_PL && ui.view == ATS_VIEW_MENU);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, 1);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT); /* commit English */
    CHECK(act == (uint32_t)ATS_ACT_LANG_APPLY);
    CHECK(ui.lang == (uint8_t)ATS_LANG_EN && !ui.menu_editing);
    CHECK(ats_ui_take_actions(&ui) == (uint32_t)ATS_ACT_LANG_APPLY);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_NONE); /* unchanged draft: no action */
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, -1);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_LANG_APPLY);
    CHECK(ui.lang == (uint8_t)ATS_LANG_PL);

    /* Kalibracja czasu: click opens the dedicated digit-editor view */
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.menu_cursor == ATS_MENU_CAL);
    CHECK(strcmp(ats_menu_item_label_pl(ATS_MENU_CAL), "Kalibracja czasu") == 0);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.view == ATS_VIEW_CAL);
    CHECK(ui.cal_cursor == ATS_CAL_LOCATOR);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT); /* start locator edit */
    CHECK(ui.cal_editing == true);
    CHECK(ui.cal_edit_text[0] != 0);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_LONG) == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.cal_editing == false && ui.view == ATS_VIEW_CAL);
    (void)ats_ui_on_button(&ui, ATS_BTN_LONG);
    CHECK(ui.view == ATS_VIEW_MENU);
    CHECK(ui.menu_cursor == ATS_MENU_CAL);

    /* Tryb wgrywania (BOOT): one click requests the ROM USB download bootloader */
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.menu_cursor == ATS_MENU_BOOTLOADER);
    CHECK(strcmp(ats_menu_item_label_pl(ATS_MENU_BOOTLOADER), "Tryb wgrywania (BOOT)") == 0);
    (void)ats_ui_take_actions(&ui);
    act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(act == (uint32_t)ATS_ACT_BOOTLOADER);
    CHECK(ats_ui_take_actions(&ui) == (uint32_t)ATS_ACT_BOOTLOADER);
    CHECK(ui.view == ATS_VIEW_MENU);

    /* Move to Powrót and click -> exits menu back to prev_view (ANTENNA) */
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.menu_cursor == ATS_MENU_BACK);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.view == ATS_VIEW_ANTENNA);

    /* Battery curve monotonicity */
    CHECK(ats_battery_mv_to_pct(3100u) == 0u);
    CHECK(ats_battery_mv_to_pct(4200u) == 100u);
    uint8_t prev = 0u;
    for (uint16_t mv = 3200u; mv <= 4200u; mv += 20u) {
        uint8_t pct = ats_battery_mv_to_pct(mv);
        CHECK(pct >= prev);
        prev = pct;
    }
}

static void test_audio_decimator_and_dnr(void)
{
    ats_audio_decim_t dec;
    ats_audio_decim_init(&dec);
    int emitted = 0;
    int16_t last_pcm = 0;
    /* Feed 50 samples of constant DC + slight AC -> should emit exactly 10 samples (5:1) */
    for (int i = 0; i < 50; ++i) {
        int16_t raw = (int16_t)(2000 + ((i % 10 < 5) ? 40 : -40));
        int16_t pcm = 0;
        if (ats_audio_decim_push(&dec, raw, false, &pcm)) {
            emitted++;
            last_pcm = pcm;
        }
    }
    CHECK(emitted == 10);
    (void)last_pcm;

    /* Impulse spike with DNR enabled should be clamped below unclamped magnitude */
    ats_audio_decim_t dec_clean, dec_dnr;
    ats_audio_decim_init(&dec_clean);
    ats_audio_decim_init(&dec_dnr);
    for (int i = 0; i < 100; ++i) {
        int16_t dummy = 0;
        (void)ats_audio_decim_push(&dec_clean, 2000, false, &dummy);
        (void)ats_audio_decim_push(&dec_dnr, 2000, true, &dummy);
    }
    int16_t p_raw = 0, p_dnr = 0;
    for (int i = 0; i < 5; ++i) {
        (void)ats_audio_decim_push(&dec_clean, 3900, false, &p_raw);
        (void)ats_audio_decim_push(&dec_dnr, 3900, true, &p_dnr);
    }
    CHECK(abs((int)p_dnr) < abs((int)p_raw));

    /* C1: Direct 1:1 8 kS/s audio conditioner (ATS-Mini V4 RTC oneshot mode) */
    ats_audio_decim_t d8_clean, d8_dnr;
    ats_audio_decim_init(&d8_clean);
    ats_audio_decim_init(&d8_dnr);
    /* Settle DC blocker (tau=64 samples) & DNR envelope (tau=32 samples) over 64 ms */
    for (int i = 0; i < 512; ++i) {
        (void)ats_audio_process_8k_sample(&d8_clean, 2000, false);
        (void)ats_audio_process_8k_sample(&d8_dnr, 2000, true);
    }
    int16_t s_raw = ats_audio_process_8k_sample(&d8_clean, 3900, false);
    int16_t s_dnr = ats_audio_process_8k_sample(&d8_dnr, 3900, true);
    CHECK(abs((int)s_dnr) < abs((int)s_raw));
}

static uint32_t render_full_frame_checksum(const ats_ui_state_t *ui,
                                           const ats_ui_telemetry_t *tel,
                                           bool swap_bytes,
                                           int *non_bg_out)
{
    uint16_t strip[ATS_LCD_W * 17];
    uint32_t hash = 2166136261u;
    int non_bg = 0;
    for (int y = 0; y < ATS_LCD_H; y += 17) {
        ats_ui_render_strip(ui, tel, y, 17, strip, swap_bytes);
        uint16_t bg = strip[0];
        for (int i = 0; i < ATS_LCD_W * 17; ++i) {
            if (strip[i] != bg) {
                non_bg++;
            }
            hash ^= strip[i];
            hash *= 16777619u;
        }
    }
    if (non_bg_out != NULL) {
        *non_bg_out = non_bg;
    }
    return hash;
}

static void test_strip_renderer_all_views_and_telemetry(void)
{
    ats_ui_state_t ui;
    ats_ui_init(&ui);
    ui.mode = ATS_MODE_ECZAS_SSB;

    ats_ui_telemetry_t tel;
    memset(&tel, 0, sizeof(tel));
    tel.has_time = true;
    tel.year = 2026u;
    tel.month = 6u;
    tel.day = 15u;
    tel.hour = 12u;
    tel.minute = 34u;
    tel.second = 56u;
    tel.is_cest = true;
    tel.fix_ok = true;
    tel.cnr_db = 24.5f;
    tel.rssi_dbuv = 48u;
    tel.snr_db = 19u;
    tel.adc_rms_pct = 62u;
    tel.vbat_mv = 3980u;
    tel.si4732_ok = true;
    tel.patch_loaded = true;
    tel.ssb_active = true;
    snprintf(tel.panel_name, sizeof(tel.panel_name), "ST7789");

    int non_bg = 0;

    /* Screen 1: Zegar Atomowy */
    ui.view = ATS_VIEW_CLOCK;
    uint32_t h_clk_ssb = render_full_frame_checksum(&ui, &tel, false, &non_bg);
    CHECK(non_bg > 5000);

    /* H4: patch loaded but SSB not running (boot fell back to 225 kHz AM):
     * the footer must not claim the pinned SSB ADC level. */
    tel.ssb_active = false;
    uint32_t h_clk_ssb_fallback = render_full_frame_checksum(&ui, &tel, false, &non_bg);
    CHECK(h_clk_ssb != h_clk_ssb_fallback);
    tel.ssb_active = true;

    /* Screen 2: PR Jedynka 225 kHz */
    ui.view = ATS_VIEW_RADIO;
    (void)render_full_frame_checksum(&ui, &tel, true, &non_bg);
    CHECK(non_bg > 5000);

    /* Screen 3: Strojenie Anteny */
    ui.view = ATS_VIEW_ANTENNA;
    tel.patch_crc = 0xA1B2C3D4u;
    tel.patch_bytes = 15832u;
    uint32_t h_ant_bytes = render_full_frame_checksum(&ui, &tel, true, &non_bg);
    CHECK(non_bg > 5000);
    tel.patch_bytes = 0u;
    uint32_t h_ant_crc = render_full_frame_checksum(&ui, &tel, true, &non_bg);
    CHECK(h_ant_bytes != h_ant_crc);
    tel.patch_crc = 0u;
    tel.patch_loaded = true;
    tel.patch_crc = 0xA1B2C3D4u;
    tel.patch_bytes = 15832u;
    tel.ssb_active = false;
    uint32_t h_ant_ssb_idle = render_full_frame_checksum(&ui, &tel, true, &non_bg);
    tel.ssb_active = true;
    uint32_t h_ant_ssb_on = render_full_frame_checksum(&ui, &tel, true, &non_bg);
    CHECK(h_ant_ssb_idle != h_ant_ssb_on);
    tel.patch_crc = 0u;
    tel.patch_bytes = 0u;
    tel.am_patch_loaded = true;
    tel.am_patch_crc = 0x01020304u;
    tel.am_patch_bytes = 8840u;
    tel.am_patch_active = false;
    uint32_t h_ant_am_idle = render_full_frame_checksum(&ui, &tel, true, &non_bg);
    tel.am_patch_active = true;
    uint32_t h_ant_am_on = render_full_frame_checksum(&ui, &tel, true, &non_bg);
    CHECK(h_ant_am_idle != h_ant_am_on);
    tel.am_patch_loaded = false;
    tel.am_patch_active = false;
    tel.am_patch_crc = 0u;
    tel.am_patch_bytes = 0u;

    /* Screen 4: Menu Projektu (scrolled + Wi-Fi ON with IP + rotation 0° vs 180°) */
    ui.view = ATS_VIEW_MENU;
    ui.wifi_on = true;
    tel.wifi_state = ATS_WIFI_CONNECTED;
    tel.wifi_paused_adc = true;
    snprintf(tel.wifi_ip, sizeof(tel.wifi_ip), "192.168.1.42");
    uint32_t h_menu_top = render_full_frame_checksum(&ui, &tel, false, &non_bg);
    CHECK(non_bg > 5000);
    ui.menu_cursor = ATS_MENU_BACKLIGHT;
    ui.menu_scroll = 6u;
    ui.menu_editing = true;
    ui.edit_val = 30;
    uint32_t h_menu_edit = render_full_frame_checksum(&ui, &tel, false, &non_bg);
    CHECK(h_menu_top != h_menu_edit);

    ui.menu_editing = false;
    ui.menu_cursor = ATS_MENU_ROTATION;
    ui.menu_scroll = 7u;
    ui.rotate_180 = false;
    uint32_t h_rot_0 = render_full_frame_checksum(&ui, &tel, false, &non_bg);
    ui.rotate_180 = true;
    uint32_t h_rot_180 = render_full_frame_checksum(&ui, &tel, false, &non_bg);
    CHECK(h_rot_0 != h_rot_180);

    /* Screen 5: Zakładka PCSK-225 (verify checkbox toggle changes rendered frame!) */
    ui.view = ATS_VIEW_ECZAS_TAB;
    ui.dnr_on = false;
    uint32_t h_tab_dnr_off = render_full_frame_checksum(&ui, &tel, false, &non_bg);
    CHECK(non_bg > 5000);
    ui.dnr_on = true;
    uint32_t h_tab_dnr_on = render_full_frame_checksum(&ui, &tel, false, &non_bg);
    CHECK(h_tab_dnr_off != h_tab_dnr_on);

    /* Screen 6: Kalibracja czasu */
    ui.view = ATS_VIEW_CAL;
    ui.cal_editing = false;
    (void)render_full_frame_checksum(&ui, &tel, false, &non_bg);
    CHECK(non_bg > 3000);
    ui.cal_editing = true;
    ui.cal_edit_len = 6u;
    ui.cal_edit_cursor = 0u;
    memcpy(ui.cal_edit_text, "JO92AA", 7);
    uint32_t h_cal_edit = render_full_frame_checksum(&ui, &tel, false, &non_bg);
    CHECK(h_cal_edit != 0u);
    ui.cal_editing = false;
    ui.view = ATS_VIEW_ECZAS_TAB;

    /* H4: Honest clock screen in AM mode vs no-patch SSB mode (distinct frames!) */
    ats_ui_state_t ui_h4;
    ats_ui_init(&ui_h4);
    ats_ui_telemetry_t tel_h4;
    memset(&tel_h4, 0, sizeof(tel_h4));
    tel_h4.si4732_ok = true;
    tel_h4.patch_loaded = false;
    ui_h4.view = ATS_VIEW_CLOCK;
    ui_h4.mode = ATS_MODE_JEDYNKA_AM;
    uint32_t h_clk_am = render_full_frame_checksum(&ui_h4, &tel_h4, false, &non_bg);
    CHECK(non_bg > 3000);
    ui_h4.mode = ATS_MODE_ECZAS_SSB;
    uint32_t h_clk_nopatch = render_full_frame_checksum(&ui_h4, &tel_h4, false, &non_bg);
    CHECK(non_bg > 3000);
    CHECK(h_clk_am != h_clk_nopatch);
    tel_h4.patch_loaded = true;
    tel_h4.ssb_active = false;
    uint32_t h_clk_ssb_idle = render_full_frame_checksum(&ui_h4, &tel_h4, false, &non_bg);
    CHECK(h_clk_nopatch != h_clk_ssb_idle);
    tel_h4.patch_loaded = false;

    /* M7: Honest DNR labels clarify USB/PCM scope */
    CHECK(strstr(ats_menu_item_label_pl(ATS_MENU_DNR), "USB") != NULL);
    CHECK(strstr(ats_eczas_tab_label_pl(ATS_ECZAS_DNR), "USB") != NULL);

    /* Telemetry line format matches site/parser.js (including rot=) */
    char line[400];
    size_t len = ats_format_telemetry_line(line, sizeof(line), &ui, &tel);
    CHECK(len > 60u);
    CHECK(strstr(line, "ATS mode=eczas freq=224") != NULL);
    CHECK(strstr(line, "rot=180") != NULL);
    CHECK(strstr(line, " patch=1 ssb_on=1 am_patch=0 am_on=0 patch_crc=00000000 am_patch_crc=00000000 patch_bytes=0 am_patch_bytes=0 ") != NULL);
    tel.ssb_active = false;
    len = ats_format_telemetry_line(line, sizeof(line), &ui, &tel);
    CHECK(strstr(line, " ssb_on=0 ") != NULL);
    tel.ssb_active = true;
    tel.am_patch_active = true;
    len = ats_format_telemetry_line(line, sizeof(line), &ui, &tel);
    CHECK(strstr(line, " am_on=1 ") != NULL);
    tel.am_patch_active = false;
    tel.patch_crc = 0xA1B2C3D4u;
    tel.am_patch_crc = 0x01020304u;
    tel.patch_bytes = 15832u;
    tel.am_patch_bytes = 8840u;
    len = ats_format_telemetry_line(line, sizeof(line), &ui, &tel);
    CHECK(len > 60u);
    CHECK(strstr(line, " patch_crc=A1B2C3D4 am_patch_crc=01020304 patch_bytes=15832 am_patch_bytes=8840 ") != NULL);
    tel.patch_crc = 0u;
    tel.am_patch_crc = 0u;
    tel.patch_bytes = 0u;
    tel.am_patch_bytes = 0u;
    CHECK(strstr(line, "pct=") != NULL);
    CHECK(strstr(line, "wifi=1") != NULL);
    CHECK(strstr(line, "dnr=1") != NULL);
    CHECK(strstr(line, "view=eczas") != NULL);
    CHECK(strstr(line, "panel=ST7789") != NULL);

    ui.rotate_180 = false;
    len = ats_format_telemetry_line(line, sizeof(line), &ui, &tel);
    CHECK(len > 60u);
    CHECK(strstr(line, "rot=0") != NULL);

    /* H4: PCSK-225 mode without an active SSB patch reports the real 225 kHz AM tuning */
    tel.ssb_active = false;
    len = ats_format_telemetry_line(line, sizeof(line), &ui, &tel);
    CHECK(len > 60u);
    CHECK(strstr(line, "ATS mode=eczas freq=225 ") != NULL);
    CHECK(ats_ui_tuned_freq_khz(&ui, false) == 225u);
    CHECK(ats_ui_tuned_freq_khz(&ui, true) == 224u);
    ui.mode = ATS_MODE_LW_TUNE;
    ui.lw_freq_khz = 198u;
    CHECK(ats_ui_tuned_freq_khz(&ui, false) == 198u);
}

static void test_nvs_prefs_serialization_and_safety(void)
{
    ats_ui_state_t src;
    ats_ui_init(&src);
    src.mode = ATS_MODE_LW_TUNE;
    src.lw_freq_khz = 198u;
    src.bfo_hz = -140;
    src.volume = 32u;
    src.speaker_on = false;
    src.backlight_pct = 50u;
    src.rotate_180 = true;
    src.enc_half_step = true;
    /* Enable all optional runtime toggles in source — they MUST NOT be persisted! */
    src.wifi_on = true;
    src.dnr_on = true;
    src.usb_audio_on = true;

    ats_mini_prefs_t prefs;
    ats_prefs_from_ui(&src, &prefs);
    CHECK(prefs.magic == ATS_PREFS_MAGIC);
    CHECK(prefs.version == 4u);
    CHECK(prefs.version == ATS_PREFS_VERSION);
    CHECK(prefs.lang == (uint8_t)ATS_LANG_PL);

    /* Apply into fresh boot UI state */
    ats_ui_state_t dst;
    ats_ui_init(&dst);
    dst.dirty_radio = false;
    dst.dirty_backlight = false;
    dst.dirty_rotation = false;
    CHECK(ats_prefs_apply_to_ui(&prefs, &dst));
    CHECK(dst.mode == ATS_MODE_LW_TUNE);
    CHECK(dst.lw_freq_khz == 198u);
    CHECK(dst.bfo_hz == -140);
    CHECK(dst.volume == 32u);
    CHECK(dst.speaker_on == false);
    CHECK(dst.backlight_pct == 50u);
    CHECK(dst.rotate_180 == true);
    CHECK(dst.enc_half_step == true);
    CHECK(dst.dirty_radio && dst.dirty_backlight && dst.dirty_rotation);
    /* Explicit proof: optional toggles stay strictly OFF at boot! */
    CHECK(dst.wifi_on == false);
    CHECK(dst.dnr_on == false);
    CHECK(dst.usb_audio_on == false);

    /* Reject CRC corruption, bad magic, and old v1 version (H3 BFO sign migration!) */
    ats_mini_prefs_t bad = prefs;
    bad.crc32 ^= 0x00000001u;
    ats_ui_state_t untouched;
    ats_ui_init(&untouched);
    CHECK(!ats_prefs_apply_to_ui(&bad, &untouched));
    CHECK(untouched.volume == 45u && untouched.rotate_180 == false && untouched.bfo_hz == -11);

    bad = prefs;
    bad.magic = 0xDEADBEEFu;
    CHECK(!ats_prefs_apply_to_ui(&bad, &untouched));

    bad = prefs;
    bad.version = 1u; /* old v1 prefs with +11 Hz BFO must be rejected */
    bad.crc32 = si4732_crc32((const uint8_t *)&bad, offsetof(ats_mini_prefs_t, crc32));
    CHECK(!ats_prefs_apply_to_ui(&bad, &untouched));

    /* Valid CRC with out-of-range fields -> clamped safely */
    ats_mini_prefs_t oob;
    memset(&oob, 0, sizeof(oob));
    oob.magic = ATS_PREFS_MAGIC;
    oob.version = ATS_PREFS_VERSION;
    oob.mode = 99u;
    oob.lw_freq_khz = 500u;
    oob.bfo_hz = 25000;
    oob.volume = 200u;
    oob.speaker_on = 7u;
    oob.backlight_pct = 2u;
    oob.rotate_180 = 3u;
    oob.crc32 = si4732_crc32((const uint8_t *)&oob, offsetof(ats_mini_prefs_t, crc32));

    ats_ui_state_t clamped;
    ats_ui_init(&clamped);
    CHECK(ats_prefs_apply_to_ui(&oob, &clamped));
    CHECK(clamped.mode == ATS_MODE_JEDYNKA_AM);
    CHECK(clamped.lw_freq_khz == 279u);
    CHECK(clamped.bfo_hz == ATS_BFO_UI_MAX_HZ);
    CHECK(clamped.volume == SI4732_VOL_MAX);
    CHECK(clamped.speaker_on == true);
    CHECK(clamped.backlight_pct == 10u);
    CHECK(clamped.rotate_180 == true);
    CHECK(!clamped.wifi_on && !clamped.dnr_on && !clamped.usb_audio_on);

    /* Lower-bound clamping check */
    oob.lw_freq_khz = 10u;
    oob.bfo_hz = -25000;
    oob.backlight_pct = 250u;
    oob.crc32 = si4732_crc32((const uint8_t *)&oob, offsetof(ats_mini_prefs_t, crc32));
    CHECK(ats_prefs_apply_to_ui(&oob, &clamped));
    CHECK(clamped.lw_freq_khz == 153u);
    CHECK(clamped.bfo_hz == ATS_BFO_UI_MIN_HZ);
    CHECK(clamped.backlight_pct == 100u);
}

static void test_prefs_v2_migration_and_antcap(void)
{
    /* Legacy 20-byte v2 blob (BFO -21 Hz, rot 0) must load with antcap = AUTO */
    ats_mini_prefs_v2_t v2;
    memset(&v2, 0, sizeof(v2));
    v2.magic = ATS_PREFS_MAGIC;
    v2.version = ATS_PREFS_VERSION_V2;
    v2.lw_freq_khz = 225u;
    v2.bfo_hz = -21;
    v2.mode = (uint8_t)ATS_MODE_ECZAS_SSB;
    v2.volume = 10u;
    v2.backlight_pct = 80u;
    v2.crc32 = si4732_crc32((const uint8_t *)&v2, offsetof(ats_mini_prefs_v2_t, crc32));
    ats_ui_state_t ui;
    ats_ui_init(&ui);
    ui.antcap = 1234u;
    CHECK(ats_prefs_load_blob(&v2, sizeof(v2), &ui));
    CHECK(ui.bfo_hz == -21 && ui.mode == ATS_MODE_ECZAS_SSB && ui.volume == 10u && !ui.rotate_180);
    CHECK(ui.antcap == 0u);
    v2.crc32 ^= 1u;
    CHECK(!ats_prefs_load_blob(&v2, sizeof(v2), &ui));
    CHECK(!ats_prefs_load_blob(&v2, 19u, &ui));

    CHECK(ui.lang == (uint8_t)ATS_LANG_PL); /* v2 has no language: Polski */

    /* v3 round trip keeps a manual ANTCAP, clamps out-of-range values */
    ats_ui_state_t src;
    ats_ui_init(&src);
    src.antcap = 2881u;
    ats_mini_prefs_t p;
    ats_prefs_from_ui(&src, &p);
    CHECK(p.antcap == 2881u);
    ats_ui_init(&ui);
    CHECK(ats_prefs_load_blob(&p, sizeof(p), &ui) && ui.antcap == 2881u);
    src.antcap = 9000u;
    ats_prefs_from_ui(&src, &p);
    CHECK(p.antcap == SI4732_ANTCAP_MAX);

    /* v4: the language round-trips; a legacy v3 blob (same 24 B layout, reserved = 0)
     * migrates with lang = PL and everything else kept */
    ats_ui_init(&src);
    src.lang = (uint8_t)ATS_LANG_ZH;
    src.antcap = 2881u;
    src.volume = 21u;
    ats_prefs_from_ui(&src, &p);
    CHECK(p.version == ATS_PREFS_VERSION && p.lang == (uint8_t)ATS_LANG_ZH && p.reserved == 0u);
    ats_ui_init(&ui);
    CHECK(ats_prefs_load_blob(&p, sizeof(p), &ui) && ui.lang == (uint8_t)ATS_LANG_ZH && ui.volume == 21u);
    ats_mini_prefs_t v3 = p;
    v3.version = ATS_PREFS_VERSION_V3;
    v3.lang = 0u;
    v3.crc32 = si4732_crc32((const uint8_t *)&v3, offsetof(ats_mini_prefs_t, crc32));
    ats_ui_init(&ui);
    ui.lang = (uint8_t)ATS_LANG_EN;
    CHECK(ats_prefs_load_blob(&v3, sizeof(v3), &ui));
    CHECK(ui.lang == (uint8_t)ATS_LANG_PL && ui.antcap == 2881u && ui.volume == 21u);
    v3.crc32 ^= 4u; /* corrupt v3 blob rejected, state untouched */
    ui.lang = (uint8_t)ATS_LANG_EN;
    CHECK(!ats_prefs_load_blob(&v3, sizeof(v3), &ui) && ui.lang == (uint8_t)ATS_LANG_EN);
    CHECK(!ats_prefs_apply_to_ui(&v3, &ui)); /* only v4 applies directly */
    /* Corrupt (out-of-range) language with a valid CRC falls back to Polski */
    p.lang = 7u;
    p.crc32 = si4732_crc32((const uint8_t *)&p, offsetof(ats_mini_prefs_t, crc32));
    CHECK(ats_prefs_load_blob(&p, sizeof(p), &ui) && ui.lang == (uint8_t)ATS_LANG_PL);
    src.lang = 9u;
    ats_prefs_from_ui(&src, &p);
    CHECK(p.lang == (uint8_t)ATS_LANG_PL);

    /* ANTCAP bytes 4..5 of AM / SSB AM_TUNE_FREQ + AM_TUNE_STATUS READANTCAP */
    uint8_t b[8];
    CHECK(si4732_build_am_tune_freq_cap(b, 225u, 2881u) == 6u);
    CHECK(b[0] == 0x40u && b[1] == 0x00u && b[4] == 0x0Bu && b[5] == 0x41u);
    CHECK(si4732_build_ssb_tune_freq_cap(b, 224u, true, 7000u) == 6u);
    CHECK(b[1] == 0x80u && b[3] == 224u && b[4] == 0x17u && b[5] == 0xFFu);
    CHECK(si4732_build_am_tune_status(b, true) == 2u && b[0] == 0x42u && b[1] == 0x01u);
    const uint8_t ts_resp[8] = {0x81u, 0x01u, 0x00u, 0xE0u, 50u, 2u, 0x0Bu, 0x70u};
    si4732_tune_status_t ts;
    CHECK(si4732_parse_tune_status(ts_resp, &ts));
    CHECK(ts.valid && ts.freq_khz == 224u && ts.rssi_dbuv == 50u && ts.read_antcap == 2928u);
    const uint8_t ts_err[8] = {0xC0u, 0, 0, 0, 0, 0, 0, 0};
    CHECK(!si4732_parse_tune_status(ts_err, &ts));

    /* MENU PROJEKTU: Auto-strojenie ant. click semantics */
    ats_ui_init(&ui);
    ui.view = ATS_VIEW_MENU;
    ui.menu_cursor = ATS_MENU_ANT_TUNE;
    CHECK(strcmp(ats_menu_item_label_pl(ATS_MENU_ANT_TUNE), "Auto-strojenie ant.") == 0);
    (void)ats_ui_take_actions(&ui);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_ANT_TUNE);
    ui.ant_tune_busy = true;
    ui.antcap = 2881u;
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_ANT_TUNE); /* cancel */
    ui.ant_tune_busy = false;
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_RADIO_APPLY);
    CHECK(ui.antcap == 0u && ui.dirty_radio);

    /* Telemetry exposes antcap / antcap_rd; worst case still fits the 400 B line */
    ats_ui_telemetry_t tel;
    memset(&tel, 0, sizeof(tel));
    tel.antcap_read = 2928u;
    char line[400];
    ui.antcap = 6143u;
    CHECK(ats_format_telemetry_line(line, sizeof(line), &ui, &tel) > 60u);
    CHECK(strstr(line, " antcap=6143 antcap_rd=2928 ") != NULL);
    ui.bfo_hz = -16000;
    ui.view = ATS_VIEW_ANTENNA;
    ui.usb_mode = 1u;
    tel.vbat_mv = 65535u;
    tel.rssi_dbuv = 255u;
    tel.snr_db = 255u;
    tel.wifi_sync_rem_s = 65535u;
    tel.patch_loaded = true;
    tel.am_patch_loaded = true;
    tel.patch_crc = 0xFFFFFFFFu;
    tel.am_patch_crc = 0xFFFFFFFFu;
    tel.patch_bytes = 16384u;
    tel.am_patch_bytes = 16384u;
    memset(tel.panel_name, 'X', sizeof(tel.panel_name) - 1u);
    ui.lang = (uint8_t)ATS_LANG_ZH;
    size_t n = ats_format_telemetry_line(line, sizeof(line) - 2u, &ui, &tel);
    CHECK(n < sizeof(line) - 3u && strstr(line, "usb_mode=ntp") != NULL);
    CHECK(strstr(line, " patch=1 ssb_on=0 am_patch=1 am_on=0 patch_crc=FFFFFFFF am_patch_crc=FFFFFFFF patch_bytes=16384 am_patch_bytes=16384 ") != NULL);
    CHECK(n > 8u && strcmp(line + n - 8u, " lang=zh") == 0);
}

/* Synthetic ferrite resonance (peak at ANTCAP 2900, ~50 dBµV) for the planner */
static uint16_t ant_model_rssi_sum(uint16_t cap, uint16_t auto_cap)
{
    if (cap == 0u) {
        cap = auto_cap;
    }
    int d = (int)cap - 2900;
    if (d < 0) d = -d;
    int r = 50 - d / 20;
    if (r < 20) r = 20;
    return (uint16_t)(r * (int)ATS_ANT_SAMPLES);
}

static uint16_t run_ant_plan(bool ssb, uint16_t auto_cap, uint16_t *pts)
{
    ats_ant_tune_t t;
    ats_ant_tune_begin(&t, ssb);
    uint16_t planned = t.total_pts;
    uint16_t n = 0u;
    while (!ats_ant_tune_feed(&t, ant_model_rssi_sum(t.cap, auto_cap), 0u)) {
        CHECK(t.cap <= SI4732_ANTCAP_MAX);
        CHECK(ats_ant_tune_progress_pct(&t) <= 99u);
        if (++n > 200u) {
            break;
        }
    }
    CHECK(ats_ant_tune_progress_pct(&t) == 100u);
    CHECK(t.done_pts == t.total_pts && t.total_pts == planned);
    *pts = t.done_pts;
    return t.result_cap;
}

static void test_ant_tune_planner(void)
{
    uint16_t pts = 0u;
    /* AUTO already on the resonance (live SI4732: READANTCAP 2892..2928) -> AUTO kept */
    CHECK(run_ant_plan(false, 2900u, &pts) == 0u);
    CHECK(pts == 46u);
    CHECK(run_ant_plan(true, 2890u, &pts) == 0u);
    CHECK(pts == 26u);
    /* AUTO lands far off-resonance -> best manual ANTCAP within one fine step */
    uint16_t cap = run_ant_plan(false, 500u, &pts);
    CHECK(cap >= 2900u - ATS_ANT_AM_FINE_STEP && cap <= 2900u + ATS_ANT_AM_FINE_STEP);
    cap = run_ant_plan(true, 6000u, &pts);
    CHECK(cap >= 2900u - ATS_ANT_SSB_FINE_STEP && cap <= 2900u + ATS_ANT_SSB_FINE_STEP);

    /* Hysteresis: +0.5 dB is not enough, +1 dB is, equal RSSI needs +2 dB SNR */
    ats_ant_tune_t t;
    ats_ant_tune_begin(&t, false);
    t.phase = ATS_ANT_PH_VERIFY;
    t.best_cap = 1000u;
    t.cap = 0u;
    CHECK(!ats_ant_tune_feed(&t, 200u, 0u) && t.cap == 1000u);
    CHECK(!ats_ant_tune_feed(&t, 202u, 0u) && t.cap == 0u);
    CHECK(!ats_ant_tune_feed(&t, 200u, 0u));
    CHECK(ats_ant_tune_feed(&t, 202u, 0u) && t.result_cap == 0u);
    ats_ant_tune_begin(&t, false);
    t.phase = ATS_ANT_PH_VERIFY;
    t.best_cap = 1000u;
    (void)ats_ant_tune_feed(&t, 200u, 0u);
    (void)ats_ant_tune_feed(&t, 204u, 0u);
    (void)ats_ant_tune_feed(&t, 200u, 0u);
    CHECK(ats_ant_tune_feed(&t, 204u, 0u) && t.result_cap == 1000u);
    ats_ant_tune_begin(&t, false);
    t.phase = ATS_ANT_PH_VERIFY;
    t.best_cap = 1000u;
    (void)ats_ant_tune_feed(&t, 200u, 4u);
    (void)ats_ant_tune_feed(&t, 200u, 12u);
    (void)ats_ant_tune_feed(&t, 200u, 4u);
    CHECK(ats_ant_tune_feed(&t, 200u, 12u) && t.result_cap == 1000u);

    /* Diagnostic sweep ends exactly on hi, no verify phase */
    ats_ant_tune_begin_sweep(&t, 1u, 6143u, 1024u);
    CHECK(t.total_pts == 7u);
    uint16_t last = 0u;
    while (!ats_ant_tune_feed(&t, ant_model_rssi_sum(t.cap, 0u), 0u)) {
        last = t.cap;
    }
    CHECK(last == 6143u && t.result_cap == 3073u);
}

static ats_sync_input_t sync_in(bool user_on, bool has_time, uint8_t hh_unused, uint8_t mm, uint8_t ss,
                                uint32_t mono_s, uint32_t fix_seq, uint32_t fix_age_s)
{
    (void)hh_unused;
    ats_sync_input_t in;
    memset(&in, 0, sizeof(in));
    in.wifi_user_on = user_on;
    in.has_time = has_time;
    in.minute = mm;
    in.second = ss;
    in.mono_s = mono_s;
    in.fix_seq = fix_seq;
    in.fix_age_s = fix_age_s;
    return in;
}

static void test_hourly_sync_window_scheduler(void)
{
    ats_sync_sched_t s;
    ats_sync_input_t in;
    const uint32_t seq0 = 1000u;

    /* Wi-Fi OFF: scheduler never fires, even at xx:57 */
    ats_sync_sched_init(&s);
    in = sync_in(false, true, 14, 57, 0, 100u, seq0, 9999u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);

    /* Wi-Fi ON at 14:30:00 (old fix): no window before :57 */
    in = sync_in(true, true, 14, 30, 0, 200u, seq0, 1800u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);
    in = sync_in(true, true, 14, 56, 59, 200u + 1619u, seq0, 3419u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);

    /* Entry exactly at 14:57:00 with a 180 s budget */
    uint32_t t0 = 200u + 1620u;
    in = sync_in(true, true, 14, 57, 0, t0, seq0, 3420u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_ENTER);
    CHECK(s.active && s.rem_s == 180u && s.by_clock);

    /* Countdown 180 -> 0 tracks the clock (2:45, 1:00, 0:01) */
    in = sync_in(true, true, 14, 57, 15, t0 + 15u, seq0, 3435u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && s.rem_s == 165u);
    in = sync_in(true, true, 14, 59, 0, t0 + 120u, seq0, 3540u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && s.rem_s == 60u);
    in = sync_in(true, true, 14, 59, 59, t0 + 179u, seq0, 3599u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && s.rem_s == 1u && s.active);

    /* Timeout exit at 15:00:00 -> Wi-Fi resumes, never more than 180 s off */
    in = sync_in(true, true, 15, 0, 0, t0 + 180u, seq0, 3600u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_EXIT_TIMEOUT);
    CHECK(!s.active && s.rem_s == 0u);
    in = sync_in(true, true, 15, 0, 1, t0 + 181u, seq0, 3601u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);

    /* Next hour: entry at 15:57:00, fresh verified fix at 15:58:20 -> early exit */
    uint32_t t1 = t0 + 3600u;
    in = sync_in(true, true, 15, 57, 0, t1, seq0, 7020u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_ENTER && s.rem_s == 180u);
    in = sync_in(true, true, 15, 58, 20, t1 + 80u, seq0 + 7100u, 0u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_EXIT_FIX && !s.active);
    /* No re-entry for the rest of this slot (15:58:30, 15:59:59) */
    in = sync_in(true, true, 15, 58, 30, t1 + 90u, seq0 + 7100u, 10u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);
    in = sync_in(true, true, 15, 59, 59, t1 + 179u, seq0 + 7100u, 99u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);
    /* ...but the following hour's :57 opens again */
    in = sync_in(true, true, 16, 10, 0, t1 + 780u, seq0 + 7100u, 700u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE);
    in = sync_in(true, true, 16, 57, 0, t1 + 3600u, seq0 + 7100u, 3520u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_ENTER);

    /* Manual Wi-Fi OFF during the window cancels it cleanly (Wi-Fi stays OFF) */
    in = sync_in(false, true, 16, 57, 30, t1 + 3630u, seq0 + 7100u, 3550u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_CANCEL && !s.active && s.rem_s == 0u);
    in = sync_in(false, true, 16, 58, 0, t1 + 3660u, seq0 + 7100u, 3580u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);

    /* Fresh-fix grace: Wi-Fi enabled at 14:58:10 with fix_age 40 s -> keep Wi-Fi until 15:57 */
    ats_sync_sched_init(&s);
    in = sync_in(true, true, 14, 58, 10, 5000u, 77u, 40u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);
    in = sync_in(true, true, 14, 59, 30, 5080u, 77u, 120u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);
    in = sync_in(true, true, 15, 57, 0, 8330u, 77u, 3370u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_ENTER && s.rem_s == 180u);

    /* Without a fresh fix, enabling Wi-Fi at 14:58:10 enters at once until 15:00:00 */
    ats_sync_sched_init(&s);
    in = sync_in(true, true, 14, 58, 10, 9000u, 77u, 600u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_ENTER && s.rem_s == 110u);
    in = sync_in(true, true, 15, 0, 0, 9110u, 77u, 710u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_EXIT_TIMEOUT);

    /* Enabling at 14:59:50 is too short for a frame: wait for 15:57 */
    ats_sync_sched_init(&s);
    in = sync_in(true, true, 14, 59, 50, 9500u, 77u, 900u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);

    /* No time base: 57 min (3420 s) of continuous Wi-Fi -> 180 s fallback window */
    ats_sync_sched_init(&s);
    in = sync_in(true, false, 0, 0, 0, 10u, 0u, ATS_SYNC_FIX_AGE_NONE);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE);
    in = sync_in(true, false, 0, 0, 0, 10u + 3419u, 0u, ATS_SYNC_FIX_AGE_NONE);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);
    in = sync_in(true, false, 0, 0, 0, 10u + 3420u, 0u, ATS_SYNC_FIX_AGE_NONE);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_ENTER && s.rem_s == 180u && !s.by_clock);
    in = sync_in(true, false, 0, 0, 0, 10u + 3420u + 100u, 0u, ATS_SYNC_FIX_AGE_NONE);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && s.rem_s == 80u);
    in = sync_in(true, false, 0, 0, 0, 10u + 3420u + 180u, 0u, ATS_SYNC_FIX_AGE_NONE);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_EXIT_TIMEOUT);
    /* the next fallback window comes another 57 min later */
    in = sync_in(true, false, 0, 0, 0, 10u + 3600u + 3419u, 0u, ATS_SYNC_FIX_AGE_NONE);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE);
    in = sync_in(true, false, 0, 0, 0, 10u + 3600u + 3420u, 0u, ATS_SYNC_FIX_AGE_NONE);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_ENTER);
    /* a first fix during the fallback window ends it at once */
    in = sync_in(true, true, 21, 13, 7, 10u + 3600u + 3450u, 55u, 1u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_EXIT_FIX && !s.active);

    /* Explicit WIFI ON/SET during a window aborts it without re-entering the slot */
    ats_sync_sched_init(&s);
    in = sync_in(true, true, 14, 57, 0, 20000u, 5u, 3000u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_ENTER);
    ats_sync_sched_abort(&s, 20010u);
    CHECK(!s.active);
    in = sync_in(true, true, 14, 57, 11, 20011u, 5u, 3011u);
    CHECK(ats_sync_sched_step(&s, &in) == ATS_SYNC_EV_NONE && !s.active);

    /* NULL safety */
    CHECK(ats_sync_sched_step(NULL, &in) == ATS_SYNC_EV_NONE);
    CHECK(ats_sync_sched_step(&s, NULL) == ATS_SYNC_EV_NONE);
}

static int frame_count_color(const uint16_t *f, int x0, int y0, int w, int h, uint16_t col)
{
    int n = 0;
    for (int y = y0; y < y0 + h; ++y) {
        for (int x = x0; x < x0 + w; ++x) {
            if (f[y * ATS_LCD_W + x] == col) {
                n++;
            }
        }
    }
    return n;
}

static void test_sync_window_lcd_and_hostname(void)
{
    static uint16_t frame[ATS_LCD_W * ATS_LCD_H];
    const uint16_t cyan = (uint16_t)(((56u & 0xF8u) << 8) | ((189u & 0xFCu) << 3) | (248u >> 3));
    const uint16_t amber = (uint16_t)(((251u & 0xF8u) << 8) | ((191u & 0xFCu) << 3) | (36u >> 3));

    /* Longest status strings fit 320 px with margin (5x10 font, 6 px advance) */
    CHECK(ats_font_measure_px("NASŁUCH CZASU 225 kHz (Wi-Fi za 2:45)", 1) == 221);
    CHECK(12 + ats_font_measure_px("NASŁUCH CZASU 225 kHz (Wi-Fi za 3:00)", 1) <= 306);
    CHECK(10 + ats_font_measure_px("NASŁUCH CZASU (Wi-Fi za 3:00)", 1) <= 310);
    CHECK(169 + ats_font_measure_px("NASŁUCH CZASU", 1) <= 312);
    CHECK(ats_font_measure_px("NASŁUCH", 1) <= 66);
    CHECK(185 + ats_font_measure_px("za 3:00", 1) <= 237);
    CHECK(ats_font_measure_px("AP: eczas-ats-mini-serwer  192.168.4.1", 1) == 227);
    CHECK(strcmp(ATS_DEFAULT_HOSTNAME, "eczas-ats-mini-serwer") == 0);

    ats_ui_state_t ui;
    ats_ui_init(&ui);
    ui.mode = ATS_MODE_ECZAS_SSB;
    ui.wifi_on = true;
    ats_ui_telemetry_t tel;
    memset(&tel, 0, sizeof(tel));
    tel.has_time = true;
    tel.year = 2026u; tel.month = 12u; tel.day = 1u;
    tel.hour = 14u; tel.minute = 57u; tel.second = 15u;
    tel.vbat_mv = 3950u;
    tel.adc_rms_pct = 55u;
    tel.si4732_ok = tel.patch_loaded = tel.ssb_active = true;
    tel.wifi_sync_auto = true;
    tel.wifi_sync_window = true;
    tel.wifi_sync_rem_s = 165u;

    /* Header pill: cyan with a 2 px amber frame on every live screen and the PCSK-225 tab */
    const ats_screen_view_t views[] = {ATS_VIEW_CLOCK, ATS_VIEW_RADIO, ATS_VIEW_ANTENNA, ATS_VIEW_ECZAS_TAB};
    uint32_t sums[4];
    for (int i = 0; i < 4; ++i) {
        ui.view = views[i];
        ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
        int px = (views[i] == ATS_VIEW_ECZAS_TAB) ? 118 : 93;
        CHECK(frame[3 * ATS_LCD_W + px] == amber);
        CHECK(frame[4 * ATS_LCD_W + px + 1] == amber);
        CHECK(frame[5 * ATS_LCD_W + px + 2] == cyan);
        uint32_t sum = 0u;
        for (int p = 0; p < ATS_LCD_W * ATS_LCD_H; ++p) sum = sum * 31u + frame[p];
        sums[i] = sum;
    }
    CHECK(sums[0] != sums[1] && sums[1] != sums[2] && sums[2] != sums[3]);

    /* Clock: cyan network line; radio tile cyan frame; antenna badge cyan (ADC2 live) */
    ui.view = ATS_VIEW_CLOCK;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 12, 122, 225, 10, cyan) > 150);
    ui.view = ATS_VIEW_RADIO;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame[114 * ATS_LCD_W + 163] == cyan);
    ui.view = ATS_VIEW_ANTENNA;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 200, 63, 112, 10, cyan) > 80);
    CHECK(frame[74 * ATS_LCD_W + 9] == cyan);

    /* Wi-Fi running (no window): "Synchr. :57" hint at the right edge of the clock net line */
    tel.wifi_sync_window = false;
    tel.wifi_sync_rem_s = 0u;
    tel.wifi_state = ATS_WIFI_CONNECTED;
    memcpy(tel.wifi_ip, "192.168.1.42", 13u);
    ui.view = ATS_VIEW_CLOCK;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    int hint_w = ats_font_measure_px("Synchr. :57", 1);
    CHECK(frame_count_color(frame, 306 - hint_w, 122, hint_w, 10, cyan) > 40);
    tel.wifi_sync_auto = false;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 306 - hint_w, 122, hint_w, 10, cyan) == 0);

    /* Telemetry line exposes the window for the Web Monitor */
    char line[400];
    tel.wifi_sync_window = true;
    tel.wifi_sync_rem_s = 42u;
    CHECK(ats_format_telemetry_line(line, sizeof(line), &ui, &tel) > 60u);
    CHECK(strstr(line, " sync_win=1 sync_rem=42") != NULL);
    CHECK(strstr(line, " usb_mode=monitor") != NULL);
    ui.usb_mode = 1u;
    CHECK(ats_format_telemetry_line(line, sizeof(line), &ui, &tel) > 60u);
    CHECK(strstr(line, " usb_mode=ntp") != NULL);
}

/* Zegar NTP (USB-NCM) with Wi-Fi off: the network line shows the USB address */
static void test_usb_ntp_net_line(void)
{
    static uint16_t frame[ATS_LCD_W * ATS_LCD_H];
    ats_ui_state_t ui;
    ats_ui_telemetry_t tel;
    const uint16_t green = (uint16_t)(((34u & 0xF8u) << 8) | ((197u & 0xFCu) << 3) | (94u >> 3));
    const uint16_t muted = (uint16_t)(((152u & 0xF8u) << 8) | ((168u & 0xFCu) << 3) | (192u >> 3));
    int w_usb = ats_font_measure_px("USB NTP: 192.168.7.1", 1);

    ats_ui_init(&ui);
    memset(&tel, 0, sizeof(tel));
    /* Fits next to the right-aligned "Synchr. :57" hint on both screens */
    CHECK(12 + w_usb + 12 <= 306 - ats_font_measure_px("Synchr. :57", 1));
    CHECK(169 + ats_font_measure_px("Serwer HTTP/NTP: USB", 1) <= 312);
    CHECK(169 + ats_font_measure_px("http://192.168.7.1", 1) <= 312);

    /* Monitor + Wi-Fi off: muted "Serwer HTTP/Wi-Fi: WYŁ" */
    ui.view = ATS_VIEW_CLOCK;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 12, 122, 200, 10, muted) > 100);
    CHECK(frame_count_color(frame, 12, 122, 200, 10, green) == 0);

    /* Zegar NTP + Wi-Fi off: green "USB NTP: 192.168.7.1" */
    ui.usb_mode = (uint8_t)USB_MODE_NTP;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 12, 122, w_usb, 10, green) > 100);
    CHECK(frame_count_color(frame, 12, 122, 200, 10, muted) == 0);

    /* PCSK-225 tab uses the same line */
    ui.view = ATS_VIEW_ECZAS_TAB;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 10, 44, w_usb, 10, green) > 100);

    /* Radio screen: server card shows http://192.168.7.1 */
    ui.view = ATS_VIEW_RADIO;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 169, 116, 140, 22, green) > 150);

    /* Wi-Fi on wins: the line follows the Wi-Fi state again */
    ui.view = ATS_VIEW_CLOCK;
    tel.wifi_state = ATS_WIFI_CONNECTED;
    snprintf(tel.wifi_ip, sizeof(tel.wifi_ip), "192.168.1.50");
    ui.wifi_on = true;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 12, 122, ats_font_measure_px("HTTP/NTP: 192.168.1.50", 1), 10, green) > 100);
}

/* Tryb USB menu row + reboot notices fit 320x170 and never clip */
static void test_usb_mode_menu_and_overlay(void)
{
    static uint16_t frame[ATS_LCD_W * ATS_LCD_H];
    ats_ui_state_t ui;
    ats_ui_telemetry_t tel;
    const uint16_t amber = (uint16_t)(((251u & 0xF8u) << 8) | ((191u & 0xFCu) << 3) | (36u >> 3));

    ats_ui_init(&ui);
    memset(&tel, 0, sizeof(tel));
    CHECK(strcmp(ats_menu_item_label_pl(ATS_MENU_USB_MODE), "Tryb USB") == 0);
    CHECK(strcmp(ats_eczas_tab_label_pl(ATS_ECZAS_USB_MODE), "Tryb USB") == 0);
    for (int m = 0; m < (int)USB_MODE_COUNT; ++m) {
        int w = ats_font_measure_px(usb_mode_label_pl((eczas_usb_mode_t)m), 1);
        CHECK(w > 0 && w < 304 - 12 - ats_font_measure_px("Tryb USB", 1) - 12);
    }
    CHECK(ats_font_measure_px("TRYB BOOTLOADER...", 2) <= 288);
    CHECK(ats_font_measure_px("ZMIANA TRYBU USB", 2) <= 288);
    CHECK(ats_font_measure_px("Komputer wykryje nowe urządzenie", 1) <= 288);
    CHECK(8 + ats_font_measure_px("Obrót: Zmień | Klik: Zatwierdź | Długi: Anuluj", 1) <= 314);
    CHECK(8 + ats_font_measure_px("Obrót: Zmień | Klik: Restart USB | Długi: Anuluj", 1) <= 314);
    CHECK(12 + ats_font_measure_px("Tryb pracy", 1) + 12 <= 306 - (ats_font_measure_px("PCSK-225 (brak patcha)", 1) + 10));
    /* Live-screen footer hints (left text + right hint) never overlap */
    CHECK(8 + ats_font_measure_px("Poziom ADC stały (58) | Głośnik: WYŁ", 1) + 6 <=
          314 - ats_font_measure_px("Długi:Menu", 1));
    CHECK(8 + ats_font_measure_px("Głośn: 63 | BFO: -200 Hz", 1) + 6 <=
          314 - ats_font_measure_px("Klik:Ekran | Długi:Menu", 1));
    /* CAL summary with SI ppm must stay inside the 312 px card. The line
     * buffer is larger than this worst in-range string so GCC can prove it. */
    CHECK(10 + ats_font_measure_px("LOC JO92AA  A 200000  P 200000 AUTO  SI -200.0", 1) <= 312);
    CHECK(strlen("LOC JO92AA  A 200000  P 200000 AUTO  SI -200.0") < 384);

    /* MENU: Tryb USB edit shows the amber value pill */
    ui.view = ATS_VIEW_MENU;
    ui.menu_cursor = ATS_MENU_USB_MODE;
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.menu_editing == true);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.edit_val == 1);
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 200, 26 + 4 * 23 + 3, 100, 15, amber) > 200);
    uint32_t act = ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(act == (uint32_t)ATS_ACT_USB_MODE_APPLY);
    CHECK(ui.usb_mode == 1u && ui.menu_editing == false);

    /* Reboot notices draw a framed card on top of any view */
    tel.usb_reboot = (uint8_t)ATS_USB_REBOOT_BOOTLOADER;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 14, 44, 292, 2, amber) > 500);
    tel.usb_reboot = (uint8_t)ATS_USB_REBOOT_MODE;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 14, 44, 292, 2, amber) == 0);
}

/* Własny: the three USB checkboxes are MENU rows only while Tryb USB = Własny */
static void test_usb_custom_menu_rows(void)
{
    static uint16_t frame[ATS_LCD_W * ATS_LCD_H];
    ats_ui_state_t ui;
    ats_ui_telemetry_t tel;
    char line[400];
    const uint16_t amber = (uint16_t)(((251u & 0xF8u) << 8) | ((191u & 0xFCu) << 3) | (36u >> 3));

    ats_ui_init(&ui);
    memset(&tel, 0, sizeof(tel));
    /* Monitor and Zegar NTP: the menu is exactly the 17 base rows (Język + Kalibracja) */
    for (int m = 0; m < 2; ++m) {
        ui.usb_mode = (uint8_t)m;
        CHECK(ats_menu_row_count(&ui) == 17u);
        for (uint8_t r = 0u; r < 17u; ++r) {
            CHECK(ats_menu_row_item(&ui, r) == (ats_menu_item_t)r);
            CHECK(ats_menu_item_row(&ui, (ats_menu_item_t)r) == r);
        }
        CHECK(ats_menu_item_row(&ui, ATS_MENU_USB_NMEA) == (uint8_t)ATS_MENU_USB_MODE);
    }
    ui.usb_mode = (uint8_t)USB_MODE_CUSTOM;
    CHECK(ats_menu_row_count(&ui) == 20u);
    CHECK(ats_menu_row_item(&ui, 4u) == ATS_MENU_USB_MODE);
    CHECK(ats_menu_row_item(&ui, 5u) == ATS_MENU_USB_NTP);
    CHECK(ats_menu_row_item(&ui, 6u) == ATS_MENU_USB_AUDIO);
    CHECK(ats_menu_row_item(&ui, 7u) == ATS_MENU_USB_NMEA);
    CHECK(ats_menu_row_item(&ui, 8u) == ATS_MENU_SPEAKER);
    CHECK(ats_menu_row_item(&ui, 16u) == ATS_MENU_LANG);
    CHECK(ats_menu_row_item(&ui, 17u) == ATS_MENU_CAL);
    CHECK(ats_menu_row_item(&ui, 19u) == ATS_MENU_BACK);
    CHECK(ats_menu_row_item(&ui, 40u) == ATS_MENU_BACK);
    for (uint8_t r = 0u; r < 20u; ++r) {
        CHECK(ats_menu_item_row(&ui, ats_menu_row_item(&ui, r)) == r);
    }
    CHECK(strcmp(ats_menu_item_label_pl(ATS_MENU_USB_NTP), "USB: NTP + WWW") == 0);
    CHECK(strcmp(ats_menu_item_label_pl(ATS_MENU_USB_AUDIO), "USB: Radio (Audio)") == 0);
    CHECK(strcmp(ats_menu_item_label_pl(ATS_MENU_USB_NMEA), "USB: Czas (NMEA)") == 0);
    CHECK(ats_menu_usb_cust_bit(ATS_MENU_USB_AUDIO) == USB_CUST_AUDIO && ats_menu_usb_cust_bit(ATS_MENU_WIFI) == 0u);

    /* Navigation: Tryb USB -> NTP -> Radio -> NMEA -> Głośnik wewnętrzny */
    ui.view = ATS_VIEW_MENU;
    ui.menu_cursor = ATS_MENU_USB_MODE;
    (void)ats_ui_take_actions(&ui);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.menu_cursor == ATS_MENU_USB_NTP);
    (void)ats_ui_on_rotate(&ui, 1);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.menu_cursor == ATS_MENU_USB_NMEA);
    CHECK(ui.menu_scroll == 3u);

    /* Two-click edit: NMEA on (draft) -> long press cancels -> NMEA on commits.
     * NTP + Radio + NMEA would need 5 IN endpoints, so NTP is dropped. */
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.menu_editing == true && ui.edit_val == 0);
    CHECK(ats_ui_on_rotate(&ui, 1) == (uint32_t)ATS_ACT_NONE);
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    CHECK(frame_count_color(frame, 260, 26 + 4 * 23 + 3, 44, 15, amber) > 300);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_LONG) == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.usb_custom_mask == (uint8_t)(USB_CUST_NTP | USB_CUST_AUDIO) && ui.view == ATS_VIEW_MENU);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_USB_MODE_APPLY);
    CHECK(ui.usb_custom_mask == (uint8_t)(USB_CUST_AUDIO | USB_CUST_NMEA));
    CHECK(ats_ui_take_actions(&ui) == (uint32_t)ATS_ACT_USB_MODE_APPLY);
    /* Switching off the last command channel (NMEA, Radio stays) is refused */
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.usb_custom_mask == (uint8_t)(USB_CUST_AUDIO | USB_CUST_NMEA));
    /* NTP on drops NMEA again */
    (void)ats_ui_on_rotate(&ui, -1);
    (void)ats_ui_on_rotate(&ui, -1);
    CHECK(ui.menu_cursor == ATS_MENU_USB_NTP);
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    (void)ats_ui_on_rotate(&ui, -1);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_USB_MODE_APPLY);
    CHECK(ui.usb_custom_mask == (uint8_t)(USB_CUST_NTP | USB_CUST_AUDIO));
    /* Scroll to the end: 19 rows */
    for (int i = 0; i < 30; ++i) {
        (void)ats_ui_on_rotate(&ui, 1);
    }
    CHECK(ui.menu_cursor == ATS_MENU_BACK && ui.menu_scroll == 15u);
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);

    /* Telemetry reports the stored (sanitized) Własny mask */
    CHECK(ats_format_telemetry_line(line, sizeof(line), &ui, &tel) > 0u);
    CHECK(strstr(line, " usb_mode=custom usb_cust=3") != NULL);
    ui.usb_custom_mask = 2u;
    CHECK(ats_format_telemetry_line(line, sizeof(line), &ui, &tel) > 0u);
    CHECK(strstr(line, " usb_cust=3") != NULL); /* Radio alone -> NTP + Radio */
    for (int k = 1; k <= 6; ++k) {
        char funcs[24];
        char buf[64];
        (void)usb_custom_format(funcs, sizeof(funcs), usb_custom_sanitize(k));
        snprintf(buf, sizeof(buf), "Własny: %s", funcs);
        CHECK(12 + ats_font_measure_px(buf, 1) <= 6 + 151 - 4);
        snprintf(buf, sizeof(buf), "%s | PID 0x4003", usb_mode_resolve(USB_MODE_CUSTOM, k)->profile);
        CHECK(ats_font_measure_px(buf, 1) <= 288);
    }
}

/* ===================== PL / EN / 中文 LCD texts ===================== */

static const ats_lang_t ALL_LANGS[ATS_LANG_COUNT] = {ATS_LANG_PL, ATS_LANG_EN, ATS_LANG_ZH};

/* Every codepoint has its own glyph (5x10 Latin/Polish or 11x10 CJK): no '?' fallback. */
static void check_glyphs(const char *s)
{
    const char *p = s;
    for (;;) {
        uint32_t cp = ats_utf8_next(&p);
        if (cp == 0u) {
            break;
        }
        if (!ats_font_has_glyph(cp)) {
            fprintf(stderr, "FAIL no glyph U+%04X in \"%s\"\n", (unsigned)cp, s);
            exit(1);
        }
    }
}

/* printf conversions of a format ("%2u|%+d|%s|%%"), compared across languages. */
static void format_signature(const char *fmt, char *out, size_t cap)
{
    size_t n = 0u;
    for (const char *p = fmt; *p != '\0'; ++p) {
        if (*p != '%') {
            continue;
        }
        const char *q = p + 1;
        while (*q != '\0' && strchr("-+ 0123456789.", *q) != NULL) {
            ++q;
        }
        CHECK(*q != '\0' && strchr("dusfxX%", *q) != NULL);
        size_t len = (size_t)(q - p) + 1u;
        CHECK(n + len + 2u < cap);
        memcpy(out + n, p, len);
        n += len;
        out[n++] = '|';
        p = q;
    }
    out[n] = '\0';
}

#define AUDIT_MAX 96
typedef struct {
    int x, y, w, h;
    char text[128]; /* copy: the renderer's line buffers are gone after the frame */
} audit_text_t;
static audit_text_t s_audit[AUDIT_MAX];
static int s_audit_n;
static int s_audit_truncated;

static void audit_hook(const ats_text_audit_t *t)
{
    if (t->truncated) {
        fprintf(stderr, "truncated line: \"%s\"\n", t->text);
        s_audit_truncated++;
        return;
    }
    CHECK(s_audit_n < AUDIT_MAX);
    CHECK(strlen(t->text) < sizeof(s_audit[0].text));
    audit_text_t *a = &s_audit[s_audit_n++];
    a->x = t->x;
    a->y = t->y;
    a->w = t->w;
    a->h = t->h;
    snprintf(a->text, sizeof(a->text), "%s", t->text);
}

static int s_audit_frames;

/* Render one full frame and check every drawn string: inside 320x170, own
 * glyphs only, no truncated printf line and no two strings touching each
 * other (6 px minimum gap on a shared row, e.g. left vs right footer). */
static void audit_frame(const ats_ui_state_t *ui, const ats_ui_telemetry_t *tel, const char *what)
{
    static uint16_t frame[ATS_LCD_W * ATS_LCD_H];
    s_audit_n = 0;
    s_audit_truncated = 0;
    ats_render_text_audit = audit_hook;
    ats_ui_render_strip(ui, tel, 0, ATS_LCD_H, frame, false);
    ats_render_text_audit = NULL;
    s_audit_frames++;
    bool overlay = tel->usb_reboot != (uint8_t)ATS_USB_REBOOT_NONE;
    /* The reboot notice (its 4 lines are drawn last) covers the screen below it */
    int first_pair = overlay ? s_audit_n - 4 : 0;
    CHECK(first_pair >= 0);
    int fails = s_audit_truncated;
    for (int i = 0; i < s_audit_n; ++i) {
        const audit_text_t *a = &s_audit[i];
        check_glyphs(a->text);
        if (a->x < 0 || a->y < 0 || a->x + a->w > ATS_LCD_W || a->y + a->h > ATS_LCD_H) {
            fprintf(stderr, "outside 320x170: \"%s\" x=%d w=%d y=%d\n", a->text, a->x, a->w, a->y);
            fails++;
        }
        /* Footer bar: left text from x=8, right hints end at x=314 */
        if (a->y == 152 && a->x + a->w > 314) {
            fprintf(stderr, "footer past 314 px: \"%s\" x=%d w=%d\n", a->text, a->x, a->w);
            fails++;
        }
        if (i < first_pair) {
            continue;
        }
        if (overlay && (a->x < 16 || a->x + a->w > 304)) {
            fprintf(stderr, "outside the reboot card: \"%s\" x=%d w=%d\n", a->text, a->x, a->w);
            fails++;
        }
        for (int j = i + 1; j < s_audit_n; ++j) {
            const audit_text_t *b = &s_audit[j];
            bool y_overlap = a->y < b->y + b->h && b->y < a->y + a->h;
            bool x_close = a->x < b->x + b->w + 6 && b->x < a->x + a->w + 6;
            if (y_overlap && x_close && a->w > 0 && b->w > 0) {
                fprintf(stderr, "overlap: \"%s\" (x=%d w=%d y=%d) vs \"%s\" (x=%d w=%d y=%d)\n",
                        a->text, a->x, a->w, a->y, b->text, b->x, b->w, b->y);
                fails++;
            }
        }
    }
    if (fails != 0) {
        fprintf(stderr, "FAIL text audit (%s, lang=%s, view=%s, cursor=%u, scroll=%u, editing=%d)\n", what,
                ats_lang_token((ats_lang_t)ui->lang), ats_view_name(ui->view), (unsigned)ui->menu_cursor,
                (unsigned)ui->menu_scroll, ui->menu_editing ? 1 : 0);
        exit(1);
    }
}

static void test_cjk_font(void)
{
    unsigned n = ats_font_cjk_count();
    CHECK(n >= 80u && n <= 200u);
    for (unsigned i = 0u; i < n; ++i) {
        const ats_cjk_glyph_t *g = ats_font_cjk_at(i);
        CHECK(g != NULL);
        CHECK((g->cp >= 0x3000u && g->cp <= 0x9FFFu) || (g->cp >= 0xFF00u && g->cp <= 0xFFEFu));
        if (i > 0u) {
            CHECK(ats_font_cjk_at(i - 1u)->cp < g->cp); /* sorted for the binary search */
        }
        int px = 0;
        for (int r = 0; r < ATS_FONT_H; ++r) {
            CHECK((g->rows[r] & ~0x7FFu) == 0u); /* 11 px wide */
            for (uint16_t v = g->rows[r]; v != 0u; v &= (uint16_t)(v - 1u)) {
                px++;
            }
        }
        CHECK(px >= 4);
        CHECK(ats_font_lookup_cjk(g->cp) == g);
        CHECK(ats_font_has_glyph(g->cp) && ats_font_advance(g->cp) == ATS_FONT_CJK_ADV);
    }
    CHECK(ats_font_cjk_at(n) == NULL);
    CHECK(ats_font_lookup_cjk('A') == NULL && ats_font_advance('A') == ATS_FONT_ADV);
    CHECK(ats_font_lookup_cjk(0x4E01u) != NULL);        /* 丁 (补丁) */
    CHECK(ats_font_lookup_cjk(0x9F98u) == NULL);        /* unused ideograph -> '?' */
    CHECK(!ats_font_has_glyph(0x9F98u) && ats_font_advance(0x9F98u) == ATS_FONT_ADV);
    CHECK(ats_font_has_glyph('?') && ats_font_has_glyph(0x2014u) && !ats_font_has_glyph(0x00E9u));

    /* Exact mixed widths: Latin 6 px, CJK 12 px advance, trailing gap removed */
    CHECK(ats_font_measure_px("中文", 1) == 2 * ATS_FONT_CJK_ADV - 1);
    CHECK(ats_font_measure_px("Wi-Fi 开", 1) == 6 * ATS_FONT_ADV + ATS_FONT_CJK_ADV - 1);
    CHECK(ats_font_measure_px("项目菜单", 2) == (4 * ATS_FONT_CJK_ADV - 1) * 2);
    CHECK(ats_font_measure_px("音量: 63", 1) == 2 * ATS_FONT_CJK_ADV + 4 * ATS_FONT_ADV - 1);

    /* Pixel-exact drawing: 中 next to 'A' (no overlap, 1 px gap, 10 rows tall) */
    static uint16_t frame[ATS_LCD_W * ATS_LCD_H];
    ats_ui_state_t ui;
    ats_ui_telemetry_t tel;
    ats_ui_init(&ui);
    memset(&tel, 0, sizeof(tel));
    ui.view = ATS_VIEW_MENU;
    ui.lang = (uint8_t)ATS_LANG_ZH;
    ats_ui_render_strip(&ui, &tel, 0, ATS_LCD_H, frame, false);
    /* 项目菜单 at scale 2 (x=8, y=2): 4 glyphs * 24 px, cyan pixels inside, none right of it */
    const uint16_t cyan = (uint16_t)(((56u & 0xF8u) << 8) | ((189u & 0xFCu) << 3) | (248u >> 3));
    CHECK(frame_count_color(frame, 8, 2, 4 * 24 - 2, 20, cyan) > 200);
    CHECK(frame_count_color(frame, 8 + 4 * 24 - 2, 2, 100, 20, cyan) == 0);
}

static void test_i18n_text_tables(void)
{
    char sig_pl[64];
    char sig[64];
    unsigned n = ats_ui_text_count();
    CHECK(n >= 60u);
    CHECK(ats_ui_text(ATS_LANG_PL, n) == NULL);
    for (unsigned id = 0u; id < n; ++id) {
        format_signature(ats_ui_text(ATS_LANG_PL, id), sig_pl, sizeof(sig_pl));
        for (int l = 0; l < (int)ATS_LANG_COUNT; ++l) {
            const char *t = ats_ui_text(ALL_LANGS[l], id);
            CHECK(t != NULL && t[0] != '\0');
            CHECK(strlen(t) < 64u); /* fits every line buffer of the renderer */
            check_glyphs(t);
            format_signature(t, sig, sizeof(sig));
            if (strcmp(sig, sig_pl) != 0) {
                fprintf(stderr, "FAIL text %u: \"%s\" conversions %s != PL %s\n", id, t, sig, sig_pl);
                exit(1);
            }
            if (ALL_LANGS[l] != ATS_LANG_PL) {
                CHECK(strpbrk(t, "\xC4\xC5") == NULL || ALL_LANGS[l] == ATS_LANG_ZH); /* no Polish letters in EN */
            }
        }
        /* Out-of-range language falls back to Polski */
        CHECK(ats_ui_text((ats_lang_t)7, id) == ats_ui_text(ATS_LANG_PL, id));
    }

    for (int l = 0; l < (int)ATS_LANG_COUNT; ++l) {
        ats_lang_t lang = ALL_LANGS[l];
        for (int i = 0; i < (int)ATS_MENU_COUNT; ++i) {
            const char *t = ats_menu_item_label((ats_menu_item_t)i, lang);
            CHECK(t[0] != '\0');
            check_glyphs(t);
            /* checkbox rows: label from x=28 must end 6 px before the WŁ/WYŁ pill at x=260 */
            CHECK(28 + ats_font_measure_px(t, 1) + 6 <= 260);
        }
        for (int i = 0; i < (int)ATS_ECZAS_TAB_COUNT; ++i) {
            const char *t = ats_eczas_tab_label((ats_eczas_tab_item_t)i, lang);
            CHECK(t[0] != '\0');
            check_glyphs(t);
        }
        for (int i = 0; i < (int)ATS_CAL_COUNT; ++i) {
            const char *t = ats_cal_item_label((ats_cal_item_t)i, lang);
            CHECK(t[0] != '\0');
            check_glyphs(t);
        }
        for (int m = 0; m < (int)ATS_MODE_COUNT; ++m) {
            const char *t = ats_mode_label((ats_radio_mode_t)m, lang);
            check_glyphs(t);
            CHECK(ats_font_measure_px(t, 1) <= 80); /* header mode pill: 84 px */
        }
        for (int m = 0; m < (int)USB_MODE_COUNT; ++m) {
            check_glyphs(ats_usb_mode_label(m, lang));
        }
        for (uint8_t d = 1u; d <= 7u; ++d) {
            check_glyphs(ats_weekday_name(2026u, 6u, d, lang));
        }
        check_glyphs(ats_lang_name(lang));
    }
    CHECK(strcmp(ats_usb_mode_label(USB_MODE_NTP, ATS_LANG_PL), usb_mode_label_pl(USB_MODE_NTP)) == 0);
    CHECK(strcmp(ats_usb_mode_label(9, ATS_LANG_EN), "Monitor") == 0);
    CHECK(strcmp(ats_mode_label(ATS_MODE_LW_TUNE, ATS_LANG_ZH), "长波") == 0);
    CHECK(strcmp(ats_weekday_name(2026u, 12u, 1u, ATS_LANG_EN), "Tuesday") == 0);
    CHECK(strcmp(ats_weekday_name(2026u, 12u, 1u, ATS_LANG_ZH), "星期二") == 0);
    CHECK(strcmp(ats_weekday_name(2026u, 1u, 4u, ATS_LANG_ZH), "星期日") == 0);
    CHECK(strcmp(ats_weekday_name(2026u, 12u, 1u, (ats_lang_t)5), "Wtorek") == 0);

    /* Header pills: sync pill 68 px, Wi-Fi countdown from x=185 must end before x=238 */
    static const char *const pills[3][5] = {
        {"NASŁUCH", "Wi-Fi WŁ", "SYNCHR.", "ODBIÓR", "SZUKAM"},
        {"LISTEN", "Wi-Fi ON", "SYNC", "RX", "SEARCH"},
        {"授时", "Wi-Fi 开", "已同步", "接收", "搜索"},
    };
    for (int l = 0; l < 3; ++l) {
        for (int i = 0; i < 5; ++i) {
            CHECK(ats_font_measure_px(pills[l][i], 1) <= 64);
        }
    }
    CHECK(185 + ats_font_measure_px("余 3:00", 1) <= 237);
    CHECK(185 + ats_font_measure_px("in 3:00", 1) <= 237);

    /* Language helpers + CLI parser */
    CHECK(strcmp(ats_lang_token(ATS_LANG_PL), "pl") == 0 && strcmp(ats_lang_token(ATS_LANG_EN), "en") == 0 &&
          strcmp(ats_lang_token(ATS_LANG_ZH), "zh") == 0 && strcmp(ats_lang_token((ats_lang_t)3), "pl") == 0);
    CHECK(strcmp(ats_lang_name(ATS_LANG_ZH), "中文") == 0 && strcmp(ats_lang_name(ATS_LANG_EN), "English") == 0);
    ats_lang_t lg = ATS_LANG_PL;
    CHECK(ats_lang_parse("EN", &lg) && lg == ATS_LANG_EN);
    CHECK(ats_lang_parse(" zh\r\n", &lg) && lg == ATS_LANG_ZH);
    CHECK(ats_lang_parse("Pl", &lg) && lg == ATS_LANG_PL);
    CHECK(ats_lang_parse("english", &lg) && lg == ATS_LANG_EN);
    CHECK(ats_lang_parse("zh-cn", &lg) && lg == ATS_LANG_ZH);
    CHECK(ats_lang_parse("中文", &lg) && lg == ATS_LANG_ZH);
    CHECK(ats_lang_parse("polski", &lg) && lg == ATS_LANG_PL);
    lg = ATS_LANG_EN;
    CHECK(!ats_lang_parse("DE", &lg) && lg == ATS_LANG_EN);
    CHECK(!ats_lang_parse("", &lg) && !ats_lang_parse("EN ZH", &lg) && !ats_lang_parse("ENG2", &lg));
    CHECK(!ats_lang_parse(NULL, &lg) && ats_lang_parse("pl", NULL));
}

/* Every screen / state in all three languages: texts fit 320x170 and never collide. */
static void test_i18n_screens_fit(void)
{
    static const ats_screen_view_t live[] = {ATS_VIEW_CLOCK, ATS_VIEW_RADIO, ATS_VIEW_ANTENNA};
    for (int l = 0; l < (int)ATS_LANG_COUNT; ++l) {
        for (int tv = 0; tv < 12; ++tv) {
            for (int mode = 0; mode < (int)ATS_MODE_COUNT; ++mode) {
                ats_ui_state_t ui;
                ats_ui_telemetry_t tel;
                ats_ui_init(&ui);
                memset(&tel, 0, sizeof(tel));
                ui.lang = (uint8_t)ALL_LANGS[l];
                ui.mode = (ats_radio_mode_t)mode;
                /* Worst-case number widths everywhere */
                ui.volume = 63u;
                ui.bfo_hz = -200;
                ui.lw_freq_khz = 279u;
                tel.has_time = (tv % 3) != 2;
                tel.year = 2026u; tel.month = 9u; tel.day = 23u; /* Wednesday: longest EN weekday */
                tel.hour = 23u; tel.minute = 57u; tel.second = 59u;
                tel.is_cest = (tv & 1) != 0;
                tel.fix_ok = (tv % 4) == 0;
                tel.frame_sync = (tv % 4) == 1;
                tel.cnr_db = (tv & 1) ? -40.5f : 99.9f;
                tel.f_if_hz = (tv & 2) ? 988.75f : 0.0f;
                tel.rssi_dbuv = (tv & 1) ? 127u : 3u;
                tel.snr_db = (tv & 1) ? 99u : 0u;
                tel.adc_rms_pct = (uint8_t)((tv * 9) % 101);
                tel.vbat_mv = (tv & 1) ? 3300u : 4100u;
                tel.usb_power = tv == 7;
                tel.si4732_ok = tv != 5;
                tel.patch_loaded = (tv % 3) != 1;
                tel.am_patch_loaded = (tv % 3) == 2;
                tel.patch_crc = tel.patch_loaded ? 0xFFFFFFFFu : 0u;
                tel.am_patch_crc = tel.am_patch_loaded ? 0xA1B2C3D4u : 0u;
                tel.patch_bytes = tel.patch_loaded ? 16384u : 0u;
                tel.am_patch_bytes = tel.am_patch_loaded ? 8840u : 0u;
                tel.ssb_active = tel.patch_loaded && (tv & 2) != 0;
                snprintf(tel.panel_name, sizeof(tel.panel_name), "%s", (tv & 1) ? "ST7789-HG-LONGX" : "");
                ui.speaker_on = (tv & 4) != 0;
                ui.dnr_on = (tv & 2) != 0;
                ui.usb_mode = (uint8_t)(tv % 3);
                ui.usb_custom_mask = (uint8_t)((tv & 1) ? 6u : 5u);
                switch (tv % 6) {
                    case 0: tel.wifi_state = ATS_WIFI_OFF; break;
                    case 1: ui.wifi_on = true; tel.wifi_state = ATS_WIFI_CONNECTING; tel.wifi_paused_adc = true; break;
                    case 2: ui.wifi_on = true; tel.wifi_state = ATS_WIFI_CONNECTED; tel.wifi_paused_adc = true;
                            snprintf(tel.wifi_ip, sizeof(tel.wifi_ip), "192.168.178.254");
                            tel.wifi_sync_auto = true; break;
                    case 3: ui.wifi_on = true; tel.wifi_state = ATS_WIFI_AP;
                            snprintf(tel.wifi_ssid, sizeof(tel.wifi_ssid), "%s", ATS_DEFAULT_HOSTNAME);
                            snprintf(tel.wifi_ip, sizeof(tel.wifi_ip), "192.168.4.1"); break;
                    case 4: ui.wifi_on = true; tel.wifi_sync_window = true; tel.wifi_sync_auto = true;
                            tel.wifi_sync_rem_s = 180u; break;
                    default: ui.wifi_on = false; tel.wifi_paused_adc = true; break;
                }
                for (size_t v = 0u; v < sizeof(live) / sizeof(live[0]); ++v) {
                    ui.view = live[v];
                    audit_frame(&ui, &tel, "live");
                }
                /* PCSK-225 tab: every scroll position, cursor and edit draft */
                ui.view = ATS_VIEW_ECZAS_TAB;
                for (int c = 0; c < (int)ATS_ECZAS_TAB_COUNT; ++c) {
                    ui.eczas_cursor = (uint8_t)c;
                    ui.eczas_scroll = (uint8_t)(c >= ATS_ECZAS_VISIBLE_ROWS ? c - ATS_ECZAS_VISIBLE_ROWS + 1 : 0);
                    ui.eczas_editing = false;
                    audit_frame(&ui, &tel, "eczas");
                    if (c <= (int)ATS_ECZAS_SPEAKER) {
                        ui.eczas_editing = true;
                        for (int ev = 0; ev < 3; ++ev) {
                            ui.edit_val = (int16_t)ev;
                            audit_frame(&ui, &tel, "eczas edit");
                        }
                    }
                }
                ui.eczas_editing = false;
                /* MENU PROJEKTU: every row in view, idle and editing every value
                 * (the menu does not depend on the radio mode: one mode per variant) */
                ui.view = ATS_VIEW_MENU;
                for (int custom = 0; custom < 2 && mode == tv % (int)ATS_MODE_COUNT; ++custom) {
                    ui.usb_mode = custom ? 2u : (uint8_t)(tv % 2);
                    uint8_t rows = ats_menu_row_count(&ui);
                    for (uint8_t r = 0u; r < rows; ++r) {
                        ats_menu_item_t item = ats_menu_row_item(&ui, r);
                        ui.menu_cursor = (uint8_t)item;
                        ui.menu_scroll = (uint8_t)(r >= ATS_MENU_VISIBLE_ROWS ? r - ATS_MENU_VISIBLE_ROWS + 1 : 0);
                        ui.menu_editing = false;
                        ui.antcap = (tv & 1) ? 6143u : 0u;
                        ui.ant_tune_busy = (tv % 5) == 0;
                        tel.ant_tune_pct = 100u;
                        tel.antcap_read = (tv & 2) ? 6143u : 0u;
                        tel.ant_res = (uint8_t)(tv % 5);
                        tel.ant_res_cap = 6143u;
                        tel.ant_res_rssi = 127u; tel.ant_res_snr = 127u;
                        tel.ant_auto_rssi = 127u; tel.ant_auto_snr = 127u;
                        audit_frame(&ui, &tel, "menu");
                        ui.ant_tune_busy = false;
                        static const int16_t drafts[] = {0, 1, 2, 63, -200, 200, 279, 153, 100, 10};
                        ui.menu_editing = true;
                        for (size_t d = 0u; d < sizeof(drafts) / sizeof(drafts[0]); ++d) {
                            ui.edit_val = drafts[d];
                            audit_frame(&ui, &tel, "menu edit");
                        }
                    }
                }
                ui.menu_editing = false;
                ui.view = ATS_VIEW_CAL;
                for (int c = 0; c < (int)ATS_CAL_COUNT; ++c) {
                    ui.cal_cursor = (uint8_t)c;
                    ui.cal_scroll = (uint8_t)(c >= ATS_CAL_VISIBLE_ROWS ? c - ATS_CAL_VISIBLE_ROWS + 1 : 0);
                    ui.cal_editing = false;
                    audit_frame(&ui, &tel, "cal");
                }
                ui.cal_editing = true;
                ui.cal_cursor = ATS_CAL_LAT;
                ui.cal_edit_len = 9u;
                ui.cal_edit_cursor = 3u;
                memcpy(ui.cal_edit_text, "+52,2418N", 10);
                audit_frame(&ui, &tel, "cal edit");
                ui.cal_editing = false;
                /* Reboot notices on top of the menu */
                for (int r = (int)ATS_USB_REBOOT_MODE; r <= (int)ATS_USB_REBOOT_BOOTLOADER; ++r) {
                    for (int um = 0; um < (int)USB_MODE_COUNT; ++um) {
                        ui.usb_mode = (uint8_t)um;
                        tel.usb_reboot = (uint8_t)r;
                        audit_frame(&ui, &tel, "overlay");
                    }
                }
            }
        }
    }
    printf("i18n audit: %d frames (PL/EN/ZH) - every string fits 320x170, own glyphs, no overlap\n",
           s_audit_frames);
}

static void test_cal_digit_editor(void)
{
    ats_ui_state_t ui;
    int i;

    ats_ui_init(&ui);
    (void)ats_ui_take_actions(&ui);
    CHECK(ui.cal_prop_auto);
    CHECK(ui.cal_prop_us == (int32_t)eczas_cal_prop_delay_us(ui.cal_lat_deg, ui.cal_lon_deg));
    CHECK(ui.cal_prop_us == 683);
    ui.view = ATS_VIEW_CAL;
    ui.cal_cursor = ATS_CAL_LAT;
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_NONE);
    CHECK(ui.cal_editing && ui.cal_edit_len == 9u);
    CHECK(ui.cal_edit_text[3] == '.' || ui.cal_edit_text[3] == ',');
    ui.cal_edit_cursor = 3u;
    (void)ats_ui_on_rotate(&ui, 1);
    CHECK(ui.cal_edit_text[3] == ',' || ui.cal_edit_text[3] == '.');
    /* Confirm remaining cells: last cell commits. */
    ui.cal_edit_cursor = 0u;
    for (i = 0; i < 8; ++i) {
        CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_NONE);
        CHECK(ui.cal_editing);
    }
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_CAL_APPLY);
    CHECK(!ui.cal_editing);
    CHECK(ats_ui_take_actions(&ui) == (uint32_t)ATS_ACT_CAL_APPLY);

    ui.cal_cursor = ATS_CAL_AUTO;
    CHECK(ui.cal_prop_auto == true);
    CHECK(ui.cal_prop_us > 0);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_CAL_APPLY);
    CHECK(ui.cal_prop_auto == false);
    CHECK(ats_ui_on_button(&ui, ATS_BTN_SHORT) == (uint32_t)ATS_ACT_CAL_APPLY);
    CHECK(ui.cal_prop_auto == true);
    CHECK(ui.cal_prop_us > 0);

    ui.cal_cursor = ATS_CAL_PROP;
    (void)ats_ui_on_button(&ui, ATS_BTN_SHORT);
    CHECK(ui.cal_editing);
    (void)ats_ui_on_button(&ui, ATS_BTN_LONG);
    CHECK(!ui.cal_editing && ui.cal_prop_auto == true);
}

int main(void)
{
    test_si4732_builders_and_parsers();
    test_si4732_patch_validation_and_hex();
    test_si4732_patch_cli_and_slots();
    test_polish_utf8_font();
    test_polish_weekday_sakamoto();
    test_encoder_hardware_and_screens();
    test_eczas_tab_and_menu_checkboxes();
    test_audio_decimator_and_dnr();
    test_strip_renderer_all_views_and_telemetry();
    test_nvs_prefs_serialization_and_safety();
    test_hourly_sync_window_scheduler();
    test_sync_window_lcd_and_hostname();
    test_usb_mode_menu_and_overlay();
    test_usb_custom_menu_rows();
    test_usb_ntp_net_line();
    test_prefs_v2_migration_and_antcap();
    test_ant_tune_planner();
    test_cjk_font();
    test_i18n_text_tables();
    test_i18n_screens_fit();
    test_cal_digit_editor();
    printf("test_ats_mini: ALL PASSED\n");
    return 0;
}

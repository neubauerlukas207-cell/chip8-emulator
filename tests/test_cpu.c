/* test_cpu.c - testy jednotlivých instrukcí (moderní quirks, pokud není řečeno jinak). */
#include "chip8.h"
#include "helpers.h"
#include "test.h"

#include <string.h>

static chip8_t c;

/* ---- 0xxx ----------------------------------------------------------------- */

TEST(cls_clears_screen) {
    BOOT(&c, 0x00E0);
    memset(c.fb, 1, sizeof c.fb);
    c.fb_dirty = false;
    CHECK_EQ(chip8_step(&c), CHIP8_OK);
    CHECK_EQ(count_pixels(&c), 0);
    CHECK(c.fb_dirty);
    CHECK_EQ(c.pc, 0x202);
}

TEST(call_and_ret) {
    /* 0x200: CALL 0x206; 0x202: LD V1,1; 0x204: JP 0x204; 0x206: LD V0,7; RET */
    BOOT(&c, 0x2206, 0x6101, 0x1204, 0x6007, 0x00EE);
    CHECK_EQ(chip8_step(&c), CHIP8_OK);
    CHECK_EQ(c.pc, 0x206);
    CHECK_EQ(c.sp, 1);
    CHECK_EQ(c.stack[0], 0x202); /* návratová adresa = instrukce za CALL */
    steps(&c, 2);
    CHECK_EQ(c.v[0], 7);
    CHECK_EQ(c.pc, 0x202);
    CHECK_EQ(c.sp, 0);
    chip8_step(&c);
    CHECK_EQ(c.v[1], 1);
}

TEST(nested_calls_return_in_order) {
    /* 200: CALL 208 | 202: JP 202 | 204: -- | 206: -- | 208: CALL 20E | 20A: LD V0,1 | 20C: RET
     * 20E: LD V1,2 | 210: RET */
    BOOT(&c, 0x2208, 0x1202, 0x0000, 0x0000, 0x220E, 0x6001, 0x00EE, 0x6102, 0x00EE);
    steps(&c, 3);
    CHECK_EQ(c.sp, 2);
    CHECK_EQ(c.v[1], 2);
    steps(&c, 1); /* RET -> 0x20A */
    CHECK_EQ(c.pc, 0x20A);
    steps(&c, 2); /* LD V0,1; RET -> 0x202 */
    CHECK_EQ(c.v[0], 1);
    CHECK_EQ(c.pc, 0x202);
    CHECK_EQ(c.sp, 0);
}

TEST(ret_on_empty_stack_is_error) {
    BOOT(&c, 0x00EE);
    CHECK_EQ(chip8_step(&c), CHIP8_ERR_STACK_UNDERFLOW);
    CHECK_EQ(c.pc, 0x200); /* PC ukazuje na vadnou instrukci */
    CHECK_EQ(c.sp, 0);
}

TEST(call_overflow_after_16_levels) {
    BOOT(&c, 0x2200); /* rekurzivní volání sebe sama */
    for (int k = 0; k < CHIP8_STACK_DEPTH; k++) {
        CHECK_EQ(chip8_step(&c), CHIP8_OK);
    }
    CHECK_EQ(c.sp, 16);
    CHECK_EQ(chip8_step(&c), CHIP8_ERR_STACK_OVERFLOW);
    CHECK_EQ(c.sp, 16);
    CHECK_EQ(c.pc, 0x200);
}

TEST(sys_is_ignored) {
    BOOT(&c, 0x0123, 0x6042);
    CHECK_EQ(chip8_step(&c), CHIP8_OK);
    CHECK_EQ(c.pc, 0x202);
    CHECK_EQ(c.sp, 0);
    chip8_step(&c);
    CHECK_EQ(c.v[0], 0x42);
}

/* ---- skoky a přeskoky ------------------------------------------------------ */

TEST(jp_sets_pc) {
    BOOT(&c, 0x1ABC);
    chip8_step(&c);
    CHECK_EQ(c.pc, 0xABC);
}

TEST(se_byte_skips_only_when_equal) {
    BOOT(&c, 0x6533, 0x3533, 0x0000, 0x3534);
    steps(&c, 2);
    CHECK_EQ(c.pc, 0x206); /* přeskočeno */
    chip8_step(&c);
    CHECK_EQ(c.pc, 0x208); /* nepřeskočeno */
}

TEST(sne_byte_skips_only_when_different) {
    BOOT(&c, 0x6533, 0x4534, 0x0000, 0x4533);
    steps(&c, 2);
    CHECK_EQ(c.pc, 0x206);
    chip8_step(&c);
    CHECK_EQ(c.pc, 0x208);
}

TEST(se_reg_skips_only_when_equal) {
    BOOT(&c, 0x6107, 0x6207, 0x5120, 0x0000, 0x6208, 0x5120);
    steps(&c, 3);
    CHECK_EQ(c.pc, 0x208);
    steps(&c, 2);
    CHECK_EQ(c.pc, 0x20C);
}

TEST(sne_reg_skips_only_when_different) {
    BOOT(&c, 0x6107, 0x6208, 0x9120, 0x0000, 0x6207, 0x9120);
    steps(&c, 3);
    CHECK_EQ(c.pc, 0x208);
    steps(&c, 2);
    CHECK_EQ(c.pc, 0x20C);
}

TEST(skip_with_nonzero_low_nibble_is_invalid) {
    BOOT(&c, 0x5121);
    CHECK_EQ(chip8_step(&c), CHIP8_ERR_INVALID_OPCODE);
    CHECK_EQ(c.pc, 0x200);
    BOOT(&c, 0x912F);
    CHECK_EQ(chip8_step(&c), CHIP8_ERR_INVALID_OPCODE);
}

/* ---- registry ---------------------------------------------------------- */

TEST(ld_byte) {
    BOOT(&c, 0x6AFF, 0x6000);
    steps(&c, 2);
    CHECK_EQ(c.v[0xA], 0xFF);
    CHECK_EQ(c.v[0], 0);
}

TEST(add_byte_wraps_and_keeps_vf) {
    BOOT(&c, 0x6FAA, 0x60F0, 0x7020);
    steps(&c, 3);
    CHECK_EQ(c.v[0], 0x10);
    CHECK_EQ(c.v[0xF], 0xAA); /* 7XNN nenastavuje příznak přenosu */
}

TEST(ld_reg_copies) {
    BOOT(&c, 0x6342, 0x8530);
    steps(&c, 2);
    CHECK_EQ(c.v[5], 0x42);
    CHECK_EQ(c.v[3], 0x42);
}

TEST(or_and_xor) {
    BOOT(&c, 0x60CC, 0x61AA, 0x8011, 0x62CC, 0x8212, 0x63CC, 0x8313);
    steps(&c, 7);
    CHECK_EQ(c.v[0], 0xEE);
    CHECK_EQ(c.v[2], 0x88);
    CHECK_EQ(c.v[3], 0x66);
    CHECK_EQ(c.v[1], 0xAA); /* VY se nemění */
}

TEST(add_reg_sets_carry) {
    BOOT(&c, 0x6010, 0x6120, 0x8014, 0x62FF, 0x6302, 0x8234);
    steps(&c, 3);
    CHECK_EQ(c.v[0], 0x30);
    CHECK_EQ(c.v[0xF], 0);
    steps(&c, 3);
    CHECK_EQ(c.v[2], 0x01);
    CHECK_EQ(c.v[0xF], 1);
}

TEST(add_reg_flag_wins_when_x_is_vf) {
    /* VF = VF + V1: výsledek se přepíše příznakem */
    BOOT(&c, 0x6F80, 0x6110, 0x8F14); /* 0x90 bez přenosu -> VF = 0 */
    steps(&c, 3);
    CHECK_EQ(c.v[0xF], 0);
    BOOT(&c, 0x6FFF, 0x6103, 0x8F14); /* 0x102 s přenosem -> VF = 1 */
    steps(&c, 3);
    CHECK_EQ(c.v[0xF], 1);
}

TEST(sub_sets_not_borrow) {
    BOOT(&c, 0x6050, 0x6130, 0x8015);
    steps(&c, 3);
    CHECK_EQ(c.v[0], 0x20);
    CHECK_EQ(c.v[0xF], 1);

    BOOT(&c, 0x6030, 0x6150, 0x8015);
    steps(&c, 3);
    CHECK_EQ(c.v[0], 0xE0);
    CHECK_EQ(c.v[0xF], 0);

    BOOT(&c, 0x6044, 0x6144, 0x8015); /* rovnost = žádná výpůjčka */
    steps(&c, 3);
    CHECK_EQ(c.v[0], 0);
    CHECK_EQ(c.v[0xF], 1);
}

TEST(subn_sets_not_borrow) {
    BOOT(&c, 0x6030, 0x6150, 0x8017);
    steps(&c, 3);
    CHECK_EQ(c.v[0], 0x20);
    CHECK_EQ(c.v[0xF], 1);

    BOOT(&c, 0x6050, 0x6130, 0x8017);
    steps(&c, 3);
    CHECK_EQ(c.v[0], 0xE0);
    CHECK_EQ(c.v[0xF], 0);
    BOOT(&c, 0x6044, 0x6144, 0x8017); /* rovnost = žádná výpůjčka */
    steps(&c, 3);
    CHECK_EQ(c.v[0], 0);
    CHECK_EQ(c.v[0xF], 1);
}

TEST(shr_shifts_vx_and_sets_lsb_flag) {
    BOOT(&c, 0x6005, 0x8006, 0x6004, 0x8006);
    steps(&c, 2);
    CHECK_EQ(c.v[0], 0x02);
    CHECK_EQ(c.v[0xF], 1);
    steps(&c, 2);
    CHECK_EQ(c.v[0], 0x02);
    CHECK_EQ(c.v[0xF], 0);
}

TEST(shl_shifts_vx_and_sets_msb_flag) {
    BOOT(&c, 0x6081, 0x800E, 0x6041, 0x800E);
    steps(&c, 2);
    CHECK_EQ(c.v[0], 0x02);
    CHECK_EQ(c.v[0xF], 1);
    steps(&c, 2);
    CHECK_EQ(c.v[0], 0x82);
    CHECK_EQ(c.v[0xF], 0);
}

TEST(shift_flag_wins_when_x_is_vf) {
    BOOT(&c, 0x6F02, 0x8FF6); /* výsledek 1, ale vysunutý bit 0 */
    steps(&c, 2);
    CHECK_EQ(c.v[0xF], 0);
}

TEST(unknown_alu_ops_are_invalid) {
    static const uint16_t bad[] = {0x8018, 0x8019, 0x801A, 0x801B, 0x801C, 0x801D, 0x801F};
    for (size_t k = 0; k < sizeof bad / sizeof bad[0]; k++) {
        BOOT(&c, bad[k]);
        CHECK_EQ(chip8_step(&c), CHIP8_ERR_INVALID_OPCODE);
    }
}

/* ---- I, skok s posunem, náhoda --------------------------------------------- */

TEST(ld_i) {
    BOOT(&c, 0xA123);
    chip8_step(&c);
    CHECK_EQ(c.i, 0x123);
}

TEST(jp_v0_offset) {
    chip8_quirks_t q = chip8_quirks_preset(CHIP8_PRESET_MODERN);
    q.jump_uses_vx = false;
    BOOT_Q(&c, q, 0x6010, 0xB300);
    steps(&c, 2);
    CHECK_EQ(c.pc, 0x310);
}

TEST(rnd_is_masked_and_deterministic) {
    BOOT(&c, 0xC00F, 0xC100, 0xC2FF);
    steps(&c, 3);
    CHECK(c.v[0] <= 0x0F);
    CHECK_EQ(c.v[1], 0);
    const uint8_t first = c.v[2];

    BOOT(&c, 0xC00F, 0xC100, 0xC2FF); /* stejné semínko = stejná čísla */
    steps(&c, 3);
    CHECK_EQ(c.v[2], first);
}

TEST(rnd_depends_on_seed_and_varies) {
    uint16_t prog[16];
    for (int k = 0; k < 16; k++) {
        prog[k] = (uint16_t)(0xC0FF | k << 8);
    }
    chip8_t a, b;
    boot_program(&a, chip8_quirks_preset(CHIP8_PRESET_MODERN), prog, 16);
    boot_program(&b, chip8_quirks_preset(CHIP8_PRESET_MODERN), prog, 16);
    b.rng_state = 12345;
    steps(&a, 16);
    steps(&b, 16);
    CHECK(memcmp(a.v, b.v, sizeof a.v) != 0);
    int distinct = 0;
    for (int k = 1; k < 16; k++) {
        distinct += a.v[k] != a.v[0];
    }
    CHECK(distinct > 8);
}

/* ---- kreslení ---------------------------------------------------------------- */

TEST(drw_draws_font_glyph) {
    /* LD V0,2; LD V1,3; LD F,V0 (znak 2); DRW V0,V1,5 */
    BOOT(&c, 0x6002, 0x6103, 0xF029, 0xD015);
    steps(&c, 4);
    static const char *const expect[5] = {"####", "...#", "####", "#...", "####"};
    for (unsigned row = 0; row < 5; row++) {
        for (unsigned col = 0; col < 8; col++) {
            const int want = col < 4 && expect[row][col] == '#';
            CHECK_EQ(chip8_pixel(&c, 2 + col, 3 + row), want);
        }
    }
    CHECK_EQ(count_pixels(&c), 4 + 1 + 4 + 1 + 4);
    CHECK_EQ(c.v[0xF], 0);
    CHECK(c.fb_dirty);
}

TEST(drw_xor_erases_and_reports_collision) {
    BOOT(&c, 0xF029, 0xD005, 0xD005);
    steps(&c, 2);
    CHECK_EQ(c.v[0xF], 0);
    CHECK(count_pixels(&c) > 0);
    chip8_step(&c);
    CHECK_EQ(count_pixels(&c), 0);
    CHECK_EQ(c.v[0xF], 1);
}

TEST(drw_partial_overlap_sets_vf) {
    /* dva znaky "0" posunuté o 3 px se dotknou jen jedním sloupcem */
    BOOT(&c, 0x6003, 0xF129, 0xD115, 0xD015);
    steps(&c, 3);
    CHECK_EQ(c.v[0xF], 0);
    chip8_step(&c);
    CHECK_EQ(c.v[0xF], 1);
    CHECK_EQ(chip8_pixel(&c, 3, 0), 0); /* překryv se vymazal */
    CHECK_EQ(chip8_pixel(&c, 6, 0), 1);
}

TEST(drw_start_position_wraps) {
    /* x = 67 -> 3, y = 33 -> 1 */
    BOOT(&c, 0x6043, 0x6121, 0xA300, 0xD011);
    c.mem[0x300] = 0x80;
    steps(&c, 4);
    CHECK_EQ(chip8_pixel(&c, 3, 1), 1);
    CHECK_EQ(count_pixels(&c), 1);
}

TEST(drw_clips_at_right_and_bottom_edge) {
    BOOT(&c, 0x603E, 0x611F, 0xA300, 0xD012); /* x=62, y=31 */
    c.mem[0x300] = 0xFF;
    c.mem[0x301] = 0xFF;
    steps(&c, 4);
    CHECK_EQ(chip8_pixel(&c, 62, 31), 1);
    CHECK_EQ(chip8_pixel(&c, 63, 31), 1);
    CHECK_EQ(count_pixels(&c), 2);
}

TEST(drw_height_zero_draws_nothing) {
    BOOT(&c, 0x6FFF, 0xD000);
    steps(&c, 2);
    CHECK_EQ(count_pixels(&c), 0);
    CHECK_EQ(c.v[0xF], 0);
}

TEST(drw_reads_sprite_with_wrapping_address) {
    BOOT(&c, 0xAFFF, 0xD002); /* řádky z 0xFFF a 0x000 */
    c.mem[0xFFF] = 0x80;
    c.mem[0x000] = 0x40;
    steps(&c, 2);
    CHECK_EQ(chip8_pixel(&c, 0, 0), 1);
    CHECK_EQ(chip8_pixel(&c, 1, 1), 1);
    CHECK_EQ(count_pixels(&c), 2);
}

/* ---- klávesnice ------------------------------------------------------------- */

TEST(skp_skips_when_key_down) {
    BOOT(&c, 0x6A0B, 0xEA9E, 0x0000, 0xEA9E);
    chip8_set_key(&c, 0xB, true);
    steps(&c, 2);
    CHECK_EQ(c.pc, 0x206);
    chip8_set_key(&c, 0xB, false);
    chip8_step(&c);
    CHECK_EQ(c.pc, 0x208);
}

TEST(sknp_skips_when_key_up) {
    BOOT(&c, 0x6A0B, 0xEAA1, 0x0000, 0xEAA1);
    steps(&c, 2);
    CHECK_EQ(c.pc, 0x206);
    chip8_set_key(&c, 0xB, true);
    chip8_step(&c);
    CHECK_EQ(c.pc, 0x208);
}

TEST(key_skip_uses_low_nibble) {
    BOOT(&c, 0x6AF3, 0xEA9E);
    chip8_set_key(&c, 3, true);
    steps(&c, 2);
    CHECK_EQ(c.pc, 0x206);
}

TEST(unknown_e_and_f_ops_are_invalid) {
    static const uint16_t bad[] = {0xE000, 0xE09F, 0xF000, 0xF0FF, 0xF066};
    for (size_t k = 0; k < sizeof bad / sizeof bad[0]; k++) {
        BOOT(&c, bad[k]);
        CHECK_EQ(chip8_step(&c), CHIP8_ERR_INVALID_OPCODE);
        CHECK_EQ(c.pc, 0x200);
    }
}

TEST(wait_key_blocks_until_press_and_release) {
    BOOT(&c, 0xF30A, 0x6401);
    CHECK_EQ(chip8_step(&c), CHIP8_WAIT_KEY);
    CHECK_EQ(chip8_step(&c), CHIP8_WAIT_KEY);
    CHECK_EQ(c.v[4], 0);
    chip8_set_key(&c, 0x7, true);
    CHECK_EQ(chip8_step(&c), CHIP8_WAIT_KEY); /* stisknuto, ale ještě nepuštěno */
    chip8_set_key(&c, 0x7, false);
    CHECK_EQ(c.v[3], 0x7);
    CHECK_EQ(chip8_step(&c), CHIP8_OK);
    CHECK_EQ(c.v[4], 1);
}

TEST(wait_key_ignores_key_held_before) {
    BOOT(&c, 0xF30A);
    chip8_set_key(&c, 0x2, true);
    chip8_step(&c);
    chip8_set_key(&c, 0x2, false); /* puštění klávesy stisknuté před FX0A */
    CHECK_EQ(chip8_step(&c), CHIP8_WAIT_KEY);
    chip8_set_key(&c, 0x9, true);
    chip8_set_key(&c, 0x9, false);
    CHECK_EQ(c.v[3], 0x9);
}

/* ---- časovače a paměť -------------------------------------------------- */

TEST(delay_timer_set_and_read) {
    BOOT(&c, 0x6005, 0xF015, 0xF107);
    steps(&c, 2);
    CHECK_EQ(c.delay_timer, 5);
    chip8_tick_timers(&c);
    chip8_tick_timers(&c);
    chip8_step(&c);
    CHECK_EQ(c.v[1], 3);
}

TEST(sound_timer_set) {
    BOOT(&c, 0x6009, 0xF018);
    steps(&c, 2);
    CHECK_EQ(c.sound_timer, 9);
    CHECK_EQ(c.delay_timer, 0);
}

TEST(add_i) {
    BOOT(&c, 0xA100, 0x6020, 0xF01E);
    steps(&c, 3);
    CHECK_EQ(c.i, 0x120);
}

TEST(ld_f_points_to_font) {
    BOOT(&c, 0x600A, 0xF029, 0x611C, 0xF129);
    steps(&c, 2);
    CHECK_EQ(c.i, CHIP8_FONT_ADDR + 10 * 5);
    CHECK_EQ(c.mem[c.i], 0xF0); /* horní řádek "A" */
    steps(&c, 2);
    CHECK_EQ(c.i, CHIP8_FONT_ADDR + 0xC * 5); /* jen spodní nibble */
}

TEST(bcd) {
    static const struct {
        uint8_t value, d[3];
    } cases[] = {
        {0, {0, 0, 0}}, {9, {0, 0, 9}}, {100, {1, 0, 0}}, {207, {2, 0, 7}}, {255, {2, 5, 5}}};
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        BOOT(&c, (uint16_t)(0x6500 | cases[k].value), 0xA300, 0xF533);
        steps(&c, 3);
        CHECK_EQ(c.mem[0x300], cases[k].d[0]);
        CHECK_EQ(c.mem[0x301], cases[k].d[1]);
        CHECK_EQ(c.mem[0x302], cases[k].d[2]);
        CHECK_EQ(c.i, 0x300);
    }
}

TEST(store_registers_up_to_x) {
    BOOT(&c, 0x6011, 0x6122, 0x6233, 0x6344, 0xA300, 0xF255);
    steps(&c, 6);
    CHECK_EQ(c.mem[0x300], 0x11);
    CHECK_EQ(c.mem[0x301], 0x22);
    CHECK_EQ(c.mem[0x302], 0x33);
    CHECK_EQ(c.mem[0x303], 0); /* V3 se neukládá */
    CHECK_EQ(c.i, 0x300);      /* moderní quirk: I se nemění */
}

TEST(load_registers_up_to_x) {
    BOOT(&c, 0xA300, 0xF165);
    c.mem[0x300] = 0xAB;
    c.mem[0x301] = 0xCD;
    c.mem[0x302] = 0xEF;
    steps(&c, 2);
    CHECK_EQ(c.v[0], 0xAB);
    CHECK_EQ(c.v[1], 0xCD);
    CHECK_EQ(c.v[2], 0);
}

TEST(store_load_wrap_at_end_of_memory) {
    BOOT(&c, 0x6077, 0x6188, 0xAFFF, 0xF155, 0x6000, 0x6100, 0xF165);
    steps(&c, 4);
    CHECK_EQ(c.mem[0xFFF], 0x77);
    CHECK_EQ(c.mem[0x000], 0x88);
    steps(&c, 3);
    CHECK_EQ(c.v[0], 0x77);
    CHECK_EQ(c.v[1], 0x88);
}

TEST(pc_out_of_range) {
    BOOT(&c, 0x1FFF);
    chip8_step(&c);
    CHECK_EQ(chip8_step(&c), CHIP8_ERR_PC_OUT_OF_RANGE);
    BOOT(&c, 0x1FFE);
    chip8_step(&c);
    CHECK_EQ(chip8_step(&c), CHIP8_OK); /* 0xFFE je ještě platná adresa */
}

void suite_cpu(void);
void suite_cpu(void) {
    RUN(cls_clears_screen);
    RUN(call_and_ret);
    RUN(nested_calls_return_in_order);
    RUN(ret_on_empty_stack_is_error);
    RUN(call_overflow_after_16_levels);
    RUN(sys_is_ignored);
    RUN(jp_sets_pc);
    RUN(se_byte_skips_only_when_equal);
    RUN(sne_byte_skips_only_when_different);
    RUN(se_reg_skips_only_when_equal);
    RUN(sne_reg_skips_only_when_different);
    RUN(skip_with_nonzero_low_nibble_is_invalid);
    RUN(ld_byte);
    RUN(add_byte_wraps_and_keeps_vf);
    RUN(ld_reg_copies);
    RUN(or_and_xor);
    RUN(add_reg_sets_carry);
    RUN(add_reg_flag_wins_when_x_is_vf);
    RUN(sub_sets_not_borrow);
    RUN(subn_sets_not_borrow);
    RUN(shr_shifts_vx_and_sets_lsb_flag);
    RUN(shl_shifts_vx_and_sets_msb_flag);
    RUN(shift_flag_wins_when_x_is_vf);
    RUN(unknown_alu_ops_are_invalid);
    RUN(ld_i);
    RUN(jp_v0_offset);
    RUN(rnd_is_masked_and_deterministic);
    RUN(rnd_depends_on_seed_and_varies);
    RUN(drw_draws_font_glyph);
    RUN(drw_xor_erases_and_reports_collision);
    RUN(drw_partial_overlap_sets_vf);
    RUN(drw_start_position_wraps);
    RUN(drw_clips_at_right_and_bottom_edge);
    RUN(drw_height_zero_draws_nothing);
    RUN(drw_reads_sprite_with_wrapping_address);
    RUN(skp_skips_when_key_down);
    RUN(sknp_skips_when_key_up);
    RUN(key_skip_uses_low_nibble);
    RUN(unknown_e_and_f_ops_are_invalid);
    RUN(wait_key_blocks_until_press_and_release);
    RUN(wait_key_ignores_key_held_before);
    RUN(delay_timer_set_and_read);
    RUN(sound_timer_set);
    RUN(add_i);
    RUN(ld_f_points_to_font);
    RUN(bcd);
    RUN(store_registers_up_to_x);
    RUN(load_registers_up_to_x);
    RUN(store_load_wrap_at_end_of_memory);
    RUN(pc_out_of_range);
}

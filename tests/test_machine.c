/* test_machine.c - inicializace, načtení ROM, časovače, snímky, hash. */
#include "chip8.h"
#include "helpers.h"
#include "test.h"

#include <string.h>

static chip8_t c;

TEST(init_resets_state_and_loads_font) {
    memset(&c, 0xAB, sizeof c);
    chip8_init(&c, chip8_quirks_preset(CHIP8_PRESET_VIP), 0);
    CHECK_EQ(c.pc, 0x200);
    CHECK_EQ(c.sp, 0);
    CHECK_EQ(c.i, 0);
    CHECK_EQ(c.v[0xF], 0);
    CHECK_EQ(c.cycles, 0);
    CHECK_EQ(c.rng_state, 1); /* semínko 0 by xorshift zastavilo */
    CHECK_EQ(c.wait_reg, -1);
    CHECK_EQ(count_pixels(&c), 0);
    static const uint8_t zero[5] = {0xF0, 0x90, 0x90, 0x90, 0xF0};
    static const uint8_t f[5] = {0xF0, 0x80, 0xF0, 0x80, 0x80};
    CHECK(memcmp(&c.mem[CHIP8_FONT_ADDR], zero, 5) == 0);
    CHECK(memcmp(&c.mem[CHIP8_FONT_ADDR + 15 * 5], f, 5) == 0);
    CHECK_EQ(c.mem[CHIP8_START_ADDR], 0);
}

TEST(load_accepts_max_size_and_rejects_more) {
    static uint8_t rom[CHIP8_MAX_ROM + 1];
    memset(rom, 0x5A, sizeof rom);
    chip8_init(&c, chip8_quirks_preset(CHIP8_PRESET_VIP), 1);
    CHECK(chip8_load(&c, rom, CHIP8_MAX_ROM));
    CHECK_EQ(c.mem[0x200], 0x5A);
    CHECK_EQ(c.mem[0xFFF], 0x5A);
    CHECK_EQ(c.mem[0x1FF], 0);
    chip8_init(&c, chip8_quirks_preset(CHIP8_PRESET_VIP), 1);
    CHECK(!chip8_load(&c, rom, CHIP8_MAX_ROM + 1));
    CHECK_EQ(c.mem[0x200], 0); /* odmítnutá ROM nic nepřepíše */
    CHECK(chip8_load(&c, rom, 0));
}

TEST(timers_count_down_to_zero) {
    BOOT(&c, 0x1200);
    c.delay_timer = 2;
    c.sound_timer = 1;
    chip8_tick_timers(&c);
    CHECK_EQ(c.delay_timer, 1);
    CHECK_EQ(c.sound_timer, 0);
    chip8_tick_timers(&c);
    chip8_tick_timers(&c);
    CHECK_EQ(c.delay_timer, 0);
    CHECK_EQ(c.sound_timer, 0);
}

TEST(run_frame_executes_n_cycles_and_ticks_once) {
    BOOT(&c, 0x7001, 0x1200); /* V0++ ve smyčce */
    c.delay_timer = 10;
    CHECK_EQ(chip8_run_frame(&c, 10), CHIP8_OK);
    CHECK_EQ(c.cycles, 10);
    CHECK_EQ(c.v[0], 5);
    CHECK_EQ(c.delay_timer, 9);
}

TEST(run_frame_stops_on_error) {
    BOOT(&c, 0x6001, 0x00EE, 0x6002);
    c.delay_timer = 10;
    CHECK_EQ(chip8_run_frame(&c, 10), CHIP8_ERR_STACK_UNDERFLOW);
    CHECK_EQ(c.cycles, 2);
    CHECK_EQ(c.v[0], 1);
    CHECK_EQ(c.delay_timer, 10);
    CHECK_EQ(c.pc, 0x202);
}

TEST(run_frame_spins_while_waiting) {
    BOOT(&c, 0xF00A);
    CHECK_EQ(chip8_run_frame(&c, 5), CHIP8_WAIT_KEY);
    CHECK_EQ(c.cycles, 5);
    CHECK_EQ(c.pc, 0x202);
}

TEST(timers_drive_a_delay_loop) {
    /* LD V0,3; LD DT,V0; loop: LD V0,DT; SE V0,0; JP loop; LD V1,1; JP self */
    BOOT(&c, 0x6003, 0xF015, 0xF007, 0x3000, 0x1204, 0x6101, 0x120C);
    int frames = 0;
    while (c.v[1] == 0 && frames < 100) {
        chip8_run_frame(&c, 8);
        frames++;
    }
    CHECK_EQ(c.v[1], 1);
    CHECK_EQ(frames, 4); /* 3 tiky časovače + dokončení ve 4. snímku */
}

TEST(set_key_out_of_range_is_ignored) {
    BOOT(&c, 0xF30A);
    chip8_step(&c);
    chip8_set_key(&c, 16, true);
    chip8_set_key(&c, 16, false);
    chip8_set_key(&c, 1000, true);
    CHECK_EQ(chip8_step(&c), CHIP8_WAIT_KEY);
    for (int k = 0; k < CHIP8_NUM_KEYS; k++) {
        CHECK(!c.keys[k]);
    }
}

TEST(program_sum_and_bcd) {
    /* součet 1..10 do V0 a BCD na 0x300 */
    BOOT(&c, 0x6000, 0x6101, 0x8014, 0x7101, 0x310B, 0x1204, 0xA300, 0xF033, 0x1210);
    steps(&c, 200);
    CHECK_EQ(c.v[0], 55);
    CHECK_EQ(c.mem[0x300], 0);
    CHECK_EQ(c.mem[0x301], 5);
    CHECK_EQ(c.mem[0x302], 5);
    CHECK_EQ(c.pc, 0x210);
}

TEST(framebuffer_hash) {
    BOOT(&c, 0x1200);
    CHECK_EQ(chip8_fb_hash(&c), 0x28c31cf8df2ec325ll); /* FNV-1a 2048 nulových bajtů */
    const uint64_t blank = chip8_fb_hash(&c);
    c.fb[0] = 1;
    const uint64_t one = chip8_fb_hash(&c);
    CHECK(one != blank);
    c.fb[0] = 0;
    c.fb[CHIP8_WIDTH * CHIP8_HEIGHT - 1] = 1;
    CHECK(chip8_fb_hash(&c) != blank);
    CHECK(chip8_fb_hash(&c) != one);
}

TEST(status_strings_and_errors) {
    CHECK_STR(chip8_status_str(CHIP8_OK), "ok");
    CHECK_STR(chip8_status_str(CHIP8_ERR_INVALID_OPCODE), "invalid opcode");
    CHECK_STR(chip8_status_str(CHIP8_ERR_STACK_OVERFLOW), "stack overflow");
    CHECK(!chip8_is_error(CHIP8_OK));
    CHECK(!chip8_is_error(CHIP8_WAIT_KEY));
    CHECK(!chip8_is_error(CHIP8_WAIT_VBLANK));
    CHECK(chip8_is_error(CHIP8_ERR_INVALID_OPCODE));
    CHECK(chip8_is_error(CHIP8_ERR_STACK_OVERFLOW));
    CHECK(chip8_is_error(CHIP8_ERR_STACK_UNDERFLOW));
    CHECK(chip8_is_error(CHIP8_ERR_PC_OUT_OF_RANGE));
}

void suite_machine(void);
void suite_machine(void) {
    RUN(init_resets_state_and_loads_font);
    RUN(load_accepts_max_size_and_rejects_more);
    RUN(timers_count_down_to_zero);
    RUN(run_frame_executes_n_cycles_and_ticks_once);
    RUN(run_frame_stops_on_error);
    RUN(run_frame_spins_while_waiting);
    RUN(timers_drive_a_delay_loop);
    RUN(set_key_out_of_range_is_ignored);
    RUN(program_sum_and_bcd);
    RUN(framebuffer_hash);
    RUN(status_strings_and_errors);
}

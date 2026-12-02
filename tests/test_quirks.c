/* test_quirks.c - chování, ve kterém se historické interprety liší. */
#include "chip8.h"
#include "helpers.h"
#include "test.h"

static chip8_t c;

static chip8_quirks_t modern_quirks(void) {
    return chip8_quirks_preset(CHIP8_PRESET_MODERN);
}

TEST(presets_differ_where_expected) {
    const chip8_quirks_t vip = chip8_quirks_preset(CHIP8_PRESET_VIP);
    const chip8_quirks_t mod = chip8_quirks_preset(CHIP8_PRESET_MODERN);
    CHECK(vip.shift_uses_vy && !mod.shift_uses_vy);
    CHECK(vip.load_store_inc && !mod.load_store_inc);
    CHECK(!vip.jump_uses_vx && mod.jump_uses_vx);
    CHECK(vip.logic_reset_vf && !mod.logic_reset_vf);
    CHECK(vip.display_wait && !mod.display_wait);
    CHECK(vip.clip_sprites && mod.clip_sprites);
}

TEST(shift_uses_vy_on) {
    chip8_quirks_t q = modern_quirks();
    q.shift_uses_vy = true;
    BOOT_Q(&c, q, 0x60FF, 0x6103, 0x8016, 0x62FF, 0x6381, 0x823E);
    steps(&c, 3);
    CHECK_EQ(c.v[0], 0x01); /* 3 >> 1 */
    CHECK_EQ(c.v[1], 0x03); /* VY beze změny */
    CHECK_EQ(c.v[0xF], 1);
    steps(&c, 3);
    CHECK_EQ(c.v[2], 0x02); /* 0x81 << 1 */
    CHECK_EQ(c.v[0xF], 1);
}

TEST(shift_uses_vy_off) {
    BOOT_Q(&c, modern_quirks(), 0x6010, 0x6103, 0x8016, 0x6240, 0x823E);
    steps(&c, 3);
    CHECK_EQ(c.v[0], 0x08);
    CHECK_EQ(c.v[0xF], 0);
    steps(&c, 2);
    CHECK_EQ(c.v[2], 0x80);
}

TEST(load_store_increments_i) {
    chip8_quirks_t q = modern_quirks();
    q.load_store_inc = true;
    BOOT_Q(&c, q, 0xA300, 0xF255, 0xF065);
    steps(&c, 2);
    CHECK_EQ(c.i, 0x303); /* I + X + 1 */
    chip8_step(&c);
    CHECK_EQ(c.i, 0x304);
}

TEST(jump_uses_vx) {
    /* BXNN: B2 30 -> 0x230 + V2 */
    BOOT_Q(&c, modern_quirks(), 0x6005, 0x6210, 0xB230);
    steps(&c, 3);
    CHECK_EQ(c.pc, 0x240);
}

TEST(jump_uses_v0) {
    BOOT_Q(&c, chip8_quirks_preset(CHIP8_PRESET_VIP), 0x6005, 0x6210, 0xB230);
    steps(&c, 3);
    CHECK_EQ(c.pc, 0x235);
}

TEST(jump_offset_wraps_to_12_bits) {
    BOOT_Q(&c, chip8_quirks_preset(CHIP8_PRESET_VIP), 0x60FF, 0xBFFF);
    steps(&c, 2);
    CHECK_EQ(c.pc, (0xFFF + 0xFF) & 0xFFF);
}

TEST(logic_ops_reset_vf) {
    chip8_quirks_t q = modern_quirks();
    q.logic_reset_vf = true;
    static const uint16_t ops[] = {0x8011, 0x8012, 0x8013};
    for (size_t k = 0; k < 3; k++) {
        BOOT_Q(&c, q, 0x6F55, ops[k]);
        steps(&c, 2);
        CHECK_EQ(c.v[0xF], 0);
    }
    q.logic_reset_vf = false;
    BOOT_Q(&c, q, 0x6F55, 0x8011);
    steps(&c, 2);
    CHECK_EQ(c.v[0xF], 0x55);
}

TEST(sprites_wrap_when_clipping_off) {
    chip8_quirks_t q = modern_quirks();
    q.clip_sprites = false;
    BOOT_Q(&c, q, 0x603E, 0x611F, 0xA300, 0xD012); /* x=62, y=31 */
    c.mem[0x300] = 0xF0;
    c.mem[0x301] = 0x80;
    steps(&c, 4);
    CHECK_EQ(chip8_pixel(&c, 62, 31), 1);
    CHECK_EQ(chip8_pixel(&c, 63, 31), 1);
    CHECK_EQ(chip8_pixel(&c, 0, 31), 1); /* přetečení doprava */
    CHECK_EQ(chip8_pixel(&c, 1, 31), 1);
    CHECK_EQ(chip8_pixel(&c, 62, 0), 1); /* přetečení dolů */
    CHECK_EQ(count_pixels(&c), 5);
}

TEST(display_wait_limits_draws_to_one_per_frame) {
    chip8_quirks_t q = modern_quirks();
    q.display_wait = true;
    BOOT_Q(&c, q, 0xF029, 0xD005, 0xD005);
    chip8_step(&c);
    /* první DRW musí počkat na začátek snímku */
    CHECK_EQ(chip8_step(&c), CHIP8_WAIT_VBLANK);
    CHECK_EQ(c.pc, 0x202);
    CHECK_EQ(count_pixels(&c), 0);
    chip8_tick_timers(&c);
    CHECK_EQ(chip8_step(&c), CHIP8_OK);
    CHECK(count_pixels(&c) > 0);
    /* druhé DRW ve stejném snímku čeká */
    CHECK_EQ(chip8_step(&c), CHIP8_WAIT_VBLANK);
    CHECK_EQ(c.pc, 0x204);
    chip8_tick_timers(&c);
    CHECK_EQ(chip8_step(&c), CHIP8_OK);
    CHECK_EQ(count_pixels(&c), 0);
}

TEST(display_wait_off_draws_immediately) {
    BOOT_Q(&c, modern_quirks(), 0xF029, 0xD005, 0xD005);
    CHECK_EQ(steps(&c, 2), CHIP8_OK);
    CHECK(count_pixels(&c) > 0);
    CHECK_EQ(chip8_step(&c), CHIP8_OK);
    CHECK_EQ(count_pixels(&c), 0);
}

void suite_quirks(void);
void suite_quirks(void) {
    RUN(presets_differ_where_expected);
    RUN(shift_uses_vy_on);
    RUN(shift_uses_vy_off);
    RUN(load_store_increments_i);
    RUN(jump_uses_vx);
    RUN(jump_uses_v0);
    RUN(jump_offset_wraps_to_12_bits);
    RUN(logic_ops_reset_vf);
    RUN(sprites_wrap_when_clipping_off);
    RUN(display_wait_limits_draws_to_one_per_frame);
    RUN(display_wait_off_draws_immediately);
}

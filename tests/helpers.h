/* helpers.h - příprava stroje s krátkým programem pro testy instrukcí. */
#ifndef HELPERS_H
#define HELPERS_H

#include "chip8.h"

static inline void boot_program(chip8_t *c, chip8_quirks_t q, const uint16_t *prog, size_t n) {
    uint8_t rom[CHIP8_MAX_ROM];
    for (size_t k = 0; k < n; k++) {
        rom[2 * k] = (uint8_t)(prog[k] >> 8);
        rom[2 * k + 1] = (uint8_t)(prog[k] & 0xFF);
    }
    chip8_init(c, q, 1);
    chip8_load(c, rom, 2 * n);
}

/* BOOT(&c, 0x6005, 0x7003) - moderní quirks (bez čekání na snímek) */
#define BOOT(c, ...)                                                                               \
    do {                                                                                           \
        const uint16_t prog_[] = {__VA_ARGS__};                                                    \
        boot_program((c), chip8_quirks_preset(CHIP8_PRESET_MODERN), prog_,                         \
                     sizeof prog_ / sizeof prog_[0]);                                              \
    } while (0)

#define BOOT_Q(c, q, ...)                                                                          \
    do {                                                                                           \
        const uint16_t prog_[] = {__VA_ARGS__};                                                    \
        boot_program((c), (q), prog_, sizeof prog_ / sizeof prog_[0]);                             \
    } while (0)

/* Provede n kroků a vrátí stav posledního. */
static inline chip8_status_t steps(chip8_t *c, int n) {
    chip8_status_t st = CHIP8_OK;
    for (int k = 0; k < n; k++) {
        st = chip8_step(c);
    }
    return st;
}

static inline int count_pixels(const chip8_t *c) {
    int n = 0;
    for (size_t k = 0; k < sizeof c->fb; k++) {
        n += c->fb[k];
    }
    return n;
}

#endif

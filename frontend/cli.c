/* cli.c - přepínače příkazové řádky, načtení ROM a headless režim. */
#include "cli.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void cli_usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s [options] ROM\n"
            "\n"
            "Options:\n"
            "  --preset vip|modern   quirk preset (default: vip)\n"
            "  --quirk NAME=on|off   override one quirk: shift, loadstore, jump,\n"
            "                        vfreset, clip, dispwait (repeatable)\n"
            "  --speed N             instructions per 60 Hz frame (default: 11)\n"
            "  --seed N              seed for the RND instruction (default: 1)\n"
            "  --headless            run without UI, print framebuffer hash\n"
            "  --cycles N            headless: number of CPU cycles (default: 1000)\n"
            "  --dump                headless: print the framebuffer as text\n"
            "  --scale N             SDL frontend: window scale (default: 12)\n"
            "  -h, --help            show this help\n"
            "\n"
            "Keys:  1 2 3 4      CHIP-8:  1 2 3 C\n"
            "       Q W E R               4 5 6 D\n"
            "       A S D F               7 8 9 E\n"
            "       Z X C V               A 0 B F      Esc = quit\n",
            prog);
}

static bool parse_ull(const char *s, unsigned long long max, unsigned long long *out) {
    if (!s || !*s || *s == '-') {
        return false;
    }
    char *end = NULL;
    errno = 0;
    const unsigned long long v = strtoull(s, &end, 0);
    if (errno != 0 || *end != '\0' || v > max) {
        return false;
    }
    *out = v;
    return true;
}

static bool set_quirk(chip8_quirks_t *q, const char *spec) {
    const char *eq = strchr(spec, '=');
    if (!eq) {
        return false;
    }
    bool value;
    if (strcmp(eq + 1, "on") == 0) {
        value = true;
    } else if (strcmp(eq + 1, "off") == 0) {
        value = false;
    } else {
        return false;
    }
    const size_t len = (size_t)(eq - spec);
    static const struct {
        const char *name;
        size_t offset;
    } QUIRKS[] = {
        {"shift", offsetof(chip8_quirks_t, shift_uses_vy)},
        {"loadstore", offsetof(chip8_quirks_t, load_store_inc)},
        {"jump", offsetof(chip8_quirks_t, jump_uses_vx)},
        {"vfreset", offsetof(chip8_quirks_t, logic_reset_vf)},
        {"clip", offsetof(chip8_quirks_t, clip_sprites)},
        {"dispwait", offsetof(chip8_quirks_t, display_wait)},
    };
    for (size_t k = 0; k < sizeof QUIRKS / sizeof QUIRKS[0]; k++) {
        if (strlen(QUIRKS[k].name) == len && strncmp(QUIRKS[k].name, spec, len) == 0) {
            *(bool *)((char *)q + QUIRKS[k].offset) = value;
            return true;
        }
    }
    return false;
}

int cli_parse(int argc, char **argv, cli_options_t *opt) {
    memset(opt, 0, sizeof *opt);
    opt->quirks = chip8_quirks_preset(CHIP8_PRESET_VIP);
    opt->seed = 1;
    opt->cycles_per_frame = 11;
    opt->max_cycles = 1000;
    opt->scale = 12;

    /* Preset se aplikuje dřív než jednotlivé --quirk, ať nezáleží na pořadí. */
    for (int k = 1; k + 1 < argc; k++) {
        if (strcmp(argv[k], "--preset") == 0) {
            if (strcmp(argv[k + 1], "vip") == 0) {
                opt->quirks = chip8_quirks_preset(CHIP8_PRESET_VIP);
            } else if (strcmp(argv[k + 1], "modern") == 0) {
                opt->quirks = chip8_quirks_preset(CHIP8_PRESET_MODERN);
            } else {
                fprintf(stderr, "error: unknown preset '%s'\n", argv[k + 1]);
                return 2;
            }
        }
    }

    for (int k = 1; k < argc; k++) {
        const char *a = argv[k];
        const char *val = k + 1 < argc ? argv[k + 1] : NULL;
        unsigned long long num = 0;

        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            cli_usage(argv[0]);
            return 1;
        } else if (strcmp(a, "--headless") == 0) {
            opt->headless = true;
        } else if (strcmp(a, "--dump") == 0) {
            opt->dump = true;
        } else if (strcmp(a, "--preset") == 0) {
            if (!val) {
                fprintf(stderr, "error: --preset expects vip or modern\n");
                return 2;
            }
            k++; /* hodnota už zpracována výše */
        } else if (strcmp(a, "--quirk") == 0) {
            if (!val || !set_quirk(&opt->quirks, val)) {
                fprintf(stderr, "error: --quirk expects NAME=on|off\n");
                return 2;
            }
            k++;
        } else if (strcmp(a, "--speed") == 0) {
            if (!parse_ull(val, 100000, &num) || num == 0) {
                fprintf(stderr, "error: --speed expects a number 1..100000\n");
                return 2;
            }
            opt->cycles_per_frame = (unsigned)num;
            k++;
        } else if (strcmp(a, "--seed") == 0) {
            if (!parse_ull(val, UINT32_MAX, &num)) {
                fprintf(stderr, "error: --seed expects a 32-bit number\n");
                return 2;
            }
            opt->seed = (uint32_t)num;
            k++;
        } else if (strcmp(a, "--cycles") == 0) {
            if (!parse_ull(val, ~0ull, &num)) {
                fprintf(stderr, "error: --cycles expects a number\n");
                return 2;
            }
            opt->max_cycles = num;
            k++;
        } else if (strcmp(a, "--scale") == 0) {
            if (!parse_ull(val, 64, &num) || num == 0) {
                fprintf(stderr, "error: --scale expects a number 1..64\n");
                return 2;
            }
            opt->scale = (unsigned)num;
            k++;
        } else if (a[0] == '-' && a[1] != '\0') {
            fprintf(stderr, "error: unknown option '%s'\n", a);
            return 2;
        } else if (opt->rom_path) {
            fprintf(stderr, "error: more than one ROM given\n");
            return 2;
        } else {
            opt->rom_path = a;
        }
    }

    if (!opt->rom_path) {
        cli_usage(argv[0]);
        return 2;
    }
    return 0;
}

bool cli_load_machine(const cli_options_t *opt, chip8_t *c) {
    FILE *f = fopen(opt->rom_path, "rb");
    if (!f) {
        fprintf(stderr, "error: cannot open '%s': %s\n", opt->rom_path, strerror(errno));
        return false;
    }
    static uint8_t rom[CHIP8_MAX_ROM + 1];
    const size_t len = fread(rom, 1, sizeof rom, f);
    const bool read_error = ferror(f) != 0;
    fclose(f);
    if (read_error) {
        fprintf(stderr, "error: cannot read '%s'\n", opt->rom_path);
        return false;
    }

    chip8_init(c, opt->quirks, opt->seed);
    if (!chip8_load(c, rom, len)) {
        fprintf(stderr, "error: ROM is larger than %d bytes\n", CHIP8_MAX_ROM);
        return false;
    }
    return true;
}

int cli_map_key(int ch) {
    static const char LAYOUT[16] = {'x', '1', '2', '3', 'q', 'w', 'e', 'a',
                                    's', 'd', 'z', 'c', '4', 'r', 'f', 'v'};
    if (ch < 0 || ch > 255) {
        return -1;
    }
    ch = tolower(ch);
    for (int k = 0; k < 16; k++) {
        if (LAYOUT[k] == ch) {
            return k;
        }
    }
    return -1;
}

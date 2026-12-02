/*
 * chip8.c - interpret instrukcí CHIP-8.
 *
 * Zdroj chování: Cowgod's Chip-8 Technical Reference a dokumentace
 * k původnímu interpretu COSMAC VIP. Rozdíly mezi interprety řeší quirks.
 */
#include "chip8.h"

#include <string.h>

static const uint8_t FONT[16 * 5] = {
    0xF0, 0x90, 0x90, 0x90, 0xF0, /* 0 */
    0x20, 0x60, 0x20, 0x20, 0x70, /* 1 */
    0xF0, 0x10, 0xF0, 0x80, 0xF0, /* 2 */
    0xF0, 0x10, 0xF0, 0x10, 0xF0, /* 3 */
    0x90, 0x90, 0xF0, 0x10, 0x10, /* 4 */
    0xF0, 0x80, 0xF0, 0x10, 0xF0, /* 5 */
    0xF0, 0x80, 0xF0, 0x90, 0xF0, /* 6 */
    0xF0, 0x10, 0x20, 0x40, 0x40, /* 7 */
    0xF0, 0x90, 0xF0, 0x90, 0xF0, /* 8 */
    0xF0, 0x90, 0xF0, 0x10, 0xF0, /* 9 */
    0xF0, 0x90, 0xF0, 0x90, 0x90, /* A */
    0xE0, 0x90, 0xE0, 0x90, 0xE0, /* B */
    0xF0, 0x80, 0x80, 0x80, 0xF0, /* C */
    0xE0, 0x90, 0x90, 0x90, 0xE0, /* D */
    0xF0, 0x80, 0xF0, 0x80, 0xF0, /* E */
    0xF0, 0x80, 0xF0, 0x80, 0x80, /* F */
};

chip8_quirks_t chip8_quirks_preset(chip8_preset_t preset) {
    chip8_quirks_t q;
    if (preset == CHIP8_PRESET_MODERN) {
        q.shift_uses_vy = false;
        q.load_store_inc = false;
        q.jump_uses_vx = true;
        q.logic_reset_vf = false;
        q.clip_sprites = true;
        q.display_wait = false;
    } else {
        q.shift_uses_vy = true;
        q.load_store_inc = true;
        q.jump_uses_vx = false;
        q.logic_reset_vf = true;
        q.clip_sprites = true;
        q.display_wait = true;
    }
    return q;
}

void chip8_init(chip8_t *c, chip8_quirks_t quirks, uint32_t seed) {
    memset(c, 0, sizeof *c);
    memcpy(&c->mem[CHIP8_FONT_ADDR], FONT, sizeof FONT);
    c->pc = CHIP8_START_ADDR;
    c->quirks = quirks;
    c->rng_state = seed ? seed : 1u;
    c->wait_reg = -1;
    c->wait_key = -1;
}

bool chip8_load(chip8_t *c, const uint8_t *rom, size_t len) {
    if (len > CHIP8_MAX_ROM) {
        return false;
    }
    if (len > 0) {
        memcpy(&c->mem[CHIP8_START_ADDR], rom, len);
    }
    return true;
}

static uint8_t next_random(chip8_t *c) {
    uint32_t x = c->rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    c->rng_state = x;
    /* násobení promíchá horní bity - první výstupy xorshiftu z malého semínka jsou malé */
    return (uint8_t)((x * 0x9E3779B1u) >> 24);
}

/* Adresy počítané z I se zalomí do 4 KiB, takže ROM nikdy nesáhne mimo pole. */
static uint8_t *mem_at(chip8_t *c, unsigned addr) {
    return &c->mem[addr & (CHIP8_MEM_SIZE - 1)];
}

static void draw_sprite(chip8_t *c, uint8_t vx, uint8_t vy, unsigned height) {
    const unsigned x0 = vx % CHIP8_WIDTH;
    const unsigned y0 = vy % CHIP8_HEIGHT;
    c->v[0xF] = 0;
    for (unsigned row = 0; row < height; row++) {
        unsigned y = y0 + row;
        if (y >= CHIP8_HEIGHT) {
            if (c->quirks.clip_sprites) {
                break;
            }
            y %= CHIP8_HEIGHT;
        }
        const uint8_t bits = *mem_at(c, c->i + row);
        for (unsigned col = 0; col < 8; col++) {
            if (!(bits & (0x80u >> col))) {
                continue;
            }
            unsigned x = x0 + col;
            if (x >= CHIP8_WIDTH) {
                if (c->quirks.clip_sprites) {
                    break;
                }
                x %= CHIP8_WIDTH;
            }
            uint8_t *px = &c->fb[y * CHIP8_WIDTH + x];
            if (*px) {
                c->v[0xF] = 1;
            }
            *px ^= 1;
        }
    }
    c->fb_dirty = true;
}

/* Aritmetika a logika 8XYn. Vrací false pro neznámé n. */
static bool exec_alu(chip8_t *c, unsigned x, unsigned y, unsigned n) {
    uint8_t *vx = &c->v[x];
    const uint8_t vy = c->v[y];
    uint8_t flag;

    switch (n) {
    case 0x0: *vx = vy; return true;
    case 0x1:
        *vx |= vy;
        if (c->quirks.logic_reset_vf) {
            c->v[0xF] = 0;
        }
        return true;
    case 0x2:
        *vx &= vy;
        if (c->quirks.logic_reset_vf) {
            c->v[0xF] = 0;
        }
        return true;
    case 0x3:
        *vx ^= vy;
        if (c->quirks.logic_reset_vf) {
            c->v[0xF] = 0;
        }
        return true;
    case 0x4: {
        const unsigned sum = (unsigned)*vx + vy;
        *vx = (uint8_t)sum;
        c->v[0xF] = (uint8_t)(sum >> 8); /* příznak se zapíše až po výsledku */
        return true;
    }
    case 0x5:
        flag = *vx >= vy;
        *vx = (uint8_t)(*vx - vy);
        c->v[0xF] = flag;
        return true;
    case 0x6: {
        const uint8_t src = c->quirks.shift_uses_vy ? vy : *vx;
        flag = src & 1u;
        *vx = (uint8_t)(src >> 1);
        c->v[0xF] = flag;
        return true;
    }
    case 0x7:
        flag = vy >= *vx;
        *vx = (uint8_t)(vy - *vx);
        c->v[0xF] = flag;
        return true;
    case 0xE: {
        const uint8_t src = c->quirks.shift_uses_vy ? vy : *vx;
        flag = (uint8_t)(src >> 7);
        *vx = (uint8_t)(src << 1);
        c->v[0xF] = flag;
        return true;
    }
    default: return false;
    }
}

/* Instrukce FXnn. */
static chip8_status_t exec_misc(chip8_t *c, unsigned x, unsigned nn) {
    switch (nn) {
    case 0x07: c->v[x] = c->delay_timer; return CHIP8_OK;
    case 0x0A:
        /* Čeká na stisk a puštění klávesy - dokončí ho chip8_set_key(). */
        c->wait_reg = (int8_t)x;
        c->wait_key = -1;
        return CHIP8_WAIT_KEY;
    case 0x15: c->delay_timer = c->v[x]; return CHIP8_OK;
    case 0x18: c->sound_timer = c->v[x]; return CHIP8_OK;
    case 0x1E: c->i = (uint16_t)(c->i + c->v[x]); return CHIP8_OK;
    case 0x29: c->i = (uint16_t)(CHIP8_FONT_ADDR + (c->v[x] & 0xFu) * 5u); return CHIP8_OK;
    case 0x33:
        *mem_at(c, c->i) = (uint8_t)(c->v[x] / 100);
        *mem_at(c, c->i + 1u) = (uint8_t)(c->v[x] / 10 % 10);
        *mem_at(c, c->i + 2u) = (uint8_t)(c->v[x] % 10);
        return CHIP8_OK;
    case 0x55:
        for (unsigned r = 0; r <= x; r++) {
            *mem_at(c, c->i + r) = c->v[r];
        }
        if (c->quirks.load_store_inc) {
            c->i = (uint16_t)(c->i + x + 1u);
        }
        return CHIP8_OK;
    case 0x65:
        for (unsigned r = 0; r <= x; r++) {
            c->v[r] = *mem_at(c, c->i + r);
        }
        if (c->quirks.load_store_inc) {
            c->i = (uint16_t)(c->i + x + 1u);
        }
        return CHIP8_OK;
    default: return CHIP8_ERR_INVALID_OPCODE;
    }
}

static chip8_status_t execute(chip8_t *c, uint16_t op) {
    const unsigned x = (op >> 8) & 0xFu;
    const unsigned y = (op >> 4) & 0xFu;
    const unsigned n = op & 0xFu;
    const uint8_t nn = (uint8_t)(op & 0xFFu);
    const uint16_t nnn = op & 0xFFFu;

    switch (op >> 12) {
    case 0x0:
        if (op == 0x00E0) {
            memset(c->fb, 0, sizeof c->fb);
            c->fb_dirty = true;
        } else if (op == 0x00EE) {
            if (c->sp == 0) {
                return CHIP8_ERR_STACK_UNDERFLOW;
            }
            c->pc = c->stack[--c->sp];
        }
        /* 0NNN (SYS) volá strojový kód RCA 1802 - moderní interprety ho ignorují. */
        return CHIP8_OK;
    case 0x1: c->pc = nnn; return CHIP8_OK;
    case 0x2:
        if (c->sp >= CHIP8_STACK_DEPTH) {
            return CHIP8_ERR_STACK_OVERFLOW;
        }
        c->stack[c->sp++] = c->pc;
        c->pc = nnn;
        return CHIP8_OK;
    case 0x3:
        if (c->v[x] == nn) {
            c->pc += 2;
        }
        return CHIP8_OK;
    case 0x4:
        if (c->v[x] != nn) {
            c->pc += 2;
        }
        return CHIP8_OK;
    case 0x5:
        if (n != 0) {
            return CHIP8_ERR_INVALID_OPCODE;
        }
        if (c->v[x] == c->v[y]) {
            c->pc += 2;
        }
        return CHIP8_OK;
    case 0x6: c->v[x] = nn; return CHIP8_OK;
    case 0x7: c->v[x] = (uint8_t)(c->v[x] + nn); return CHIP8_OK; /* VF se nemění */
    case 0x8: return exec_alu(c, x, y, n) ? CHIP8_OK : CHIP8_ERR_INVALID_OPCODE;
    case 0x9:
        if (n != 0) {
            return CHIP8_ERR_INVALID_OPCODE;
        }
        if (c->v[x] != c->v[y]) {
            c->pc += 2;
        }
        return CHIP8_OK;
    case 0xA: c->i = nnn; return CHIP8_OK;
    case 0xB:
        c->pc = (uint16_t)((nnn + c->v[c->quirks.jump_uses_vx ? x : 0]) & 0xFFFu);
        return CHIP8_OK;
    case 0xC: c->v[x] = next_random(c) & nn; return CHIP8_OK;
    case 0xD:
        if (c->quirks.display_wait) {
            if (!c->vblank) {
                c->pc -= 2; /* instrukci zopakujeme v dalším snímku */
                return CHIP8_WAIT_VBLANK;
            }
            c->vblank = false;
        }
        draw_sprite(c, c->v[x], c->v[y], n);
        return CHIP8_OK;
    case 0xE:
        if (nn == 0x9E) {
            if (c->keys[c->v[x] & 0xFu]) {
                c->pc += 2;
            }
            return CHIP8_OK;
        }
        if (nn == 0xA1) {
            if (!c->keys[c->v[x] & 0xFu]) {
                c->pc += 2;
            }
            return CHIP8_OK;
        }
        return CHIP8_ERR_INVALID_OPCODE;
    default: /* 0xF */ return exec_misc(c, x, nn);
    }
}

chip8_status_t chip8_step(chip8_t *c) {
    c->cycles++;
    if (c->wait_reg >= 0) {
        return CHIP8_WAIT_KEY;
    }
    if (c->pc > CHIP8_MEM_SIZE - 2) {
        return CHIP8_ERR_PC_OUT_OF_RANGE;
    }
    const uint16_t addr = c->pc;
    const uint16_t op = (uint16_t)((c->mem[addr] << 8) | c->mem[addr + 1]);
    c->pc = (uint16_t)(addr + 2);

    const chip8_status_t st = execute(c, op);
    if (chip8_is_error(st)) {
        c->pc = addr; /* PC ukazuje na vadnou instrukci, frontend ji může vypsat */
    }
    return st;
}

void chip8_tick_timers(chip8_t *c) {
    if (c->delay_timer > 0) {
        c->delay_timer--;
    }
    if (c->sound_timer > 0) {
        c->sound_timer--;
    }
    c->vblank = true;
}

chip8_status_t chip8_run_frame(chip8_t *c, unsigned cycles) {
    chip8_status_t st = CHIP8_OK;
    for (unsigned k = 0; k < cycles; k++) {
        st = chip8_step(c);
        if (chip8_is_error(st)) {
            return st;
        }
    }
    chip8_tick_timers(c);
    return st;
}

void chip8_set_key(chip8_t *c, unsigned key, bool down) {
    if (key >= CHIP8_NUM_KEYS) {
        return;
    }
    c->keys[key] = down;
    if (c->wait_reg < 0) {
        return;
    }
    if (down) {
        c->wait_key = (int8_t)key;
    } else if (c->wait_key == (int8_t)key) {
        /* Jako na COSMAC VIP se FX0A dokončí až po puštění klávesy. */
        c->v[c->wait_reg] = (uint8_t)key;
        c->wait_reg = -1;
        c->wait_key = -1;
    }
}

uint64_t chip8_fb_hash(const chip8_t *c) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t k = 0; k < sizeof c->fb; k++) {
        h ^= c->fb[k];
        h *= 0x100000001b3ull;
    }
    return h;
}

const char *chip8_status_str(chip8_status_t status) {
    switch (status) {
    case CHIP8_OK: return "ok";
    case CHIP8_WAIT_KEY: return "waiting for key";
    case CHIP8_WAIT_VBLANK: return "waiting for vblank";
    case CHIP8_ERR_INVALID_OPCODE: return "invalid opcode";
    case CHIP8_ERR_STACK_OVERFLOW: return "stack overflow";
    case CHIP8_ERR_STACK_UNDERFLOW: return "stack underflow";
    case CHIP8_ERR_PC_OUT_OF_RANGE: return "program counter out of range";
    }
    return "unknown";
}

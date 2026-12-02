/*
 * chip8.h - jádro emulátoru CHIP-8.
 *
 * Knihovna nedělá žádné I/O: nečte soubory, nekreslí, nečte klávesnici.
 * Frontend jí předá ROM jako pole bajtů, volá chip8_step()/chip8_tick_timers()
 * a sám rozhoduje, jak zobrazit framebuffer a odkud brát stisky kláves.
 */
#ifndef CHIP8_H
#define CHIP8_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CHIP8_WIDTH       64
#define CHIP8_HEIGHT      32
#define CHIP8_MEM_SIZE    4096
#define CHIP8_START_ADDR  0x200
#define CHIP8_FONT_ADDR   0x050
#define CHIP8_STACK_DEPTH 16
#define CHIP8_NUM_KEYS    16
#define CHIP8_MAX_ROM     (CHIP8_MEM_SIZE - CHIP8_START_ADDR)

/*
 * Chování, ve kterém se historické interprety liší. Výchozí hodnoty
 * odpovídají původnímu interpretu na COSMAC VIP (1977).
 */
typedef struct {
    bool shift_uses_vy;  /* 8XY6/8XYE: VX = VY >> 1 (VIP), jinak VX >>= 1 */
    bool load_store_inc; /* FX55/FX65 posunou I o X+1 (VIP), jinak I zůstane */
    bool jump_uses_vx;   /* BXNN skočí na XNN + VX (CHIP-48), jinak NNN + V0 */
    bool logic_reset_vf; /* 8XY1/8XY2/8XY3 vynulují VF (VIP) */
    bool clip_sprites;   /* sprity se u okraje ořežou (VIP), jinak se zalomí */
    bool display_wait;   /* DXYN čeká na vertikální zatemnění, max. 60 kreslení/s */
} chip8_quirks_t;

typedef enum {
    CHIP8_PRESET_VIP,    /* původní COSMAC VIP */
    CHIP8_PRESET_MODERN, /* chování většiny moderních interpretů (CHIP-48/SCHIP) */
} chip8_preset_t;

typedef enum {
    CHIP8_OK = 0,
    CHIP8_WAIT_KEY,    /* FX0A čeká na stisk a puštění klávesy */
    CHIP8_WAIT_VBLANK, /* DXYN čeká na další snímek (quirk display_wait) */
    CHIP8_ERR_INVALID_OPCODE,
    CHIP8_ERR_STACK_OVERFLOW,
    CHIP8_ERR_STACK_UNDERFLOW,
    CHIP8_ERR_PC_OUT_OF_RANGE,
} chip8_status_t;

typedef struct {
    uint8_t mem[CHIP8_MEM_SIZE];
    uint8_t v[16];
    uint16_t i;
    uint16_t pc;
    uint16_t stack[CHIP8_STACK_DEPTH];
    uint8_t sp;
    uint8_t delay_timer;
    uint8_t sound_timer;

    uint8_t fb[CHIP8_WIDTH * CHIP8_HEIGHT]; /* 0 nebo 1, řádek po řádku */
    bool fb_dirty;                          /* framebuffer se od posledního vynulování změnil */
    bool keys[CHIP8_NUM_KEYS];

    chip8_quirks_t quirks;
    uint32_t rng_state; /* xorshift32, deterministický podle semínka */
    uint64_t cycles;    /* počet volání chip8_step() */

    /* vnitřní stav čekání (FX0A a display_wait) */
    int8_t wait_reg; /* registr, do kterého FX0A uloží klávesu, nebo -1 */
    int8_t wait_key; /* klávesa stisknutá během čekání, nebo -1 */
    bool vblank;     /* od posledního kreslení proběhl tik časovačů */
} chip8_t;

/* Sada quirků podle historického interpretu. */
chip8_quirks_t chip8_quirks_preset(chip8_preset_t preset);

/* Vynuluje stroj, nahraje font a nastaví PC na 0x200. Semínko 0 se nahradí 1. */
void chip8_init(chip8_t *c, chip8_quirks_t quirks, uint32_t seed);

/* Nahraje ROM na adresu 0x200. Vrací false, pokud je ROM větší než 3584 B. */
bool chip8_load(chip8_t *c, const uint8_t *rom, size_t len);

/* Provede jednu instrukci (jeden cyklus CPU). */
chip8_status_t chip8_step(chip8_t *c);

/* Tik 60 Hz: sníží časovače a ohlásí vertikální zatemnění. */
void chip8_tick_timers(chip8_t *c);

/*
 * Jeden snímek: `cycles` volání chip8_step() a pak chip8_tick_timers().
 * Čekací stavy nejsou chyba, cyklus se jen „protočí“. Vrací první chybu
 * (a snímek ukončí), jinak stav posledního kroku.
 */
chip8_status_t chip8_run_frame(chip8_t *c, unsigned cycles);

/* Stisk/puštění klávesy 0x0-0xF. Klávesy mimo rozsah se ignorují. */
void chip8_set_key(chip8_t *c, unsigned key, bool down);

/* Hodnota pixelu (0/1). */
static inline uint8_t chip8_pixel(const chip8_t *c, unsigned x, unsigned y) {
    return c->fb[y * CHIP8_WIDTH + x];
}

/* FNV-1a 64 přes framebuffer - pro smoke testy a regresní kontrolu. */
uint64_t chip8_fb_hash(const chip8_t *c);

/* Lidsky čitelný popis stavu. */
const char *chip8_status_str(chip8_status_t status);

/* Chyba = stav, ve kterém nemá smysl pokračovat. */
static inline bool chip8_is_error(chip8_status_t status) {
    return status >= CHIP8_ERR_INVALID_OPCODE;
}

/*
 * Disassembler jedné instrukce do syntaxe podle Cowgod's Technical Reference
 * (stejnou syntaxi čte tools/c8asm.py). `labels`, pokud není NULL, je funkce,
 * která pro adresu vrátí jméno návěští nebo NULL. Vrací false pro neplatný
 * opcode - pak do bufferu zapíše "DW 0xNNNN".
 */
typedef const char *(*chip8_label_fn)(uint16_t addr, void *ctx);
bool chip8_disasm(uint16_t opcode, char *buf, size_t buflen, chip8_label_fn labels, void *ctx);

/* Cíl skoku/volání/LD I, pokud ho instrukce má (pro generování návěští). */
bool chip8_branch_target(uint16_t opcode, uint16_t *target);

#ifdef __cplusplus
}
#endif

#endif /* CHIP8_H */

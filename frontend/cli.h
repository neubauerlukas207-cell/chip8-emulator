/* cli.h - společné parsování přepínačů a načtení ROM pro všechny frontendy. */
#ifndef CHIP8_CLI_H
#define CHIP8_CLI_H

#include "chip8.h"

typedef struct {
    const char *rom_path;
    chip8_quirks_t quirks;
    uint32_t seed;
    unsigned cycles_per_frame; /* instrukcí na snímek 60 Hz */
    bool headless;
    unsigned long long max_cycles; /* headless: kolik cyklů provést */
    bool dump;                     /* headless: vypsat framebuffer jako text */
    unsigned scale;                /* SDL: zvětšení okna */
} cli_options_t;

/* Vrací 0 = pokračovat, 1 = skončit úspěšně (--help), 2 = chyba použití. */
int cli_parse(int argc, char **argv, cli_options_t *opt);

void cli_usage(const char *prog);

/* Načte ROM ze souboru a připraví stroj. Při chybě vypíše hlášku a vrátí false. */
bool cli_load_machine(const cli_options_t *opt, chip8_t *c);

/* Mapování QWERTY kláves na hex klávesnici COSMAC VIP, -1 = není mapováno. */
int cli_map_key(int ch);

#endif

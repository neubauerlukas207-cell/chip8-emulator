/*
 * disasm_main.c - chip8-disasm: výpis ROM jako assembler.
 *
 * Výstup jde znovu sestavit nástrojem tools/c8asm.py na identické bajty.
 * Cíle skoků, volání a LD I uvnitř ROM dostanou návěští L_XXX.
 */
#include "chip8.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    bool is_target[CHIP8_MAX_ROM];
    char names[CHIP8_MAX_ROM][8];
    size_t len;
} labels_t;

static bool in_rom(const labels_t *l, uint16_t addr) {
    return addr >= CHIP8_START_ADDR && (size_t)(addr - CHIP8_START_ADDR) < l->len &&
           (addr - CHIP8_START_ADDR) % 2 == 0;
}

static const char *label_for(uint16_t addr, void *ctx) {
    labels_t *l = ctx;
    if (!in_rom(l, addr) || !l->is_target[addr - CHIP8_START_ADDR]) {
        return NULL;
    }
    char *name = l->names[addr - CHIP8_START_ADDR];
    snprintf(name, sizeof l->names[0], "L_%03X", (unsigned)addr);
    return name;
}

int main(int argc, char **argv) {
    if (argc != 2 || argv[1][0] == '-') {
        fprintf(stderr, "Usage: %s ROM\n", argv[0]);
        return 2;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) {
        fprintf(stderr, "error: cannot open '%s': %s\n", argv[1], strerror(errno));
        return 1;
    }
    static uint8_t rom[CHIP8_MAX_ROM + 1];
    const size_t len = fread(rom, 1, sizeof rom, f);
    fclose(f);
    if (len > CHIP8_MAX_ROM) {
        fprintf(stderr, "error: ROM is larger than %d bytes\n", CHIP8_MAX_ROM);
        return 1;
    }

    static labels_t labels;
    labels.len = len;

    /* 1. průchod: najít cíle skoků */
    for (size_t off = 0; off + 1 < len; off += 2) {
        const uint16_t op = (uint16_t)(rom[off] << 8 | rom[off + 1]);
        uint16_t target;
        if (chip8_branch_target(op, &target) && in_rom(&labels, target)) {
            labels.is_target[target - CHIP8_START_ADDR] = true;
        }
    }

    /* 2. průchod: výpis */
    printf("; %s (%zu bytes)\n", argv[1], len);
    for (size_t off = 0; off < len; off += 2) {
        const uint16_t addr = (uint16_t)(CHIP8_START_ADDR + off);
        if (labels.is_target[off]) {
            printf("%s:\n", label_for(addr, &labels));
        }
        char text[64];
        if (off + 1 < len) {
            const uint16_t op = (uint16_t)(rom[off] << 8 | rom[off + 1]);
            chip8_disasm(op, text, sizeof text, label_for, &labels);
            printf("    %-20s ; %03X  %04X\n", text, (unsigned)addr, (unsigned)op);
        } else {
            snprintf(text, sizeof text, "DB 0x%02X", (unsigned)rom[off]);
            printf("    %-20s ; %03X  %02X\n", text, (unsigned)addr, (unsigned)rom[off]);
        }
    }
    return 0;
}

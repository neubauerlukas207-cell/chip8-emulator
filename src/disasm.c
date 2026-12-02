/*
 * disasm.c - převod opcode na text (Cowgod syntaxe).
 *
 * Výstup je platný vstup pro tools/c8asm.py, takže ROM jde rozebrat
 * a znovu sestavit na stejné bajty (ověřuje to CI).
 */
#include "chip8.h"

#include <stdio.h>

static void fmt_addr(char *out, size_t len, uint16_t addr, chip8_label_fn labels, void *ctx) {
    const char *name = labels ? labels(addr, ctx) : NULL;
    if (name) {
        snprintf(out, len, "%s", name);
    } else {
        snprintf(out, len, "0x%03X", (unsigned)addr);
    }
}

bool chip8_branch_target(uint16_t op, uint16_t *target) {
    switch (op >> 12) {
    case 0x1:
    case 0x2:
    case 0xA: *target = op & 0xFFFu; return true;
    default: return false;
    }
}

bool chip8_disasm(uint16_t op, char *buf, size_t len, chip8_label_fn labels, void *ctx) {
    const unsigned x = (op >> 8) & 0xFu;
    const unsigned y = (op >> 4) & 0xFu;
    const unsigned n = op & 0xFu;
    const unsigned nn = op & 0xFFu;
    const unsigned nnn = op & 0xFFFu;
    char addr[48];

    switch (op >> 12) {
    case 0x0:
        if (op == 0x00E0) {
            snprintf(buf, len, "CLS");
        } else if (op == 0x00EE) {
            snprintf(buf, len, "RET");
        } else {
            snprintf(buf, len, "SYS 0x%03X", nnn);
        }
        return true;
    case 0x1:
        fmt_addr(addr, sizeof addr, (uint16_t)nnn, labels, ctx);
        snprintf(buf, len, "JP %s", addr);
        return true;
    case 0x2:
        fmt_addr(addr, sizeof addr, (uint16_t)nnn, labels, ctx);
        snprintf(buf, len, "CALL %s", addr);
        return true;
    case 0x3: snprintf(buf, len, "SE V%X, 0x%02X", x, nn); return true;
    case 0x4: snprintf(buf, len, "SNE V%X, 0x%02X", x, nn); return true;
    case 0x5:
        if (n != 0) {
            break;
        }
        snprintf(buf, len, "SE V%X, V%X", x, y);
        return true;
    case 0x6: snprintf(buf, len, "LD V%X, 0x%02X", x, nn); return true;
    case 0x7: snprintf(buf, len, "ADD V%X, 0x%02X", x, nn); return true;
    case 0x8: {
        static const char *const ALU[16] = {"LD", "OR", "AND", "XOR", "ADD", "SUB", "SHR", "SUBN",
                                            NULL, NULL, NULL,  NULL,  NULL,  NULL,  "SHL", NULL};
        if (!ALU[n]) {
            break;
        }
        snprintf(buf, len, "%s V%X, V%X", ALU[n], x, y);
        return true;
    }
    case 0x9:
        if (n != 0) {
            break;
        }
        snprintf(buf, len, "SNE V%X, V%X", x, y);
        return true;
    case 0xA:
        fmt_addr(addr, sizeof addr, (uint16_t)nnn, labels, ctx);
        snprintf(buf, len, "LD I, %s", addr);
        return true;
    case 0xB: snprintf(buf, len, "JP V0, 0x%03X", nnn); return true;
    case 0xC: snprintf(buf, len, "RND V%X, 0x%02X", x, nn); return true;
    case 0xD: snprintf(buf, len, "DRW V%X, V%X, %u", x, y, n); return true;
    case 0xE:
        if (nn == 0x9E) {
            snprintf(buf, len, "SKP V%X", x);
            return true;
        }
        if (nn == 0xA1) {
            snprintf(buf, len, "SKNP V%X", x);
            return true;
        }
        break;
    default:
        switch (nn) {
        case 0x07: snprintf(buf, len, "LD V%X, DT", x); return true;
        case 0x0A: snprintf(buf, len, "LD V%X, K", x); return true;
        case 0x15: snprintf(buf, len, "LD DT, V%X", x); return true;
        case 0x18: snprintf(buf, len, "LD ST, V%X", x); return true;
        case 0x1E: snprintf(buf, len, "ADD I, V%X", x); return true;
        case 0x29: snprintf(buf, len, "LD F, V%X", x); return true;
        case 0x33: snprintf(buf, len, "LD B, V%X", x); return true;
        case 0x55: snprintf(buf, len, "LD [I], V%X", x); return true;
        case 0x65: snprintf(buf, len, "LD V%X, [I]", x); return true;
        default: break;
        }
        break;
    }
    snprintf(buf, len, "DW 0x%04X", (unsigned)op);
    return false;
}

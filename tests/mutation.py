#!/usr/bin/env python3
"""Ověří, že jednotkové testy opravdu hlídají chování (mutační test).

Do kopie zdrojáků postupně zanese typické chyby - špatný příznak, posunutou
mez, zapomenutý krok - a pro každou očekává, že `make test` selže.
Mutant, který testy přežije, znamená díru v testech.

Použití: python3 tests/mutation.py   (proměnná CC vybere překladač)
"""

import os
import pathlib
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent

# (soubor, původní text, chybný text)
MUTANTS = [
    ("src/chip8.c", "c->v[0xF] = (uint8_t)(sum >> 8);", "c->v[0xF] = 0;"),
    ("src/chip8.c", "flag = *vx >= vy;", "flag = *vx > vy;"),
    ("src/chip8.c", "flag = vy >= *vx;", "flag = vy > *vx;"),
    ("src/chip8.c", "flag = src & 1u;", "flag = (uint8_t)(src >> 7);"),
    ("src/chip8.c", "*vx = (uint8_t)(src << 1);", "*vx = (uint8_t)(src << 2);"),
    ("src/chip8.c", "if (*px) {", "if (!*px) {"),
    ("src/chip8.c", "c->pc = c->stack[--c->sp];", "c->pc = c->stack[c->sp - 1];"),
    ("src/chip8.c", "if (c->sp >= CHIP8_STACK_DEPTH) {", "if (c->sp > CHIP8_STACK_DEPTH) {"),
    ("src/chip8.c", "(uint8_t)(c->v[x] / 10 % 10)", "(uint8_t)(c->v[x] % 10)"),
    ("src/chip8.c", "for (unsigned r = 0; r <= x; r++) {\n            *mem_at",
     "for (unsigned r = 0; r < x; r++) {\n            *mem_at"),
    ("src/chip8.c", "c->i = (uint16_t)(c->i + c->v[x]);", "c->i = c->v[x];"),
    ("src/chip8.c", "x %= CHIP8_WIDTH;", "x = 0;"),
    ("src/chip8.c", "c->vblank = true;", "c->vblank = false;"),
    ("src/chip8.c", "if (c->v[x] != nn) {", "if (c->v[x] == nn) {"),
    ("src/chip8.c", "c->v[c->wait_reg] = (uint8_t)key;", "c->v[c->wait_reg] = 0;"),
    ("src/chip8.c", "c->v[c->quirks.jump_uses_vx ? x : 0]", "c->v[0]"),
    ("src/chip8.c", "if (c->quirks.logic_reset_vf) {\n            c->v[0xF] = 0;\n        }\n        return true;\n    case 0x2:",
     "return true;\n    case 0x2:"),
    ("src/chip8.c", "if (c->delay_timer > 0) {", "if (c->delay_timer > 1) {"),
    ("src/chip8.c", "h *= 0x100000001b3ull;", "h += 0x100000001b3ull;"),
    ("src/disasm.c", '"SHR", "SUBN"', '"SHR", "SUB"'),
    ("src/disasm.c", "case 0xA: *target", "case 0xB: *target"),
]


def main() -> int:
    cc = os.environ.get("CC", "cc")
    survivors = 0
    with tempfile.TemporaryDirectory() as tmp:
        work = pathlib.Path(tmp)
        for n, (rel, before, after) in enumerate(MUTANTS, start=1):
            for item in ("src", "include", "tests"):
                shutil.rmtree(work / item, ignore_errors=True)
                shutil.copytree(ROOT / item, work / item)
            shutil.copy(ROOT / "Makefile", work / "Makefile")
            shutil.rmtree(work / "build", ignore_errors=True)

            path = work / rel
            text = path.read_text(encoding="utf-8")
            if text.count(before) != 1:
                print(f"ERROR #{n}: '{before}' found {text.count(before)}x in {rel}")
                return 2
            path.write_text(text.replace(before, after), encoding="utf-8")

            res = subprocess.run(["make", "-s", "-C", str(work), f"CC={cc}", "test"],
                                 capture_output=True, text=True)
            label = before.splitlines()[0]
            if res.returncode == 0:
                survivors += 1
                print(f"SURVIVED #{n:2} {rel}: {label}")
            else:
                failed = [ln for ln in res.stdout.splitlines() + res.stderr.splitlines()
                          if ln.startswith("FAIL ")]
                print(f"killed   #{n:2} {rel}: {label}  ({len(failed)} failing tests)")

    print(f"\n{len(MUTANTS) - survivors}/{len(MUTANTS)} mutants killed")
    return 1 if survivors else 0


if __name__ == "__main__":
    sys.exit(main())

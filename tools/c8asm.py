#!/usr/bin/env python3
"""c8asm - malý dvouprůchodový assembler pro CHIP-8.

Syntaxe podle Cowgod's Chip-8 Technical Reference (stejnou vypisuje
chip8-disasm, takže výstup disassembleru jde znovu sestavit):

    ; komentář
    WIDTH   EQU 64            ; konstanta
    start:  LD V0, 10         ; návěští a instrukce
            DRW V0, V1, 5
            JP start
    logo:   DB 0b11110000, 0x90, $90
            DW 0x1234

Čísla: desítková, 0x / $ / # šestnáctková, 0b binární. Operand může být
jednoduchý výraz se sčítáním a odčítáním (``logo + 5``, ``WIDTH - 8``).
"""

from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass

START_ADDR = 0x200
MAX_ROM = 0x1000 - START_ADDR


class AsmError(Exception):
    def __init__(self, line: int, message: str):
        super().__init__(f"line {line}: {message}")
        self.line = line
        self.message = message


@dataclass
class Statement:
    line: int
    addr: int
    op: str  # mnemonic nebo direktiva (velkými písmeny)
    args: list[str]


REG_RE = re.compile(r"^V([0-9A-F])$", re.IGNORECASE)
LABEL_RE = re.compile(r"^[A-Za-z_.][A-Za-z0-9_.]*$")
TOKEN_RE = re.compile(r"\s*([+-])\s*")


def split_args(text: str) -> list[str]:
    text = text.strip()
    return [a.strip() for a in text.split(",")] if text else []


def parse_number(tok: str) -> int | None:
    t = tok.strip()
    try:
        if t.lower().startswith("0x"):
            return int(t[2:], 16)
        if t.startswith(("$", "#")):
            return int(t[1:], 16)
        if t.lower().startswith("0b"):
            return int(t[2:], 2)
        if t.isdigit():
            return int(t, 10)
    except ValueError:
        return None
    return None


class Assembler:
    def __init__(self) -> None:
        self.symbols: dict[str, int] = {}
        self.statements: list[Statement] = []

    # ---- výrazy ---------------------------------------------------------

    def eval(self, expr: str, line: int) -> int:
        parts = TOKEN_RE.split(expr.strip())
        # ["a", "+", "b", "-", "c"]; úvodní znaménko dá prázdný první prvek
        if parts and parts[0] == "":
            parts = ["0", *parts[1:]]
        if not parts or len(parts) % 2 == 0:
            raise AsmError(line, f"invalid expression '{expr}'")
        total = self.term(parts[0], line)
        for sign, term in zip(parts[1::2], parts[2::2]):
            value = self.term(term, line)
            total = total + value if sign == "+" else total - value
        return total

    def term(self, tok: str, line: int) -> int:
        num = parse_number(tok)
        if num is not None:
            return num
        if tok in self.symbols:
            return self.symbols[tok]
        if LABEL_RE.match(tok):
            raise AsmError(line, f"undefined symbol '{tok}'")
        raise AsmError(line, f"invalid operand '{tok}'")

    def value(self, expr: str, line: int, lo: int, hi: int, what: str) -> int:
        v = self.eval(expr, line)
        if not lo <= v <= hi:
            raise AsmError(line, f"{what} out of range: {v}")
        return v

    def addr(self, expr: str, line: int) -> int:
        return self.value(expr, line, 0, 0xFFF, "address")

    def byte(self, expr: str, line: int) -> int:
        return self.value(expr, line, -128, 255, "byte") & 0xFF

    @staticmethod
    def reg(tok: str, line: int) -> int:
        m = REG_RE.match(tok.strip())
        if not m:
            raise AsmError(line, f"expected register V0-VF, got '{tok}'")
        return int(m.group(1), 16)

    # ---- 1. průchod -----------------------------------------------------

    def first_pass(self, source: str) -> None:
        pc = START_ADDR
        for lineno, raw in enumerate(source.splitlines(), start=1):
            text = raw.split(";", 1)[0].strip()
            if not text:
                continue

            m = re.match(r"^([A-Za-z_.][A-Za-z0-9_.]*)\s+EQU\s+(.+)$", text, re.IGNORECASE)
            if m:
                self.define(m.group(1), self.eval(m.group(2), lineno), lineno)
                continue

            m = re.match(r"^([A-Za-z_.][A-Za-z0-9_.]*)\s*:(.*)$", text)
            if m:
                self.define(m.group(1), pc, lineno)
                text = m.group(2).strip()
                if not text:
                    continue

            parts = text.split(None, 1)
            op = parts[0].upper()
            rest = parts[1] if len(parts) > 1 else ""
            args = split_args(rest)
            self.statements.append(Statement(lineno, pc, op, args))
            if op == "DB":
                pc += len(args)
            elif op == "DW":
                pc += 2 * len(args)
            else:
                pc += 2
            if pc - START_ADDR > MAX_ROM:
                raise AsmError(lineno, "program does not fit into memory")

    def define(self, name: str, value: int, line: int) -> None:
        if name in self.symbols:
            raise AsmError(line, f"duplicate symbol '{name}'")
        if REG_RE.match(name) or name.upper() in {"I", "DT", "ST", "K", "F", "B"}:
            raise AsmError(line, f"'{name}' is a reserved name")
        self.symbols[name] = value

    # ---- 2. průchod -----------------------------------------------------

    def assemble(self, source: str) -> bytes:
        self.first_pass(source)
        out = bytearray()
        for st in self.statements:
            if st.op == "DB":
                if not st.args:
                    raise AsmError(st.line, "DB needs at least one value")
                out += bytes(self.byte(a, st.line) for a in st.args)
            elif st.op == "DW":
                if not st.args:
                    raise AsmError(st.line, "DW needs at least one value")
                for a in st.args:
                    out += self.value(a, st.line, 0, 0xFFFF, "word").to_bytes(2, "big")
            else:
                out += self.encode(st).to_bytes(2, "big")
        return bytes(out)

    def encode(self, st: Statement) -> int:
        op, a, ln = st.op, st.args, st.line
        up = [x.upper() for x in a]

        def need(n: int) -> None:
            if len(a) != n:
                raise AsmError(ln, f"{op} expects {n} operand(s), got {len(a)}")

        def is_reg(i: int) -> bool:
            return i < len(a) and REG_RE.match(a[i]) is not None

        if op == "CLS":
            need(0)
            return 0x00E0
        if op == "RET":
            need(0)
            return 0x00EE
        if op == "SYS":
            need(1)
            return self.addr(a[0], ln)
        if op == "CALL":
            need(1)
            return 0x2000 | self.addr(a[0], ln)
        if op == "JP":
            if len(a) == 2:
                if up[0] != "V0":
                    raise AsmError(ln, "JP with offset must use V0")
                return 0xB000 | self.addr(a[1], ln)
            need(1)
            return 0x1000 | self.addr(a[0], ln)
        if op in ("SE", "SNE"):
            need(2)
            x = self.reg(a[0], ln)
            if is_reg(1):
                return (0x5000 if op == "SE" else 0x9000) | x << 8 | self.reg(a[1], ln) << 4
            return (0x3000 if op == "SE" else 0x4000) | x << 8 | self.byte(a[1], ln)
        if op == "LD":
            return self.encode_ld(a, up, ln)
        if op == "ADD":
            need(2)
            if up[0] == "I":
                return 0xF01E | self.reg(a[1], ln) << 8
            x = self.reg(a[0], ln)
            if is_reg(1):
                return 0x8004 | x << 8 | self.reg(a[1], ln) << 4
            return 0x7000 | x << 8 | self.byte(a[1], ln)
        alu = {"OR": 1, "AND": 2, "XOR": 3, "SUB": 5, "SUBN": 7}
        if op in alu:
            need(2)
            return 0x8000 | self.reg(a[0], ln) << 8 | self.reg(a[1], ln) << 4 | alu[op]
        if op in ("SHR", "SHL"):
            if len(a) not in (1, 2):
                raise AsmError(ln, f"{op} expects 1 or 2 operands")
            x = self.reg(a[0], ln)
            y = self.reg(a[1], ln) if len(a) == 2 else x
            return 0x8000 | x << 8 | y << 4 | (0x6 if op == "SHR" else 0xE)
        if op == "RND":
            need(2)
            return 0xC000 | self.reg(a[0], ln) << 8 | self.byte(a[1], ln)
        if op == "DRW":
            need(3)
            n = self.value(a[2], ln, 0, 15, "sprite height")
            return 0xD000 | self.reg(a[0], ln) << 8 | self.reg(a[1], ln) << 4 | n
        if op == "SKP":
            need(1)
            return 0xE09E | self.reg(a[0], ln) << 8
        if op == "SKNP":
            need(1)
            return 0xE0A1 | self.reg(a[0], ln) << 8
        raise AsmError(ln, f"unknown instruction '{op}'")

    def encode_ld(self, a: list[str], up: list[str], ln: int) -> int:
        if len(a) != 2:
            raise AsmError(ln, f"LD expects 2 operands, got {len(a)}")
        dst, src = up
        special_dst = {"DT": 0xF015, "ST": 0xF018, "F": 0xF029, "B": 0xF033, "[I]": 0xF055}
        if dst in special_dst:
            return special_dst[dst] | self.reg(a[1], ln) << 8
        if dst == "I":
            return 0xA000 | self.addr(a[1], ln)
        x = self.reg(a[0], ln)
        special_src = {"DT": 0xF007, "K": 0xF00A, "[I]": 0xF065}
        if src in special_src:
            return special_src[src] | x << 8
        if REG_RE.match(src):
            return 0x8000 | x << 8 | self.reg(a[1], ln) << 4
        return 0x6000 | x << 8 | self.byte(a[1], ln)


def assemble(source: str) -> bytes:
    return Assembler().assemble(source)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="CHIP-8 assembler")
    ap.add_argument("source", help="input .asm file")
    ap.add_argument("-o", "--output", required=True, help="output ROM file")
    args = ap.parse_args(argv)

    with open(args.source, encoding="utf-8") as f:
        source = f.read()
    try:
        rom = assemble(source)
    except AsmError as e:
        print(f"{args.source}:{e.line}: error: {e.message}", file=sys.stderr)
        return 1
    with open(args.output, "wb") as f:
        f.write(rom)
    print(f"{args.output}: {len(rom)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())

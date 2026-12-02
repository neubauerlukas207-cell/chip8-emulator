"""Testy assembleru tools/c8asm.py (python3 -m unittest discover -s tests)."""

import pathlib
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

from c8asm import AsmError, assemble  # noqa: E402


def words(source: str) -> list[int]:
    rom = assemble(source)
    return [rom[i] << 8 | rom[i + 1] for i in range(0, len(rom), 2)]


class EncodingTest(unittest.TestCase):
    # stejná tabulka jako v tests/test_disasm.c, jen obráceně
    CASES = {
        "CLS": 0x00E0, "RET": 0x00EE, "SYS 0xABC": 0x0ABC, "JP 0x234": 0x1234,
        "CALL 0x468": 0x2468, "SE VA, 0x0F": 0x3A0F, "SNE VB, 0xFF": 0x4BFF,
        "SE V1, VE": 0x51E0, "LD VC, 0x12": 0x6C12, "ADD VD, 0x01": 0x7D01,
        "LD V1, V2": 0x8120, "OR V1, V2": 0x8121, "AND V1, V2": 0x8122,
        "XOR V1, V2": 0x8123, "ADD V1, V2": 0x8124, "SUB V1, V2": 0x8125,
        "SHR V1, V2": 0x8126, "SUBN V1, V2": 0x8127, "SHL V1, V2": 0x812E,
        "SNE VA, VB": 0x9AB0, "LD I, 0x2F0": 0xA2F0, "JP V0, 0x300": 0xB300,
        "RND V7, 0xAA": 0xC7AA, "DRW V1, V2, 15": 0xD12F, "SKP V5": 0xE59E,
        "SKNP V5": 0xE5A1, "LD V6, DT": 0xF607, "LD V6, K": 0xF60A,
        "LD DT, V6": 0xF615, "LD ST, V6": 0xF618, "ADD I, V6": 0xF61E,
        "LD F, V6": 0xF629, "LD B, V6": 0xF633, "LD [I], V6": 0xF655,
        "LD V6, [I]": 0xF665,
    }

    def test_all_35_instructions(self):
        self.assertEqual(len(self.CASES), 35)
        for text, op in self.CASES.items():
            with self.subTest(text=text):
                self.assertEqual(words(text), [op])

    def test_case_and_whitespace_insensitive_mnemonics(self):
        self.assertEqual(words("  ld\tva ,  0x0f"), [0x6A0F])
        self.assertEqual(words("drw v1,v2,5"), [0xD125])

    def test_shift_with_one_operand_uses_same_register(self):
        self.assertEqual(words("SHR V3\nSHL V4"), [0x8336, 0x844E])

    def test_number_formats(self):
        self.assertEqual(words("LD V0, 255\nLD V0, $FF\nLD V0, #ff\nLD V0, 0b11111111"),
                         [0x60FF] * 4)

    def test_negative_byte_is_twos_complement(self):
        self.assertEqual(words("ADD V2, -1"), [0x72FF])


class SymbolTest(unittest.TestCase):
    def test_forward_and_backward_labels(self):
        src = """
        start:  JP end
                LD I, data
        end:    JP start
        data:   DB 1, 2, 3
        """
        rom = assemble(src)
        self.assertEqual(rom, bytes([0x12, 0x04, 0xA2, 0x06, 0x12, 0x00, 1, 2, 3]))

    def test_label_on_its_own_line(self):
        self.assertEqual(words("loop:\n  JP loop"), [0x1200])

    def test_equ_and_expressions(self):
        src = "W EQU 64\nSIZE EQU W - 8\nLD V0, SIZE\nLD V1, SIZE + 2\nLD I, data + 1\ndata: DB 0"
        self.assertEqual(assemble(src)[:6], bytes([0x60, 56, 0x61, 58, 0xA2, 0x07]))

    def test_db_and_dw(self):
        self.assertEqual(assemble("DB 0x12, 0b1\nDW 0xBEEF, 7"), bytes([0x12, 1, 0xBE, 0xEF, 0, 7]))

    def test_odd_sized_data_shifts_following_labels(self):
        rom = assemble("DB 1\nnext: JP next")
        self.assertEqual(rom, bytes([1, 0x12, 0x01]))

    def test_comments_are_ignored(self):
        self.assertEqual(words("; jen komentář\nCLS ; smazat\n   ;\n"), [0x00E0])


class ErrorTest(unittest.TestCase):
    def assert_error(self, src: str, line: int, fragment: str):
        with self.assertRaises(AsmError) as ctx:
            assemble(src)
        self.assertEqual(ctx.exception.line, line)
        self.assertIn(fragment, ctx.exception.message)

    def test_unknown_instruction(self):
        self.assert_error("CLS\nFOO V1", 2, "unknown instruction")

    def test_undefined_symbol(self):
        self.assert_error("JP nowhere", 1, "undefined symbol")

    def test_duplicate_label(self):
        self.assert_error("a: CLS\na: RET", 2, "duplicate")

    def test_reserved_label(self):
        self.assert_error("V1: CLS", 1, "reserved")

    def test_values_out_of_range(self):
        self.assert_error("LD V0, 256", 1, "byte out of range")
        self.assert_error("JP 0x1000", 1, "address out of range")
        self.assert_error("DRW V0, V1, 16", 1, "sprite height out of range")
        self.assert_error("DW 0x10000", 1, "word out of range")

    def test_bad_register_and_operand_count(self):
        self.assert_error("ADD V0, VG", 1, "undefined symbol 'VG'")
        self.assert_error("LD V0, 1x", 1, "invalid operand")
        self.assert_error("OR V0, 5", 1, "expected register")
        self.assert_error("CLS V0", 1, "expects 0 operand")
        self.assert_error("JP V1, 0x200", 1, "must use V0")

    def test_program_too_large(self):
        self.assert_error("DB " + ", ".join(["0"] * 3585), 1, "does not fit")


class DemoRomTest(unittest.TestCase):
    def test_committed_demo_rom_matches_source(self):
        source = (ROOT / "roms" / "bounce.asm").read_text(encoding="utf-8")
        committed = (ROOT / "roms" / "bounce.ch8").read_bytes()
        self.assertEqual(assemble(source), committed)


if __name__ == "__main__":
    unittest.main()

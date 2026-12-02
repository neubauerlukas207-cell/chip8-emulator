#!/bin/sh
# smoke.sh CHIP8 DISASM - spustí hotové programy tak, jak je spustí uživatel.
#
# 1. headless běh demo ROM N cyklů a kontrola hashe framebufferu (pro oba presety)
# 2. chybové stavy: vadná ROM, neexistující soubor, špatný přepínač
# 3. disassembler: ROM -> asm -> ROM musí dát identické bajty (potřebuje python3)
set -eu

CHIP8=$1
DISASM=$2
ROOT=$(cd "$(dirname "$0")/.." && pwd)
ROM="$ROOT/roms/bounce.ch8"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

# Očekávané hashe spočítala i nezávislá implementace v Pythonu.
check_hash() { # preset cycles expected
    out=$("$CHIP8" --headless --preset "$1" --cycles "$2" "$ROM")
    hash=$(printf '%s\n' "$out" | sed -n 's/^framebuffer hash: //p')
    [ "$hash" = "$3" ] || fail "$1 after $2 cycles: expected $3, got '$hash'"
    echo "ok   bounce.ch8 --preset $1 --cycles $2 -> $hash"
}
check_hash vip 5000 52b874734aace84d
check_hash modern 5000 2d78c7a4a7f70ecd

# Výpis obrazovky musí obsahovat logo "C8" (horní hrana obou písmen).
"$CHIP8" --headless --cycles 5000 --dump "$ROM" >"$TMP/dump.txt"
grep -q '\.######\.\.\.######\.' "$TMP/dump.txt" || fail "logo not found in framebuffer dump"
echo "ok   framebuffer dump shows the logo"

# Vadná ROM (RET s prázdným zásobníkem) musí skončit chybou s popisem.
printf '\000\356' >"$TMP/bad.ch8"
if "$CHIP8" --headless "$TMP/bad.ch8" 2>"$TMP/err.txt"; then
    fail "bad ROM should fail"
fi
grep -q 'stack underflow' "$TMP/err.txt" || fail "missing error message: $(cat "$TMP/err.txt")"
echo "ok   bad ROM reports: $(cat "$TMP/err.txt")"

set +e
"$CHIP8" --headless "$TMP/missing.ch8" 2>/dev/null
[ $? -eq 1 ] || fail "missing ROM should exit with 1"
"$CHIP8" --bogus "$ROM" 2>/dev/null
[ $? -eq 2 ] || fail "unknown option should exit with 2"
set -e
echo "ok   exit codes for missing file and bad option"

# Disassembler -> assembler round trip.
if command -v python3 >/dev/null 2>&1; then
    for src in "$ROOT/roms/bounce.asm" "$ROOT/tests/all_opcodes.asm"; do
        name=$(basename "$src" .asm)
        python3 "$ROOT/tools/c8asm.py" "$src" -o "$TMP/$name.ch8" >/dev/null
        "$DISASM" "$TMP/$name.ch8" >"$TMP/$name.dis.asm"
        python3 "$ROOT/tools/c8asm.py" "$TMP/$name.dis.asm" -o "$TMP/$name.again.ch8" >/dev/null
        cmp "$TMP/$name.ch8" "$TMP/$name.again.ch8" || fail "round trip of $name differs"
        echo "ok   disassemble + reassemble $name.asm is byte-identical"
    done
else
    echo "skip disassembler round trip (python3 not found)"
fi

echo "smoke test passed"

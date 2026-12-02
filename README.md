# chip8-emulator

[![CI](https://github.com/neubauerlukas207-cell/chip8-emulator/actions/workflows/ci.yml/badge.svg)](https://github.com/neubauerlukas207-cell/chip8-emulator/actions/workflows/ci.yml)

Emulátor virtuálního stroje **CHIP-8** v C11. Jádro je knihovna **bez jakéhokoli I/O**, nad ní stojí frontend v terminálu (ANSI) a volitelně okno v **SDL2**. K emulátoru patří **disassembler**, malý **assembler** v Pythonu a vlastní demo ROM. V repozitáři nejsou žádné ROMky třetích stran.

```
$ ./build/chip8 roms/bounce.ch8
+----------------------------------------------------------------+
|                                                                |
|          ▄▄▄▄▄▄   ▄▄▄▄▄▄                                       |
|         ██▀▀▀▀▀▀ ██    ██                                      |
|         ██       ▀█▄▄▄▄█▀                                      |
|         ██       ██    ██                                      |
|         ▀██████▀ ▀█▄▄▄▄█▀                                      |
|                                                                |
+----------------------------------------------------------------+
 roms/bounce.ch8  11 instr/frame  [BEEP]   Esc = quit
```

```
$ ./build/chip8-disasm roms/bounce.ch8
; roms/bounce.ch8 (94 bytes)
    CLS                  ; 200  00E0
    LD V0, 0x0A          ; 202  600A
    ...
L_20A:
    CALL L_23E           ; 20A  223E
    LD V4, 0x03          ; 20C  6403
    LD DT, V4            ; 20E  F415
L_210:
    LD V4, DT            ; 210  F407
    SE V4, 0x00          ; 212  3400
    JP L_210             ; 214  1210
```

## Architektura

```
            ┌───────────────────── libchip8 (bez I/O) ─────────────────────┐
 ROM bajty ─►  chip8_load ─► chip8_step ──► 35 instrukcí, quirks, časovače  │
            │                     ▲          framebuffer 64×32, klávesy     │
            │  chip8_disasm ──────┘ (sdílí dekódování opcode)               │
            └───────▲──────────────────────────▲───────────────────▲────────┘
                    │                          │                   │
          frontend/term_main.c        frontend/sdl_main.c   tools/disasm_main.c
          ANSI + termios, --headless  SDL2 okno + zvuk       chip8-disasm
```

| Část | Soubor | Co dělá |
|---|---|---|
| Jádro | `src/chip8.c`, `include/chip8.h` | registry, zásobník, paměť 4 KiB, všech 35 instrukcí, časovače, XOR kreslení spritů s detekcí kolize |
| Disassembler | `src/disasm.c` | opcode → text v syntaxi Cowgod; návěští přes callback |
| Terminál | `frontend/term_main.c` | dva pixely na znak (`▀ ▄ █`), 60 Hz smyčka, pípnutí `\a`; `--headless` pro testy |
| SDL2 | `frontend/sdl_main.c` | okno se zvětšením, skutečné stisky/puštění kláves, obdélníkový tón 440 Hz |
| Přepínače | `frontend/cli.c` | společné pro oba frontendy, načtení ROM ze souboru |
| Assembler | `tools/c8asm.py` | dvouprůchodový, návěští, `EQU`, `DB`/`DW`, výrazy `a + 1` |
| Demo ROM | `roms/bounce.asm` | logo „C8“ se odráží od okrajů a při nárazu pípne |

### Jak běží čas

CPU nemá pevnou frekvenci, frontend volá `chip8_run_frame(c, N)`: provede **N cyklů** (výchozí 11, tj. ~660 instrukcí/s) a pak jeden **tik 60 Hz**, který sníží delay a sound timer. Celý emulátor je deterministický – stejná ROM, semínko a počet cyklů dají vždy stejný framebuffer. Na tom stojí smoke test.

Čekací stavy nejsou chyba: `LD Vx, K` (FX0A) čeká na stisk **a puštění** klávesy jako původní COSMAC VIP, s quirkem `dispwait` čeká `DRW` na začátek snímku. `chip8_step` vrací `CHIP8_WAIT_KEY` / `CHIP8_WAIT_VBLANK` a frontend běží dál. Skutečné chyby (neplatný opcode, přetečení zásobníku, PC mimo paměť) vrátí chybový stav a PC zůstane na vadné instrukci.

### Quirks

Historické interprety se liší v detailech, na kterých záleží, jestli hra běží. Výchozí je **COSMAC VIP**, `--preset modern` odpovídá CHIP-48/SCHIP a každý quirk jde přepnout zvlášť:

| `--quirk` | VIP | modern | Chování |
|---|---|---|---|
| `shift` | on | off | `8XY6`/`8XYE` posouvají VY (on) nebo VX (off) |
| `loadstore` | on | off | `FX55`/`FX65` posunou I o X+1 |
| `jump` | off | on | `BNNN` skočí na NNN+V0 (off) nebo XNN+VX (on) |
| `vfreset` | on | off | `8XY1/2/3` vynulují VF |
| `clip` | on | on | sprity se u okraje ořežou (on) nebo zalomí (off) |
| `dispwait` | on | off | nejvýš jedno kreslení za snímek |

```bash
./build/chip8 --preset modern --quirk clip=off --speed 20 hra.ch8
```

## Spuštění

Potřeba je gcc nebo clang a make (nebo CMake). Terminálový frontend běží na Linuxu a macOS.

```bash
make                       # build/chip8 a build/chip8-disasm
./build/chip8 roms/bounce.ch8
make sdl && ./build/chip8-sdl --scale 12 roms/bounce.ch8     # potřebuje libsdl2-dev

./build/chip8 --headless --cycles 5000 --dump roms/bounce.ch8  # bez UI, vypíše obrazovku a hash
./build/chip8-disasm roms/bounce.ch8
python3 tools/c8asm.py roms/bounce.asm -o roms/bounce.ch8
```

Nebo přes CMake:

```bash
cmake -S . -B build-cmake -DCHIP8_SDL=ON && cmake --build build-cmake && ctest --test-dir build-cmake
```

Klávesnice COSMAC VIP je namapovaná na levou část QWERTY (`1234 / QWER / ASDF / ZXCV`), Esc ukončí program.

## Testy

**77 testů v C + 19 v Pythonu**, v CI na gcc 13 i clang 18 s `-Wall -Wextra -Werror` a pod **AddressSanitizerem a UBSan**:

- **Každá instrukce** má vlastní test včetně okrajů: přenos a výpůjčka ve `VF` (i když je cílem sám `VF`), rovnost u `SUB`/`SUBN`, kolize a ořez spritů, zalomení adresy `I` na konci paměti, přetečení a podtečení zásobníku, neplatné opcody.
- **Quirks** – každý zvlášť zapnutý i vypnutý, omezení kreslení na snímek.
- **Disassembler** – všech 35 tvarů instrukcí, neplatné opcody jako `DW`, návěští, bezpečné zkrácení do malého bufferu.
- **Assembler** (Python) – kódování všech instrukcí, návěští dopředu i dozadu, výrazy, chyby s číslem řádku, a že commitnutá `bounce.ch8` odpovídá zdrojáku.
- **Smoke test** (`tests/smoke.sh`) – headless běh demo ROM 5000 cyklů a kontrola **hashe framebufferu** (FNV-1a) pro oba presety; hodnoty jsem nezávisle spočítal i vlastní referenční implementací v Pythonu. Dál ověřuje chybové kódy a že **disassembler → assembler** vrátí bajt po bajtu stejnou ROM.
- **Mutační test** (`tests/mutation.py`) – do kopie jádra postupně zanese 21 typických chyb (`>=` místo `>`, zapomenutý `--sp`, špatný bit příznaku, vypnutý quirk…) a pro každou vyžaduje, aby testy selhaly. Hned při prvním běhu našel díru: chyběl test `SUBN` pro stejné hodnoty.

```bash
make test                  # jednotkové testy
make SANITIZE=1 test smoke # se sanitizery
python3 -m unittest discover -s tests
python3 tests/mutation.py
make format-check          # clang-format 18
```

## Omezení a další kroky

Emulátor implementuje původní CHIP-8, ne rozšíření SUPER-CHIP/XO-CHIP (128×64, scrollování, víc barev). Terminál neposílá události puštění klávesy, proto se klávesa v terminálovém frontendu po stisku drží asi 130 ms – pro hry, kde záleží na držení, je lepší SDL frontend. Dalšími kroky by byly SUPER-CHIP, ladicí režim s krokováním a breakpointy a WebAssembly build do prohlížeče.

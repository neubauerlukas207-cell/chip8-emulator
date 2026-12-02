; bounce.asm - demo ROM: logo "C8" se odráží od okrajů obrazovky
; a při každém nárazu pípne. Sestavení: python3 tools/c8asm.py roms/bounce.asm -o roms/bounce.ch8

LOGO_W  EQU 17                  ; dvě písmena po 8 px + 1 px mezera
LOGO_H  EQU 9
MAX_X   EQU 64 - LOGO_W
MAX_Y   EQU 32 - LOGO_H

start:
        CLS
        LD   V0, 10             ; x
        LD   V1, 4              ; y
        LD   V2, 1              ; dx: +1 nebo -1 (0xFF)
        LD   V3, 1              ; dy
loop:
        CALL draw_logo          ; nakreslit logo
        LD   V4, 3              ; počkat 3 snímky (20 Hz pohyb)
        LD   DT, V4
wait:   LD   V4, DT
        SE   V4, 0
        JP   wait
        CALL draw_logo          ; XOR podruhé = smazat
        ADD  V0, V2             ; posun
        ADD  V1, V3
        SNE  V0, 0              ; náraz vlevo/vpravo
        CALL flip_x
        SNE  V0, MAX_X
        CALL flip_x
        SNE  V1, 0              ; náraz nahoře/dole
        CALL flip_y
        SNE  V1, MAX_Y
        CALL flip_y
        JP   loop

flip_x: LD   V5, 0
        SUBN V2, V5             ; dx = 0 - dx
        JP   beep
flip_y: LD   V5, 0
        SUBN V3, V5             ; dy = 0 - dy
beep:   LD   V5, 4
        LD   ST, V5
        RET

draw_logo:
        LD   I, sprite_c
        DRW  V0, V1, LOGO_H
        LD   V6, V0
        ADD  V6, 9
        LD   I, sprite_8
        DRW  V6, V1, LOGO_H
        RET

sprite_c:
        DB 0b01111110
        DB 0b11111111
        DB 0b11000000
        DB 0b11000000
        DB 0b11000000
        DB 0b11000000
        DB 0b11000000
        DB 0b11111111
        DB 0b01111110
sprite_8:
        DB 0b01111110
        DB 0b11000011
        DB 0b11000011
        DB 0b11000011
        DB 0b01111110
        DB 0b11000011
        DB 0b11000011
        DB 0b11000011
        DB 0b01111110

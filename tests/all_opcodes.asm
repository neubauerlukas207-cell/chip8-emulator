; all_opcodes.asm - každá instrukce aspoň jednou + data, která nejsou kód.
; Slouží jen pro test disassembleru (smoke.sh), program se nespouští.
start:
        CLS
        RET
        SYS  0x123
        JP   start
        CALL sub
        SE   V1, 0x42
        SNE  V2, 0xFF
        SE   V3, V4
        LD   V5, 0
        ADD  V6, 1
        LD   V7, V8
        OR   V9, VA
        AND  VB, VC
        XOR  VD, VE
        ADD  VF, V0
        SUB  V1, V2
        SHR  V3, V4
        SUBN V5, V6
        SHL  V7, V8
        SNE  V9, VA
        LD   I, data
        JP   V0, 0x300
        RND  VB, 0x0F
        DRW  VC, VD, 15
        SKP  VE
        SKNP VF
sub:    LD   V0, DT
        LD   V1, K
        LD   DT, V2
        LD   ST, V3
        ADD  I, V4
        LD   F, V5
        LD   B, V6
        LD   [I], V7
        LD   V8, [I]
        JP   0x201              ; cíl uprostřed instrukce zůstane číslem
data:   DW   0x5121, 0xF0FF     ; neplatné opcody
        DB   0xAA, 0xBB, 0xCC   ; lichá délka na konci ROM

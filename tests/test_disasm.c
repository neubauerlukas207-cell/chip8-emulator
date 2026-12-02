/* test_disasm.c - převod opcode na text. */
#include "chip8.h"
#include "test.h"

#include <string.h>

static const char *dis(uint16_t op) {
    static char buf[64];
    chip8_disasm(op, buf, sizeof buf, NULL, NULL);
    return buf;
}

TEST(disasm_all_35_instructions) {
    static const struct {
        uint16_t op;
        const char *text;
    } cases[] = {
        {0x00E0, "CLS"},          {0x00EE, "RET"},          {0x0ABC, "SYS 0xABC"},
        {0x1234, "JP 0x234"},     {0x2468, "CALL 0x468"},   {0x3A0F, "SE VA, 0x0F"},
        {0x4BFF, "SNE VB, 0xFF"}, {0x51E0, "SE V1, VE"},    {0x6C12, "LD VC, 0x12"},
        {0x7D01, "ADD VD, 0x01"}, {0x8120, "LD V1, V2"},    {0x8121, "OR V1, V2"},
        {0x8122, "AND V1, V2"},   {0x8123, "XOR V1, V2"},   {0x8124, "ADD V1, V2"},
        {0x8125, "SUB V1, V2"},   {0x8126, "SHR V1, V2"},   {0x8127, "SUBN V1, V2"},
        {0x812E, "SHL V1, V2"},   {0x9AB0, "SNE VA, VB"},   {0xA2F0, "LD I, 0x2F0"},
        {0xB300, "JP V0, 0x300"}, {0xC7AA, "RND V7, 0xAA"}, {0xD12F, "DRW V1, V2, 15"},
        {0xE59E, "SKP V5"},       {0xE5A1, "SKNP V5"},      {0xF607, "LD V6, DT"},
        {0xF60A, "LD V6, K"},     {0xF615, "LD DT, V6"},    {0xF618, "LD ST, V6"},
        {0xF61E, "ADD I, V6"},    {0xF629, "LD F, V6"},     {0xF633, "LD B, V6"},
        {0xF655, "LD [I], V6"},   {0xF665, "LD V6, [I]"},
    };
    CHECK_EQ(sizeof cases / sizeof cases[0], 35);
    char buf[64];
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        CHECK(chip8_disasm(cases[k].op, buf, sizeof buf, NULL, NULL));
        CHECK_STR(buf, cases[k].text);
    }
}

TEST(disasm_invalid_opcodes_become_data) {
    static const uint16_t bad[] = {0x5121, 0x912F, 0x8008, 0x800F, 0xE000, 0xF0FF};
    char buf[64];
    for (size_t k = 0; k < sizeof bad / sizeof bad[0]; k++) {
        CHECK(!chip8_disasm(bad[k], buf, sizeof buf, NULL, NULL));
        CHECK_EQ(strncmp(buf, "DW 0x", 5), 0);
    }
    CHECK_STR(dis(0x5121), "DW 0x5121");
    CHECK_STR(dis(0xF0FF), "DW 0xF0FF");
}

static const char *test_labels(uint16_t addr, void *ctx) {
    (*(int *)ctx)++;
    return addr == 0x20A ? "loop" : NULL;
}

TEST(disasm_uses_labels_for_addresses) {
    int calls = 0;
    char buf[64];
    chip8_disasm(0x120A, buf, sizeof buf, test_labels, &calls);
    CHECK_STR(buf, "JP loop");
    chip8_disasm(0x220A, buf, sizeof buf, test_labels, &calls);
    CHECK_STR(buf, "CALL loop");
    chip8_disasm(0xA20A, buf, sizeof buf, test_labels, &calls);
    CHECK_STR(buf, "LD I, loop");
    chip8_disasm(0x120C, buf, sizeof buf, test_labels, &calls);
    CHECK_STR(buf, "JP 0x20C");
    CHECK_EQ(calls, 4);
    chip8_disasm(0x600A, buf, sizeof buf, test_labels, &calls); /* bajt není adresa */
    CHECK_EQ(calls, 4);
}

TEST(branch_targets) {
    uint16_t t = 0;
    CHECK(chip8_branch_target(0x1234, &t));
    CHECK_EQ(t, 0x234);
    CHECK(chip8_branch_target(0x2FFF, &t));
    CHECK_EQ(t, 0xFFF);
    CHECK(chip8_branch_target(0xA300, &t));
    CHECK_EQ(t, 0x300);
    CHECK(!chip8_branch_target(0xB300, &t)); /* cíl závisí na registru */
    CHECK(!chip8_branch_target(0x00EE, &t));
    CHECK(!chip8_branch_target(0x6012, &t));
}

TEST(disasm_truncates_safely) {
    char buf[8];
    memset(buf, 'x', sizeof buf);
    chip8_disasm(0xF655, buf, 6, NULL, NULL); /* "LD [I], V6" se nevejde */
    CHECK_STR(buf, "LD [I");
    CHECK_EQ(buf[7], 'x'); /* nic se nezapsalo za hranici */
}

void suite_disasm(void);
void suite_disasm(void) {
    RUN(disasm_all_35_instructions);
    RUN(disasm_invalid_opcodes_become_data);
    RUN(disasm_uses_labels_for_addresses);
    RUN(branch_targets);
    RUN(disasm_truncates_safely);
}

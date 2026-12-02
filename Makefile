# Makefile - build pro Linux/macOS (gcc nebo clang).
#
#   make                 terminálový frontend + disassembler
#   make test            jednotkové testy
#   make smoke           headless běh demo ROM a kontrola hashe
#   make sdl             SDL2 frontend (potřebuje libsdl2-dev)
#   make SANITIZE=1 ...  AddressSanitizer + UBSan
#   make WERROR=1 ...    varování jako chyby

CC      ?= cc
PYTHON  ?= python3
BUILD   ?= build
CFLAGS  ?= -O2 -g

WARN := -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes
ifeq ($(WERROR),1)
WARN += -Werror
endif
ifeq ($(SANITIZE),1)
SAN := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
endif

ALL_CFLAGS = $(WARN) $(CFLAGS) $(SAN) -Iinclude -Ifrontend -MMD -MP
ALL_LDFLAGS = $(LDFLAGS) $(SAN)

SDL_CFLAGS = $(shell pkg-config --cflags sdl2 | sed 's/-I/-isystem /g')
SDL_LIBS = $(shell pkg-config --libs sdl2)

LIB_OBJ  := $(BUILD)/src/chip8.o $(BUILD)/src/disasm.o
CLI_OBJ  := $(BUILD)/frontend/cli.o
TEST_OBJ := $(patsubst %.c,$(BUILD)/%.o,$(wildcard tests/*.c))

.PHONY: all sdl test smoke format format-check clean

all: $(BUILD)/chip8 $(BUILD)/chip8-disasm

$(BUILD)/libchip8.a: $(LIB_OBJ)
	$(AR) rcs $@ $^

$(BUILD)/chip8: $(BUILD)/frontend/term_main.o $(CLI_OBJ) $(BUILD)/libchip8.a
	$(CC) $(ALL_LDFLAGS) -o $@ $^

$(BUILD)/chip8-disasm: $(BUILD)/tools/disasm_main.o $(BUILD)/libchip8.a
	$(CC) $(ALL_LDFLAGS) -o $@ $^

sdl: $(BUILD)/chip8-sdl

$(BUILD)/frontend/sdl_main.o: frontend/sdl_main.c
	@mkdir -p $(@D)
	$(CC) $(ALL_CFLAGS) $(SDL_CFLAGS) -c -o $@ $<

$(BUILD)/chip8-sdl: $(BUILD)/frontend/sdl_main.o $(CLI_OBJ) $(BUILD)/libchip8.a
	$(CC) $(ALL_LDFLAGS) -o $@ $^ $(SDL_LIBS)

$(BUILD)/test_runner: $(TEST_OBJ) $(BUILD)/libchip8.a
	$(CC) $(ALL_LDFLAGS) -o $@ $^

test: $(BUILD)/test_runner
	./$(BUILD)/test_runner

smoke: all
	sh tests/smoke.sh $(BUILD)/chip8 $(BUILD)/chip8-disasm

$(BUILD)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(ALL_CFLAGS) -c -o $@ $<

FORMAT_FILES := $(wildcard include/*.h src/*.c frontend/*.[ch] tools/*.c tests/*.[ch])

format:
	clang-format -i $(FORMAT_FILES)

format-check:
	clang-format --dry-run --Werror $(FORMAT_FILES)

clean:
	rm -rf $(BUILD)

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)

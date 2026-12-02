cmake_minimum_required(VERSION 3.16)
project(chip8 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(CHIP8_SDL "Build the SDL2 frontend" OFF)
option(CHIP8_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
option(CHIP8_WERROR "Treat warnings as errors" OFF)

add_compile_options(-Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes)
if(CHIP8_WERROR)
  add_compile_options(-Werror)
endif()
if(CHIP8_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# Jádro bez I/O
add_library(chip8core STATIC src/chip8.c src/disasm.c)
target_include_directories(chip8core PUBLIC include)

add_library(chip8cli STATIC frontend/cli.c)
target_include_directories(chip8cli PUBLIC frontend)
target_link_libraries(chip8cli PUBLIC chip8core)

add_executable(chip8 frontend/term_main.c)
target_link_libraries(chip8 PRIVATE chip8cli)

add_executable(chip8-disasm tools/disasm_main.c)
target_link_libraries(chip8-disasm PRIVATE chip8core)

if(CHIP8_SDL)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
  add_executable(chip8-sdl frontend/sdl_main.c)
  target_link_libraries(chip8-sdl PRIVATE chip8cli PkgConfig::SDL2)
endif()

enable_testing()
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.c)
add_executable(test_runner ${TEST_SOURCES})
target_link_libraries(test_runner PRIVATE chip8core)
add_test(NAME unit COMMAND test_runner)
add_test(NAME smoke
         COMMAND sh ${CMAKE_SOURCE_DIR}/tests/smoke.sh $<TARGET_FILE:chip8> $<TARGET_FILE:chip8-disasm>)

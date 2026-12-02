/*
 * sdl_main.c - grafický frontend přes SDL2 (volitelný, build s SDL=1
 * nebo -DCHIP8_SDL=ON). Okno, skutečné stisky/puštění kláves a pípání
 * obdélníkovým signálem, dokud běží zvukový časovač.
 */
#include "chip8.h"
#include "cli.h"

#include <SDL.h>
#include <stdio.h>

#define AUDIO_RATE 44100
#define BEEP_HZ    440

static const uint32_t COLOR_ON = 0xFFE8E6D9u;
static const uint32_t COLOR_OFF = 0xFF1B1F24u;

static SDL_atomic_t beeping;

static void audio_callback(void *userdata, Uint8 *stream, int len) {
    static unsigned phase = 0;
    (void)userdata;
    Sint16 *samples = (Sint16 *)stream;
    const int count = len / (int)sizeof(Sint16);
    const bool on = SDL_AtomicGet(&beeping) != 0;
    for (int k = 0; k < count; k++) {
        const unsigned period = AUDIO_RATE / BEEP_HZ;
        samples[k] = on ? (Sint16)((phase % period) < period / 2 ? 3000 : -3000) : 0;
        phase++;
    }
}

static SDL_AudioDeviceID open_audio(void) {
    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = AUDIO_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    want.callback = audio_callback;
    const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (dev != 0) {
        SDL_PauseAudioDevice(dev, 0);
    } else {
        fprintf(stderr, "warning: no audio: %s\n", SDL_GetError());
    }
    return dev;
}

static int key_from_event(const SDL_Event *e) {
    const SDL_Keycode sym = e->key.keysym.sym;
    return sym >= 0 && sym < 256 ? cli_map_key((int)sym) : -1;
}

int main(int argc, char **argv) {
    cli_options_t opt;
    const int rc = cli_parse(argc, argv, &opt);
    if (rc != 0) {
        return rc == 1 ? 0 : 2;
    }
    static chip8_t machine;
    if (!cli_load_machine(&opt, &machine)) {
        return 1;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "error: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *win =
        SDL_CreateWindow("CHIP-8", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                         CHIP8_WIDTH * (int)opt.scale, CHIP8_HEIGHT * (int)opt.scale, 0);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, 0) : NULL;
    SDL_Texture *tex =
        ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                CHIP8_WIDTH, CHIP8_HEIGHT)
            : NULL;
    if (!tex) {
        fprintf(stderr, "error: SDL: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    const SDL_AudioDeviceID audio = open_audio();

    int exit_code = 0;
    bool running = true;
    const Uint64 freq = SDL_GetPerformanceFrequency();
    Uint64 next = SDL_GetPerformanceCounter();
    machine.fb_dirty = true;

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                running = false;
            } else if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
                if (e.key.keysym.sym == SDLK_ESCAPE) {
                    running = false;
                    continue;
                }
                const int key = key_from_event(&e);
                if (key >= 0 && !e.key.repeat) {
                    chip8_set_key(&machine, (unsigned)key, e.type == SDL_KEYDOWN);
                }
            }
        }

        const chip8_status_t st = chip8_run_frame(&machine, opt.cycles_per_frame);
        if (chip8_is_error(st)) {
            fprintf(stderr, "error at 0x%03X: %s\n", (unsigned)machine.pc, chip8_status_str(st));
            exit_code = 1;
            break;
        }
        SDL_AtomicSet(&beeping, machine.sound_timer > 0);

        if (machine.fb_dirty) {
            uint32_t pixels[CHIP8_WIDTH * CHIP8_HEIGHT];
            for (size_t k = 0; k < sizeof pixels / sizeof pixels[0]; k++) {
                pixels[k] = machine.fb[k] ? COLOR_ON : COLOR_OFF;
            }
            SDL_UpdateTexture(tex, NULL, pixels, CHIP8_WIDTH * (int)sizeof(uint32_t));
            machine.fb_dirty = false;
        }
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);

        /* 60 Hz nezávisle na obnovovací frekvenci monitoru */
        next += freq / 60;
        const Uint64 now = SDL_GetPerformanceCounter();
        if (next > now) {
            SDL_Delay((Uint32)((next - now) * 1000 / freq));
        } else if (now - next > freq / 4) {
            next = now;
        }
    }

    if (audio != 0) {
        SDL_CloseAudioDevice(audio);
    }
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return exit_code;
}

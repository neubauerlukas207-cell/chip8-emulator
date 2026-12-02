/*
 * term_main.c - frontend v terminálu (ANSI escape sekvence, POSIX termios).
 *
 * Dva pixely nad sebou se kreslí jedním znakem (▀ ▄ █), takže displej
 * 64×32 zabere 64×16 znaků. Terminál neposílá události puštění klávesy,
 * proto se klávesa po stisku drží několik snímků a pak se sama pustí.
 *
 * S --headless běží bez terminálu: provede zadaný počet cyklů a vypíše
 * hash framebufferu (používá to smoke test v CI).
 */
#define _POSIX_C_SOURCE 200809L

#include "chip8.h"
#include "cli.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define KEY_HOLD_FRAMES 8 /* jak dlouho držet klávesu po stisku (~130 ms) */

static void dump_framebuffer(const chip8_t *c) {
    for (unsigned y = 0; y < CHIP8_HEIGHT; y++) {
        char line[CHIP8_WIDTH + 1];
        for (unsigned x = 0; x < CHIP8_WIDTH; x++) {
            line[x] = chip8_pixel(c, x, y) ? '#' : '.';
        }
        line[CHIP8_WIDTH] = '\0';
        puts(line);
    }
}

static int run_headless(chip8_t *c, const cli_options_t *opt) {
    for (unsigned long long n = 0; n < opt->max_cycles; n++) {
        const chip8_status_t st = chip8_step(c);
        if (chip8_is_error(st)) {
            fprintf(stderr, "error at 0x%03X after %llu cycles: %s\n", (unsigned)c->pc, n,
                    chip8_status_str(st));
            return 1;
        }
        if ((n + 1) % opt->cycles_per_frame == 0) {
            chip8_tick_timers(c);
        }
    }
    if (opt->dump) {
        dump_framebuffer(c);
    }
    printf("cycles: %llu\n", (unsigned long long)c->cycles);
    printf("framebuffer hash: %016llx\n", (unsigned long long)chip8_fb_hash(c));
    return 0;
}

/* ---- interaktivní režim ------------------------------------------------ */

static struct termios saved_termios;
static bool termios_saved = false;
static volatile sig_atomic_t quit_requested = 0;

static void restore_terminal(void) {
    if (termios_saved) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_termios);
        termios_saved = false;
    }
    fputs("\x1b[0m\x1b[?25h\x1b[?1049l", stdout); /* barvy, kurzor, hlavní obrazovka */
    fflush(stdout);
}

static void on_signal(int sig) {
    (void)sig;
    quit_requested = 1;
}

static bool setup_terminal(void) {
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        fprintf(stderr, "error: interactive mode needs a terminal (use --headless)\n");
        return false;
    }
    if (tcgetattr(STDIN_FILENO, &saved_termios) != 0) {
        perror("tcgetattr");
        return false;
    }
    termios_saved = true;
    atexit(restore_terminal);

    struct termios raw = saved_termios;
    raw.c_lflag &= (tcflag_t) ~(ICANON | ECHO);
    raw.c_cc[VMIN] = 0; /* read() se nikdy nezablokuje */
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) {
        perror("tcsetattr");
        return false;
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    fputs("\x1b[?1049h\x1b[?25l\x1b[2J", stdout); /* alternativní obrazovka, skrýt kurzor */
    return true;
}

/* Přečte čekající vstup. Vrací false, pokud uživatel chce skončit (Esc). */
static bool poll_input(chip8_t *c, int hold[CHIP8_NUM_KEYS]) {
    unsigned char buf[64];
    ssize_t got;
    while ((got = read(STDIN_FILENO, buf, sizeof buf)) > 0) {
        for (ssize_t k = 0; k < got; k++) {
            if (buf[k] == 0x1b) {
                if (k + 1 < got && buf[k + 1] == '[') {
                    /* šipky apod. - přeskočit celou sekvenci */
                    k += 2;
                    while (k < got && (buf[k] < 0x40 || buf[k] > 0x7e)) {
                        k++;
                    }
                    continue;
                }
                return false;
            }
            const int key = cli_map_key(buf[k]);
            if (key >= 0) {
                if (hold[key] == 0) {
                    chip8_set_key(c, (unsigned)key, true);
                }
                hold[key] = KEY_HOLD_FRAMES;
            }
        }
    }
    return true;
}

static void release_expired_keys(chip8_t *c, int hold[CHIP8_NUM_KEYS]) {
    for (unsigned k = 0; k < CHIP8_NUM_KEYS; k++) {
        if (hold[k] > 0 && --hold[k] == 0) {
            chip8_set_key(c, k, false);
        }
    }
}

static void render(const chip8_t *c, const cli_options_t *opt) {
    /* 16 řádků × 64 znaků × max. 3 bajty UTF-8 + rámeček a stavový řádek */
    static char out[16 * (CHIP8_WIDTH * 3 + 32) + 512];
    size_t pos = 0;
    pos += (size_t)snprintf(out + pos, sizeof out - pos, "\x1b[H\x1b[0m+");
    for (unsigned x = 0; x < CHIP8_WIDTH; x++) {
        out[pos++] = '-';
    }
    pos += (size_t)snprintf(out + pos, sizeof out - pos, "+\r\n");

    for (unsigned y = 0; y < CHIP8_HEIGHT; y += 2) {
        out[pos++] = '|';
        for (unsigned x = 0; x < CHIP8_WIDTH; x++) {
            const bool top = chip8_pixel(c, x, y);
            const bool bottom = chip8_pixel(c, x, y + 1);
            const char *glyph = top && bottom ? "█" : top ? "▀" : bottom ? "▄" : " ";
            const size_t len = strlen(glyph);
            memcpy(out + pos, glyph, len);
            pos += len;
        }
        out[pos++] = '|';
        out[pos++] = '\r';
        out[pos++] = '\n';
    }

    out[pos++] = '+';
    for (unsigned x = 0; x < CHIP8_WIDTH; x++) {
        out[pos++] = '-';
    }
    pos += (size_t)snprintf(out + pos, sizeof out - pos,
                            "+\r\n %s  %u instr/frame  %s   Esc = quit\x1b[K", opt->rom_path,
                            opt->cycles_per_frame, c->sound_timer > 0 ? "[BEEP]" : "      ");
    if (fwrite(out, 1, pos, stdout) == pos) {
        fflush(stdout);
    }
}

static double now_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void sleep_seconds(double s) {
    if (s <= 0) {
        return;
    }
    struct timespec ts;
    ts.tv_sec = (time_t)s;
    ts.tv_nsec = (long)((s - (double)ts.tv_sec) * 1e9);
    nanosleep(&ts, NULL);
}

static int run_interactive(chip8_t *c, const cli_options_t *opt) {
    if (!setup_terminal()) {
        return 1;
    }
    int hold[CHIP8_NUM_KEYS] = {0};
    const double frame = 1.0 / 60.0;
    double next = now_seconds();
    bool beeping = false;
    c->fb_dirty = true;

    while (!quit_requested) {
        if (!poll_input(c, hold)) {
            break;
        }
        const chip8_status_t st = chip8_run_frame(c, opt->cycles_per_frame);
        if (chip8_is_error(st)) {
            restore_terminal();
            fprintf(stderr, "error at 0x%03X: %s\n", (unsigned)c->pc, chip8_status_str(st));
            return 1;
        }
        release_expired_keys(c, hold);

        if (c->sound_timer > 0 && !beeping) {
            fputc('\a', stdout);
        }
        beeping = c->sound_timer > 0;
        if (c->fb_dirty) {
            render(c, opt);
            c->fb_dirty = false;
        }

        next += frame;
        const double now = now_seconds();
        if (next < now - 0.25) {
            next = now; /* po dlouhém zdržení nedoháníme ztracené snímky */
        }
        sleep_seconds(next - now);
    }
    return 0;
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
    return opt.headless ? run_headless(&machine, &opt) : run_interactive(&machine, &opt);
}

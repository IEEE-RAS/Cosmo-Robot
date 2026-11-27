#define _POSIX_C_SOURCE 200809L
// Via comando
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <poll.h>
#include <signal.h>
#include <errno.h>

#include "eyes.h"
#include "ssd1306.h"

#define LIMITE_X 15
#define LIMITE_Y 10
#define REACAO_MS 4500u

typedef enum {
    IDLE,
    BLINK_CLOSING,
    BLINK_OPENING,
    MOVING
} animation_t;

static animation_t animation = IDLE;
static emocao_t emotion = NORMAL;

static int pos_x = POS_X_BASE;
static int pos_y = POS_Y_BASE;
static int eye_height = OLHO_ALTURA;

static int start_x, start_y;
static int goal_x, goal_y;
static int move_step;

static uint64_t next_action;
static uint64_t next_frame;
static uint64_t reaction_until;

static bool reaction_active;
static bool input_active = true;

static volatile sig_atomic_t running = 1;

/* Temporizacao */

static uint64_t now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);

    return (uint64_t)ts.tv_sec * 1000u
         + (uint64_t)ts.tv_nsec / 1000000u;
}

void olhos_atraso_ms(unsigned ms)
{
    struct timespec ts = {
        .tv_sec = ms / 1000u,
        .tv_nsec = (long)(ms % 1000u) * 1000000L
    };

    while (nanosleep(&ts, &ts) == -1 &&
           errno == EINTR && running) {
    }
}

/* Renderizacao */

static void draw(void)
{
    desenhar_olhos(
        pos_x,
        pos_y,
        eye_height,
        emotion
    );
}

static void reset_pose(void)
{
    pos_x = POS_X_BASE;
    pos_y = POS_Y_BASE;
    eye_height = OLHO_ALTURA;
    animation = IDLE;
}


static void start_blink(uint64_t now)
{
    animation = BLINK_CLOSING;
    next_frame = now;
}

static void start_move(uint64_t now, int x, int y)
{
    start_x = pos_x;
    start_y = pos_y;

    goal_x = x;
    goal_y = y;

    move_step = 0;
    animation = MOVING;
    next_frame = now;
}

static void animate(uint64_t now)
{
    if (animation == IDLE) {
        if (now >= next_action)
            start_blink(now);

        return;
    }

    if (now < next_frame)
        return;

    switch (animation) {

        case BLINK_CLOSING:

            eye_height -= PISCAR_PASSO;

            if (eye_height <= PISCAR_MIN) {
                eye_height = PISCAR_MIN;
                animation = BLINK_OPENING;
            }

            draw();
            next_frame = now_ms() + 18u;
            break;

        case BLINK_OPENING:

            eye_height += PISCAR_PASSO;

            if (eye_height >= OLHO_ALTURA) {
                eye_height = OLHO_ALTURA;
                animation = IDLE;

                if (rand() % 3 == 0) {

                    int x = POS_X_BASE +
                        rand() % (2 * LIMITE_X) - LIMITE_X;

                    int y = POS_Y_BASE +
                        rand() % (2 * LIMITE_Y) - LIMITE_Y;

                    start_move(now_ms(), x, y);

                } else {
                    next_action = now_ms() +
                        1000u + (unsigned)(rand() % 2000);
                }
            }

            draw();
            next_frame = now_ms() + 18u;
            break;

        case MOVING:

            ++move_step;

            pos_x = start_x +
                (goal_x - start_x) * move_step / 12;

            pos_y = start_y +
                (goal_y - start_y) * move_step / 12;

            draw();

            if (move_step >= 12) {
                animation = IDLE;
                next_action = now_ms() + 900u;
            } else {
                next_frame = now_ms() + 22u;
            }

            break;

        case IDLE:
            break;
    }
}

/* Emocoes */

static void apply_emotion(emocao_t state, uint64_t now)
{
    emotion = state;

    reaction_active = true;
    reaction_until = now + REACAO_MS;

    reset_pose();

    next_action = now + 1500u;

    draw();
}

/* Comandos */

static void process_command(const char *cmd)
{
    static const struct {
        const char *name;
        emocao_t state;
    } table[] = {
        {"E:NORMAL", NORMAL},
        {"E:FELIZ", FELIZ},
        {"E:BRAVO", BRAVO},
        {"E:TRISTE", TRISTE},
        {"E:SURPRESO", SURPRESO},
        {"E:CONFUSO", CONFUSO},
        {"E:SONOLENTO", SONOLENTO},
        {"E:ANIMADO", ANIMADO},
        {"E:APAIXONADO", APAIXONADO},
        {"E:CURIOSO", CURIOSO},
        {"E:ASSUSTADO", ASSUSTADO},
        {"E:ATENTO", ATENTO}
    };

    uint64_t now = now_ms();

    for (size_t i = 0;
         i < sizeof(table) / sizeof(table[0]);
         ++i) {

        if (strcmp(cmd, table[i].name) == 0) {

            apply_emotion(table[i].state, now);
            return;
        }
    }

    if (strcmp(cmd, "A:PISCAR") == 0) {

        eye_height = OLHO_ALTURA;
        start_blink(now);

    } else if (strcmp(cmd, "A:ESQUERDA") == 0) {

        start_move(
            now,
            POS_X_BASE - LIMITE_X,
            POS_Y_BASE
        );

    } else if (strcmp(cmd, "A:DIREITA") == 0) {

        start_move(
            now,
            POS_X_BASE + LIMITE_X,
            POS_Y_BASE
        );

    } else if (strcmp(cmd, "A:CENTRO") == 0) {

        start_move(now, POS_X_BASE, POS_Y_BASE);

    } else {
        fprintf(stderr, "Comando desconhecido: %s\n", cmd);
        return;
    }

    reaction_active = true;
    reaction_until = now + 1200u;
}


static void receive_commands(void)
{
    static char line[40];
    static size_t size = 0;
    static bool overflow = false;

    if (!input_active)
        return;
/* Entrada nao bloqueante 
    A animação vai continuar funcionando enquanto espera o comando
*/
    struct pollfd input = {
        .fd = STDIN_FILENO,
        .events = POLLIN
    };

    int ready = poll(&input, 1, 0);

    if (ready <= 0)
        return;

    if (!(input.revents & (POLLIN | POLLHUP)))
        return;

    char data[64];

    ssize_t count = read(
        STDIN_FILENO,
        data,
        sizeof(data)
    );

    if (count == 0) {
        input_active = false;
        return;
    }

    if (count < 0)
        return;

    for (ssize_t i = 0; i < count; ++i) {

        char ch = data[i];

        if (ch == '\r')
            continue;

        if (ch == '\n') {

            line[size] = '\0';

            if (size > 0 && !overflow)
                process_command(line);

            size = 0;
            overflow = false;

        } else if (!overflow) {

            if (size < sizeof(line) - 1)
                line[size++] = ch;
            else
                overflow = true;
        }
    }
}

/* Encerramento */

static void handle_signal(int sig)
{
    (void)sig;
    running = 0;
}

/* Aplicacao */

int main(void)
{
    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    srand(42);

    if (!ssd1306_init()) {
        fprintf(stderr, "Falha ao inicializar SSD1306\n");
        return EXIT_FAILURE;
    }

    printf("Cosmo Linux inicializado.\n");
    printf("Digite E:FELIZ ou A:PISCAR, por exemplo.\n");

    draw();

    next_action = now_ms() + 1400u;

    while (running) {

        receive_commands();

        uint64_t now = now_ms();

        if (reaction_active && now >= reaction_until) {

            reaction_active = false;
            emotion = NORMAL;

            reset_pose();
            next_action = now + 1000u;

            draw();
        }

        animate(now_ms());

        olhos_atraso_ms(5);
    }

    ssd1306_limpar();
    ssd1306_atualizar();
    ssd1306_close();

    printf("\nCosmo encerrado.\n");

    return EXIT_SUCCESS;
}
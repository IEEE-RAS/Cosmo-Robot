/*
 * Driver SSD1306 - Cosmo Robot
 * Plataforma: Raspberry Pi Zero W
 * Interface: Linux I2C userspace
 *
 * Baseado nas implementacoes anteriores
 * Linux e RP2040 do Cosmo.
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/i2c-dev.h>
#include <time.h>
#include <errno.h>

#include "ssd1306.h"

#ifndef OLED_I2C
#define OLED_I2C "/dev/i2c-1"
#endif

#define LOTE_BYTES 128

static int oled_fd = -1;

static uint8_t buffer[
    SSD1306_WIDTH * SSD1306_HEIGHT / 8
];

/* Comunicacao I2C */

static bool transmitir(const uint8_t *dados,
                       size_t tamanho,
                       const char *etapa)
{
    if (oled_fd < 0) {
        fprintf(stderr,
                "SSD1306: barramento fechado\n");
        return false;
    }

    ssize_t enviados = write(
        oled_fd,
        dados,
        tamanho
    );

    if (enviados < 0) {
        int erro = errno;

        fprintf(stderr,
                "SSD1306: falha em %s: %s "
                "(errno=%d)\n",
                etapa,
                strerror(erro),
                erro);

        return false;
    }

    if ((size_t)enviados != tamanho) {
        fprintf(stderr,
                "SSD1306: transferencia incompleta "
                "em %s (%zd/%zu bytes)\n",
                etapa,
                enviados,
                tamanho);

        return false;
    }

    return true;
}

/* Sequencia de inicializacao */

static const uint8_t init_seq[] = {
    0x00,       // Controle: comandos

    0xAE,       // Display OFF
    0xD5, 0x80, // Clock
    0xA8, 0x3F, // Multiplex ratio
    0xD3, 0x00, // Display offset
    0x40,       // Start line
    0x8D, 0x14, // Charge pump
    0x20, 0x00, // Horizontal addressing
    0xA1,       // Segment remap
    0xC8,       // COM scan direction
    0xDA, 0x12, // COM pins configuration
    0x81, 0x7F, // Contrast
    0xD9, 0xF1, // Pre-charge period
    0xDB, 0x40, // VCOMH
    0xA4,       // Resume RAM display
    0xA6,       // Normal display
    0xAF        // Display ON
};

/* Liberacao de recursos */

void ssd1306_close(void)
{
    if (oled_fd >= 0) {

        if (close(oled_fd) < 0)
            perror("SSD1306: close");

        oled_fd = -1;
    }
}

/* Inicializacao */

bool ssd1306_init(void)
{
    if (oled_fd >= 0)
        return true;

    printf("SSD1306: abrindo %s\n", OLED_I2C);

    oled_fd = open(OLED_I2C, O_RDWR);

    if (oled_fd < 0) {
        perror("SSD1306: open");
        return false;
    }

    if (ioctl(oled_fd,
              I2C_SLAVE,
              SSD1306_ADDR) < 0) {

        perror("SSD1306: ioctl");

        ssd1306_close();

        return false;
    }

    printf("SSD1306: endereco 0x%02X\n",
           (unsigned)SSD1306_ADDR);

    struct timespec atraso = {
        .tv_sec = 0,
        .tv_nsec = 100000000L
    };

    while (nanosleep(&atraso, &atraso) < 0) {

        if (errno != EINTR) {
            perror("SSD1306: nanosleep");

            ssd1306_close();

            return false;
        }
    }

    if (!transmitir(init_seq,
                    sizeof(init_seq),
                    "sequencia de inicializacao")) {

        ssd1306_close();

        return false;
    }

    ssd1306_limpar();

    if (!ssd1306_atualizar()) {

        ssd1306_close();

        return false;
    }

    printf("SSD1306: inicializado com sucesso\n");

    return true;
}

/* Framebuffer */

void ssd1306_limpar(void)
{
    memset(buffer, 0, sizeof(buffer));
}

void ssd1306_pixel(int x, int y, bool cor)
{
    if (x < 0 || x >= SSD1306_WIDTH ||
        y < 0 || y >= SSD1306_HEIGHT)
        return;

    int idx = x + (y / 8) * SSD1306_WIDTH;

    uint8_t mascara = (uint8_t)(1u << (y % 8));

    if (cor)
        buffer[idx] |= mascara;
    else
        buffer[idx] &= (uint8_t)~mascara;
}

/* Geometria */

void ssd1306_retangulo_preenchido(
    int x,
    int y,
    int largura,
    int altura,
    bool cor)
{
    for (int py = y; py < y + altura; ++py)
        for (int px = x; px < x + largura; ++px)
            ssd1306_pixel(px, py, cor);
}

static int aresta(int ax, int ay,
                  int bx, int by,
                  int px, int py)
{
    return (bx - ax) * (py - ay)
         - (by - ay) * (px - ax);
}

void ssd1306_triangulo_preenchido(
    int x0, int y0,
    int x1, int y1,
    int x2, int y2,
    bool cor)
{
    int min_x = x0, max_x = x0;
    int min_y = y0, max_y = y0;

    if (x1 < min_x) min_x = x1;
    if (x1 > max_x) max_x = x1;
    if (x2 < min_x) min_x = x2;
    if (x2 > max_x) max_x = x2;

    if (y1 < min_y) min_y = y1;
    if (y1 > max_y) max_y = y1;
    if (y2 < min_y) min_y = y2;
    if (y2 > max_y) max_y = y2;

    for (int py = min_y; py <= max_y; ++py) {

        for (int px = min_x; px <= max_x; ++px) {

            int e0 = aresta(x0, y0, x1, y1, px, py);
            int e1 = aresta(x1, y1, x2, y2, px, py);
            int e2 = aresta(x2, y2, x0, y0, px, py);

            bool neg = (e0 < 0) ||
                       (e1 < 0) ||
                       (e2 < 0);

            bool pos = (e0 > 0) ||
                       (e1 > 0) ||
                       (e2 > 0);

            if (!(neg && pos))
                ssd1306_pixel(px, py, cor);
        }
    }
}

/* Atualizacao do display */

bool ssd1306_atualizar(void)
{
    const uint8_t endereco[] = {
        0x00,
        0x21, 0, SSD1306_WIDTH - 1,
        0x22, 0, SSD1306_HEIGHT / 8 - 1
    };

    if (!transmitir(endereco,
                    sizeof(endereco),
                    "enderecamento da GDDRAM"))
        return false;

    uint8_t pacote[LOTE_BYTES + 1];

    pacote[0] = 0x40;

    for (size_t i = 0;
         i < sizeof(buffer);
         i += LOTE_BYTES) {

        size_t restante = sizeof(buffer) - i;

        size_t lote = restante < LOTE_BYTES
                    ? restante
                    : LOTE_BYTES;

        memcpy(&pacote[1], &buffer[i], lote);

        if (!transmitir(pacote,
                        lote + 1,
                        "envio do framebuffer")) {

            fprintf(stderr,
                    "SSD1306: falha no offset %zu\n",
                    i);

            return false;
        }
    }

    return true;
}
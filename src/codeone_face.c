
#include <zephyr/devicetree.h>

#if DT_HAS_CHOSEN(zephyr_display)

#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/kernel.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "codeone_logo.h"

#define OLED_WIDTH 128
#define OLED_HEIGHT 64
#define OLED_BUFFER_SIZE (OLED_WIDTH * OLED_HEIGHT / 8)

static uint8_t oled_buffer[OLED_BUFFER_SIZE];

static const struct device *const oled =
    DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

static uint32_t random_state = 0xA53192E7;

static uint32_t christmas_random(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state;
}

static void pixel(int x, int y, bool on)
{
    if (x < 0 || x >= OLED_WIDTH ||
        y < 0 || y >= OLED_HEIGHT) {
        return;
    }

    uint16_t index = x + (y / 8) * OLED_WIDTH;
    uint8_t mask = 1U << (y % 8);

    if (on) {
        oled_buffer[index] |= mask;
    } else {
        oled_buffer[index] &= ~mask;
    }
}

static void line(int x0, int y0, int x1, int y1)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;

    while (true) {
        pixel(x0, y0, true);

        if (x0 == x1 && y0 == y1) {
            break;
        }

        int e2 = 2 * err;

        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }

        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static void fill_rect(int x, int y, int w, int h)
{
    for (int yy = y; yy < y + h; yy++) {
        for (int xx = x; xx < x + w; xx++) {
            pixel(xx, yy, true);
        }
    }
}

static void ellipse(int cx, int cy, int rx, int ry)
{
    for (int y = -ry; y <= ry; y++) {
        for (int x = -rx; x <= rx; x++) {
            if ((x * x * ry * ry) +
                (y * y * rx * rx) <=
                (rx * rx * ry * ry)) {
                pixel(cx + x, cy + y, true);
            }
        }
    }
}

static void display_frame(void)
{
    struct display_buffer_descriptor desc = {
        .width = OLED_WIDTH,
        .height = OLED_HEIGHT,
        .pitch = OLED_WIDTH,
        .buf_size = sizeof(oled_buffer),
    };

    display_write(oled, 0, 0, &desc, oled_buffer);
}

static void clear_screen(void)
{
    memset(oled_buffer, 0, sizeof(oled_buffer));
}

/* Original CodeOne startup logo */
static void draw_logo(void)
{
    clear_screen();

    size_t out = 0;

    for (size_t i = 0;
         i + 1 < CODEONE_LOGO_RLE_SIZE &&
         out < sizeof(oled_buffer);
         i += 2) {

        uint8_t count = codeone_logo_rle[i];
        uint8_t value = codeone_logo_rle[i + 1];

        while (count-- && out < sizeof(oled_buffer)) {
            oled_buffer[out++] = value;
        }
    }

    display_frame();
}

/* Small twinkling Christmas star */
static void draw_star(int x, int y, bool bright)
{
    pixel(x, y - 4, true);
    pixel(x, y + 4, true);
    pixel(x - 4, y, true);
    pixel(x + 4, y, true);

    line(x - 2, y - 2, x + 2, y + 2);
    line(x + 2, y - 2, x - 2, y + 2);

    if (bright) {
        pixel(x, y - 6, true);
        pixel(x, y + 6, true);
        pixel(x - 6, y, true);
        pixel(x + 6, y, true);
    }
}

/* Snowfall */
static void draw_snow(uint32_t frame)
{
    for (int i = 0; i < 13; i++) {
        int x = (i * 29 + (int)(frame * (i % 3 + 1))) % OLED_WIDTH;
        int y = (i * 17 + (int)(frame * (i % 2 + 1))) % OLED_HEIGHT;

        pixel(x, y, true);

        if (i % 4 == 0) {
            pixel(x + 1, y, true);
        }
    }
}

/* Christmas tree */
static void draw_tree(uint32_t frame)
{
    /* Tree branches */
    for (int y = 17; y <= 46; y++) {
        int width;

        if (y < 27) {
            width = (y - 15) * 1;
        } else if (y < 37) {
            width = (y - 22) * 1;
        } else {
            width = (y - 28) * 1;
        }

        if (width > 23) {
            width = 23;
        }

        line(36 - width, y, 36 + width, y);
    }

    /* Trunk */
    fill_rect(32, 47, 8, 8);

    /* Top star */
    draw_star(36, 12, (frame / 3) % 2 == 0);

    /* Ornaments */
    pixel(27, 27, true);
    pixel(43, 30, true);
    pixel(32, 37, true);
    pixel(46, 41, true);
    pixel(25, 42, true);
    pixel(36, 48, true);

    /* Presents */
    fill_rect(12, 53, 12, 8);
    line(18, 53, 18, 61);
    line(12, 56, 23, 56);
    line(16, 52, 18, 49);
    line(18, 49, 20, 52);

    fill_rect(47, 55, 13, 6);
    line(53, 55, 53, 61);
    line(47, 58, 59, 58);
}

/* Santa and his sleigh */
static void draw_santa(int x, int y, uint32_t frame)
{
    /* Santa's hat */
    line(x + 5, y + 3, x + 17, y + 3);
    line(x + 7, y + 2, x + 13, y - 4);
    line(x + 13, y - 4, x + 17, y + 2);
    ellipse(x + 18, y + 1, 2, 2);

    /* Face and beard */
    ellipse(x + 12, y + 9, 7, 6);
    pixel(x + 14, y + 8, false);
    pixel(x + 10, y + 7, false);

    /* Body */
    fill_rect(x + 5, y + 14, 15, 6);

    /* Belt */
    line(x + 5, y + 17, x + 20, y + 17);

    /* Sleigh */
    line(x, y + 22, x + 25, y + 22);
    line(x + 25, y + 22, x + 29, y + 18);
    line(x + 29, y + 18, x + 24, y + 25);
    line(x + 24, y + 25, x + 2, y + 25);

    /* Sleigh runners */
    line(x + 2, y + 25, x - 2, y + 28);
    line(x - 2, y + 28, x + 27, y + 28);

    /* Reindeer-style motion trail */
    if ((frame / 2) % 2 == 0) {
        pixel(x - 5, y + 15, true);
        pixel(x - 8, y + 12, true);
    }
}

/* 5x7 pixel font */
static const uint8_t font[][5] = {
    {0x7F,0x09,0x09,0x09,0x7F}, /* A */
    {0x7F,0x49,0x49,0x49,0x36}, /* B */
    {0x3E,0x41,0x41,0x41,0x22}, /* C */
    {0x7F,0x41,0x41,0x22,0x1C}, /* D */
    {0x7F,0x49,0x49,0x49,0x41}, /* E */
    {0x7F,0x09,0x09,0x09,0x01}, /* F */
    {0x3E,0x41,0x49,0x49,0x7A}, /* G */
    {0x7F,0x08,0x08,0x08,0x7F}, /* H */
    {0x00,0x41,0x7F,0x41,0x00}, /* I */
    {0x20,0x40,0x41,0x3F,0x01}, /* J */
    {0x7F,0x08,0x14,0x22,0x41}, /* K */
    {0x7F,0x40,0x40,0x40,0x40}, /* L */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* M */
    {0x7F,0x04,0x08,0x10,0x7F}, /* N */
    {0x3E,0x41,0x41,0x41,0x3E}, /* O */
    {0x7F,0x09,0x09,0x09,0x06}, /* P */
    {0x3E,0x41,0x51,0x21,0x5E}, /* Q */
    {0x7F,0x09,0x19,0x29,0x46}, /* R */
    {0x46,0x49,0x49,0x49,0x31}, /* S */
    {0x01,0x01,0x7F,0x01,0x01}, /* T */
    {0x3F,0x40,0x40,0x40,0x3F}, /* U */
    {0x1F,0x20,0x40,0x20,0x1F}, /* V */
    {0x7F,0x20,0x18,0x20,0x7F}, /* W */
    {0x63,0x14,0x08,0x14,0x63}, /* X */
    {0x07,0x08,0x70,0x08,0x07}, /* Y */
    {0x61,0x51,0x49,0x45,0x43}, /* Z */
};

static void draw_char(char c, int x, int y)
{
    if (c < 'A' || c > 'Z') {
        return;
    }

    const uint8_t *glyph = font[c - 'A'];

    for (int col = 0; col < 5; col++) {
        for (int row = 0; row < 7; row++) {
            if (glyph[col] & (1U << row)) {
                pixel(x + col, y + row, true);
            }
        }
    }
}

static void draw_text(const char *text, int x, int y)
{
    while (*text) {
        if (*text == ' ') {
            x += 4;
        } else {
            draw_char(*text, x, y);
            x += 6;
        }

        text++;
    }
}

/* Christmas tree scene */
static void draw_christmas_tree(uint32_t frame)
{
    clear_screen();

    draw_snow(frame);
    draw_tree(frame);

    /* Snow-covered ground */
    line(0, 62, 127, 62);

    /* Small stars */
    draw_star(83, 18, (frame / 4) % 2 == 0);
    draw_star(105, 38, (frame / 3) % 2 == 0);
    draw_star(76, 51, (frame / 5) % 2 == 0);

    display_frame();
}

/* Santa flying scene */
static void draw_santa_scene(uint32_t frame)
{
    clear_screen();

    draw_snow(frame);

    /* Moon */
    ellipse(104, 12, 7, 7);
    ellipse(108, 9, 7, 7);

    /* Small stars */
    draw_star(25, 12, (frame / 3) % 2 == 0);
    draw_star(63, 8, (frame / 4) % 2 == 0);
    draw_star(85, 37, (frame / 2) % 2 == 0);

    /* Santa moves across the display */
    int santa_x = 12 + (frame * 3) % 145;
    draw_santa(santa_x, 23, frame);

    display_frame();
}

/* Merry Christmas greeting */
static void draw_greeting(uint32_t frame)
{
    clear_screen();

    draw_snow(frame);

    draw_star(10, 10, (frame / 2) % 2 == 0);
    draw_star(117, 10, (frame / 2) % 2 == 0);

    draw_text("MERRY", 49, 13);
    draw_text("CHRISTMAS", 37, 29);

    line(31, 25, 97, 25);
    line(29, 40, 99, 40);

    draw_star(64, 51, (frame / 3) % 2 == 0);

    display_frame();
}

static void christmas_thread(void *a, void *b, void *c)
{
    ARG_UNUSED(a);
    ARG_UNUSED(b);
    ARG_UNUSED(c);

    while (!device_is_ready(oled)) {
        k_msleep(100);
    }

    display_blanking_off(oled);

    /* Show CodeOne logo */
    draw_logo();
    k_msleep(5000);

    uint32_t frame = 0;

    while (true) {

        /* Christmas tree: approximately 6 seconds */
        for (int i = 0; i < 30; i++) {
            draw_christmas_tree(frame++);
            k_msleep(200);
        }

        /* Santa flying: approximately 6 seconds */
        for (int i = 0; i < 30; i++) {
            draw_santa_scene(frame++);
            k_msleep(200);
        }

        /* Christmas greeting: approximately 6 seconds */
        for (int i = 0; i < 30; i++) {
            draw_greeting(frame++);
            k_msleep(200);
        }
    }
}

K_THREAD_DEFINE(
    codeone_christmas_thread,
    2048,
    christmas_thread,
    NULL, NULL, NULL,
    7,
    0,
    0
);

#endif /* DT_HAS_CHOSEN(zephyr_display) */

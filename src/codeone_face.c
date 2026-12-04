
#include <zephyr/devicetree.h>

#if DT_HAS_CHOSEN(zephyr_display)

#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/kernel.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "codeone_logo.h"
#define OLED_WIDTH  128
#define OLED_HEIGHT 64
#define OLED_BUFFER_SIZE (OLED_WIDTH * OLED_HEIGHT / 8)

static uint8_t oled_buffer[OLED_BUFFER_SIZE];

static const struct device *const oled =
    DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

static uint32_t random_state = 0xA53192E7;

static uint32_t face_random(void)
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

static void ellipse_outline(int cx, int cy, int rx, int ry)
{
    for (int y = -ry; y <= ry; y++) {
        for (int x = -rx; x <= rx; x++) {
            int outer = x * x * ry * ry + y * y * rx * rx;
            int inner = (rx - 2) * (rx - 2) * ry * ry
                      + (ry - 2) * (ry - 2) * rx * rx;

            if (outer <= rx * rx * ry * ry &&
                outer >= inner) {
                pixel(cx + x, cy + y, true);
            }
        }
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


static void draw_logo(void)
{
    memset(oled_buffer, 0, sizeof(oled_buffer));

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

    struct display_buffer_descriptor desc = {
        .width = OLED_WIDTH,
        .height = OLED_HEIGHT,
        .pitch = OLED_WIDTH,
        .buf_size = sizeof(oled_buffer),
    };

    display_write(oled, 0, 0, &desc, oled_buffer);
}
static void draw_face(int look_x, int look_y, bool blinking)
{
    memset(oled_buffer, 0, sizeof(oled_buffer));

    if (blinking) {
        line(27, 28, 53, 28);
        line(75, 28, 101, 28);
    } else {
ellipse_outline(40, 27, 14, 17);
ellipse_outline(88, 27, 14, 17);

        /* Dark pupils move with the gaze */
        ellipse(40 + look_x, 27 + look_y, 5, 7);
        ellipse(88 + look_x, 27 + look_y, 5, 7);
    }

    /* Smiling mouth */
    for (int x = 51; x <= 77; x++) {
        int dx = x - 64;
        int y = 42 + (8 * (196 - dx * dx)) / 196;
        pixel(x, y, true);
    }

    struct display_buffer_descriptor desc = {
        .width = OLED_WIDTH,
        .height = OLED_HEIGHT,
        .pitch = OLED_WIDTH,
        .buf_size = sizeof(oled_buffer),
    };

    display_write(oled, 0, 0, &desc, oled_buffer);
}

static void face_thread(void *a, void *b, void *c)
{
    ARG_UNUSED(a);
    ARG_UNUSED(b);
    ARG_UNUSED(c);

    while (!device_is_ready(oled)) {
        k_msleep(100);
    }

    display_blanking_off(oled);
    draw_logo();
k_msleep(5000);
    
    while (true) {
        int look_x = (int)(face_random() % 3) * 5 - 5;
        int look_y = (int)(face_random() % 3) * 3 - 3;

        draw_face(look_x, look_y, false);

        k_msleep(1500 + (face_random() % 2500));

        draw_face(look_x, look_y, true);
        k_msleep(140);

        draw_face(look_x, look_y, false);
    }
}

K_THREAD_DEFINE(
    codeone_face_thread,
    2048,
    face_thread,
    NULL, NULL, NULL,
    7,
    0,
    0
);

#endif /* DT_HAS_CHOSEN(zephyr_display) */

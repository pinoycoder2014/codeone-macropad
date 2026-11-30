
#define DT_DRV_COMPAT codeone_behavior_led_trigger

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/led_strip.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>

#define LED_COUNT 4
#define RAINBOW_DURATION_MS 2000
#define FADE_DURATION_MS 1000
#define ANIMATION_DURATION_MS \
    (RAINBOW_DURATION_MS + FADE_DURATION_MS)
#define FRAME_INTERVAL_MS 20

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#if DT_NODE_EXISTS(DT_NODELABEL(led_strip))

#define LED_STRIP_NODE DT_NODELABEL(led_strip)

static const struct device *const led_strip =
    DEVICE_DT_GET(LED_STRIP_NODE);

struct led_animation {
    bool active;
    int64_t start_time;
};

static struct led_animation animations[LED_COUNT];

static struct k_spinlock animation_lock;

static struct led_rgb pixels[LED_COUNT];

static void animation_worker(struct k_work *work);

K_WORK_DELAYABLE_DEFINE(animation_work, animation_worker);

/* Rainbow color stops: red, orange, yellow, green, blue */
static const struct led_rgb rainbow[] = {
    { .r = 255, .g = 0,   .b = 0   },
    { .r = 255, .g = 96,  .b = 0   },
    { .r = 255, .g = 255, .b = 0   },
    { .r = 0,   .g = 255, .b = 0   },
    { .r = 0,   .g = 0,   .b = 255 },
};

static uint8_t interpolate(
    uint8_t start,
    uint8_t end,
    uint32_t position,
    uint32_t range)
{
    return start +
        (((int32_t)end - start) * (int32_t)position) /
        (int32_t)range;
}

static struct led_rgb get_animation_color(int64_t elapsed)
{
    struct led_rgb color = { 0 };

    if (elapsed < RAINBOW_DURATION_MS) {
        uint32_t segment = elapsed / 500;
        uint32_t position = elapsed % 500;

        color.r = interpolate(
            rainbow[segment].r,
            rainbow[segment + 1].r,
            position, 500);

        color.g = interpolate(
            rainbow[segment].g,
            rainbow[segment + 1].g,
            position, 500);

        color.b = interpolate(
            rainbow[segment].b,
            rainbow[segment + 1].b,
            position, 500);
    } else {
        int64_t remaining =
            ANIMATION_DURATION_MS - elapsed;

        /* Smoothly fade blue to black */
        uint32_t brightness =
            (remaining * remaining * 255) /
            (FADE_DURATION_MS * FADE_DURATION_MS);

        color.r = 0;
        color.g = 0;
        color.b = brightness;
    }

    return color;
}

static void animation_worker(struct k_work *work)
{
    struct led_animation current[LED_COUNT];
    int64_t now = k_uptime_get();
    bool any_active = false;

    k_spinlock_key_t key = k_spin_lock(&animation_lock);

    for (int i = 0; i < LED_COUNT; i++) {
        if (animations[i].active &&
            now - animations[i].start_time >=
                ANIMATION_DURATION_MS) {
            animations[i].active = false;
        }

        current[i] = animations[i];
    }

    k_spin_unlock(&animation_lock, key);

    for (int i = 0; i < LED_COUNT; i++) {
        if (!current[i].active) {
            pixels[i].r = 0;
            pixels[i].g = 0;
            pixels[i].b = 0;
            continue;
        }

        any_active = true;

        int64_t elapsed = now - current[i].start_time;

        pixels[i] = get_animation_color(elapsed);
    }

    if (device_is_ready(led_strip)) {
        led_strip_update_rgb(
            led_strip,
            pixels,
            LED_COUNT
        );
    }

    if (any_active) {
        k_work_reschedule(
            &animation_work,
            K_MSEC(FRAME_INTERVAL_MS)
        );
    }
}

static int codeone_led_pressed(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event)
{
    uint32_t index = binding->param1;

    if (index >= LED_COUNT) {
        return -EINVAL;
    }

    if (!device_is_ready(led_strip)) {
        return -ENODEV;
    }

    k_spinlock_key_t key = k_spin_lock(&animation_lock);

    animations[index].active = true;
    animations[index].start_time = k_uptime_get();

    k_spin_unlock(&animation_lock, key);

    k_work_reschedule(
        &animation_work,
        K_NO_WAIT
    );

    return ZMK_BEHAVIOR_OPAQUE;
}

static int codeone_led_released(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event)
{
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api codeone_led_api = {
    .binding_pressed = codeone_led_pressed,
    .binding_released = codeone_led_released,
};

BEHAVIOR_DT_INST_DEFINE(
    0,
    NULL,
    NULL,
    NULL,
    NULL,
    POST_KERNEL,
    CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,
    &codeone_led_api
);

#endif
#endif

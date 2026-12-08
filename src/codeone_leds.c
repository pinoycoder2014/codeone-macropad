
#define DT_DRV_COMPAT codeone_behavior_led_trigger

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/led_strip.h>
#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/sys/util.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>

#include "codeone_leds.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>

#define LED_COUNT 4
#define FRAME_INTERVAL_MS 20
#define BLUE_CYCLE_MS 4000
#define RED_FADE_MS 800

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)
#if DT_NODE_EXISTS(DT_NODELABEL(led_strip))

#define LED_STRIP_NODE DT_NODELABEL(led_strip)

static const struct device *const led_strip =
    DEVICE_DT_GET(LED_STRIP_NODE);

struct led_state {
    bool pressed;
    bool fading;
    int64_t released_at;
};

static struct led_state led_states[LED_COUNT];
static struct k_spinlock led_lock;

static struct led_rgb pixels[LED_COUNT];
static bool leds_enabled = true;

static void animation_worker(struct k_work *work);

K_WORK_DELAYABLE_DEFINE(animation_work, animation_worker);

/* Blue-only animation: no green or turquoise */
static const struct led_rgb blue_colors[] = {
    { .r = 0, .g = 0, .b = 70  },
    { .r = 0, .g = 0, .b = 130 },
    { .r = 0, .g = 0, .b = 200 },
    { .r = 0, .g = 0, .b = 255 },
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

static struct led_rgb mix_colors(
    struct led_rgb a,
    struct led_rgb b,
    uint32_t position,
    uint32_t range)
{
    struct led_rgb result;

    result.r = interpolate(a.r, b.r, position, range);
    result.g = interpolate(a.g, b.g, position, range);
    result.b = interpolate(a.b, b.b, position, range);

    return result;
}

static struct led_rgb get_blue_color(uint32_t now, int index)
{
    uint32_t phase =
        (now + (index * 1000)) % BLUE_CYCLE_MS;

    uint32_t segment = phase / 1000;
    uint32_t position = phase % 1000;

    uint32_t next = (segment + 1) % 4;

    return mix_colors(
        blue_colors[segment],
        blue_colors[next],
        position,
        1000
    );
}

static void animation_worker(struct k_work *work)
{
    int64_t now = k_uptime_get();
    uint32_t uptime = (uint32_t)now;

    struct led_state current[LED_COUNT];
    bool enabled;

    k_spinlock_key_t key = k_spin_lock(&led_lock);

    enabled = leds_enabled;

    for (int i = 0; i < LED_COUNT; i++) {
        if (led_states[i].fading &&
            now - led_states[i].released_at >= RED_FADE_MS) {
            led_states[i].fading = false;
        }

        current[i] = led_states[i];
    }

    k_spin_unlock(&led_lock, key);

    if (!enabled) {
        for (int i = 0; i < LED_COUNT; i++) {
            pixels[i].r = 0;
            pixels[i].g = 0;
            pixels[i].b = 0;
        }

        if (device_is_ready(led_strip)) {
            led_strip_update_rgb(led_strip, pixels, LED_COUNT);
        }

        return;
    }

    for (int i = 0; i < LED_COUNT; i++) {

        struct led_rgb blue =
            get_blue_color(uptime, i);

        if (current[i].pressed) {
            pixels[i].r = 255;
            pixels[i].g = 0;
            pixels[i].b = 0;
        }
        else if (current[i].fading) {
            int64_t elapsed =
                now - current[i].released_at;

            if (elapsed < 0) {
                elapsed = 0;
            }

            if (elapsed >= RED_FADE_MS) {
                pixels[i] = blue;
            } else {
                pixels[i] = mix_colors(
                    (struct led_rgb){
                        .r = 255, .g = 0, .b = 0
                    },
                    blue,
                    (uint32_t)elapsed,
                    RED_FADE_MS
                );
            }
        }
        else {
            pixels[i] = blue;
        }
    }

    if (device_is_ready(led_strip)) {
        led_strip_update_rgb(led_strip, pixels, LED_COUNT);
    }

    k_work_reschedule(
        &animation_work,
        K_MSEC(FRAME_INTERVAL_MS)
    );
}

/*
 * Immediate physical key detection.
 * This bypasses hold-tap delays for LED response.
 */
static int codeone_position_changed(const zmk_event_t *eh)
{
    const struct zmk_position_state_changed *ev =
        as_zmk_position_state_changed(eh);

    if (ev->position >= LED_COUNT) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    k_spinlock_key_t key = k_spin_lock(&led_lock);

    if (ev->state) {
        led_states[ev->position].pressed = true;
        led_states[ev->position].fading = false;
    } else {
        led_states[ev->position].pressed = false;
        led_states[ev->position].fading = true;
        led_states[ev->position].released_at = k_uptime_get();
    }

    k_spin_unlock(&led_lock, key);

    k_work_reschedule(&animation_work, K_NO_WAIT);

    return ZMK_EV_EVENT_HANDLED;
}

ZMK_LISTENER(codeone_leds, codeone_position_changed);
ZMK_SUBSCRIPTION(codeone_leds, zmk_position_state_changed);

/*
 * Keep the existing custom behavior registered for
 * compatibility with the current keymap.
 * Physical key events now control the LEDs directly.
 */
static int codeone_led_pressed(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event)
{
   return ZMK_BEHAVIOR_TRANSPARENT;
}

static int codeone_led_released(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event)
{
    return ZMK_BEHAVIOR_TRANSPARENT;
}

void codeone_leds_toggle(void)
{
    k_spinlock_key_t key = k_spin_lock(&led_lock);

    leds_enabled = !leds_enabled;

    k_spin_unlock(&led_lock, key);

    k_work_reschedule(&animation_work, K_NO_WAIT);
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

static int codeone_leds_init(void)
{
    if (!device_is_ready(led_strip)) {
        return -ENODEV;
    }

    k_work_reschedule(&animation_work, K_NO_WAIT);

    return 0;
}

SYS_INIT(codeone_leds_init, APPLICATION, 90);

#endif
#endif


#define DT_DRV_COMPAT codeone_behavior_led_trigger

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/led_strip.h>
#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/sys/util.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include "codeone_leds.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>

#define LED_COUNT 4
#define FRAME_INTERVAL_MS 20
#define WHITE_FADE_MS 800
#define IDLE_TIMEOUT_MS 60000
#define CHRISTMAS_STEP_MS 180
#define CHRISTMAS_DURATION_MS 2520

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
static bool music_mode = false;
static uint8_t music_mask = 0;
static uint8_t christmas_step = 0;

static void animation_worker(struct k_work *work);
static void idle_timeout_worker(struct k_work *work);
static void christmas_animation_worker(struct k_work *work);
static void christmas_animation_stop(struct k_work *work);

K_WORK_DELAYABLE_DEFINE(animation_work, animation_worker);
K_WORK_DELAYABLE_DEFINE(idle_timeout_work, idle_timeout_worker);
K_WORK_DELAYABLE_DEFINE(christmas_work, christmas_animation_worker);
K_WORK_DELAYABLE_DEFINE(christmas_stop_work, christmas_animation_stop);

static const struct led_rgb BLUE_COLOR = {
    .r = 0,
    .g = 100,
    .b = 255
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

void codeone_leds_music_set(bool enabled, uint8_t mask)
{
    k_spinlock_key_t key = k_spin_lock(&led_lock);

    music_mode = enabled;
    music_mask = mask & 0x0F;

    if (enabled) {
        leds_enabled = true;
    }

    k_spin_unlock(&led_lock, key);

    k_work_reschedule(&animation_work, K_NO_WAIT);
}

static const uint8_t christmas_patterns[] = {
    0x01, 0x02, 0x04, 0x08,
    0x0C, 0x03, 0x06, 0x09,
    0x0F, 0x00, 0x05, 0x0A,
    0x0F, 0x00
};

static void christmas_animation_worker(struct k_work *work)
{
    codeone_leds_music_set(
        true,
        christmas_patterns[christmas_step]
    );

    christmas_step++;

    if (christmas_step < ARRAY_SIZE(christmas_patterns)) {
        k_work_reschedule(
            &christmas_work,
            K_MSEC(CHRISTMAS_STEP_MS)
        );
    }
}

static void christmas_animation_stop(struct k_work *work)
{
    christmas_step = 0;
    codeone_leds_music_set(false, 0);
}

static void start_christmas_animation(void)
{
    christmas_step = 0;

    k_work_cancel_delayable(&christmas_work);
    k_work_cancel_delayable(&christmas_stop_work);

    codeone_leds_music_set(true, christmas_patterns[0]);

    k_work_reschedule(
        &christmas_work,
        K_MSEC(CHRISTMAS_STEP_MS)
    );

    k_work_reschedule(
        &christmas_stop_work,
        K_MSEC(CHRISTMAS_DURATION_MS)
    );
}

static void idle_timeout_worker(struct k_work *work)
{
    k_spinlock_key_t key = k_spin_lock(&led_lock);

    /* Force all LED modes off after inactivity */
    leds_enabled = false;
    music_mode = false;
    music_mask = 0;

    for (int i = 0; i < LED_COUNT; i++) {
        led_states[i].pressed = false;
        led_states[i].fading = false;
    }

    k_spin_unlock(&led_lock, key);

    /* Stop any remaining Christmas animation */
    k_work_cancel_delayable(&christmas_work);
    k_work_cancel_delayable(&christmas_stop_work);

    /* Update LEDs immediately */
    k_work_reschedule(&animation_work, K_NO_WAIT);
}

static void animation_worker(struct k_work *work)
{
    int64_t now = k_uptime_get();

    struct led_state current[LED_COUNT];
    bool enabled;
    bool playing_music;
    uint8_t current_mask;

    k_spinlock_key_t key = k_spin_lock(&led_lock);

    enabled = leds_enabled;
    playing_music = music_mode;
    current_mask = music_mask;

    for (int i = 0; i < LED_COUNT; i++) {
        if (led_states[i].fading &&
            now - led_states[i].released_at >= WHITE_FADE_MS) {
            led_states[i].fading = false;
        }

        current[i] = led_states[i];
    }

    k_spin_unlock(&led_lock, key);

    if (playing_music) {
        for (int i = 0; i < LED_COUNT; i++) {

            /* Physical keypress has priority */
            if (current[i].pressed) {
                pixels[i].r = 255;
                pixels[i].g = 255;
                pixels[i].b = 255;
            }
            /* Christmas animation */
            else if (current_mask & (1U << i)) {
                pixels[i].r = 255;
                pixels[i].g = 255;
                pixels[i].b = 255;
            }
            else {
                pixels[i] = BLUE_COLOR;
            }
        }

        if (device_is_ready(led_strip)) {
            led_strip_update_rgb(
                led_strip,
                pixels,
                LED_COUNT
            );
        }

        k_work_reschedule(
            &animation_work,
            K_MSEC(FRAME_INTERVAL_MS)
        );

        return;
    }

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
        if (current[i].pressed) {
            pixels[i].r = 255;
            pixels[i].g = 255;
            pixels[i].b = 255;
        } else if (current[i].fading) {
            int64_t elapsed = now - current[i].released_at;

            if (elapsed < 0) elapsed = 0;
            if (elapsed > WHITE_FADE_MS) elapsed = WHITE_FADE_MS;

            pixels[i] = mix_colors(
                (struct led_rgb){
                    .r = 255,
                    .g = 255,
                    .b = 255
                },
                BLUE_COLOR,
                (uint32_t)elapsed,
                WHITE_FADE_MS
            );
        } else {
            pixels[i] = BLUE_COLOR;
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

static int codeone_led_pressed(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event)
{
    uint32_t index = binding->param1;

    if (index >= LED_COUNT) {
        return -EINVAL;
    }

    k_spinlock_key_t key = k_spin_lock(&led_lock);

    leds_enabled = true;
    led_states[index].pressed = true;
    led_states[index].fading = false;

    k_spin_unlock(&led_lock, key);

    k_work_reschedule(
        &idle_timeout_work,
        K_MSEC(IDLE_TIMEOUT_MS)
    );

    k_work_reschedule(&animation_work, K_NO_WAIT);

    if (index == 3) {
        start_christmas_animation();
    }

    return ZMK_BEHAVIOR_OPAQUE;
}

static int codeone_led_released(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event)
{
    uint32_t index = binding->param1;

    if (index >= LED_COUNT) {
        return -EINVAL;
    }

    k_spinlock_key_t key = k_spin_lock(&led_lock);

    led_states[index].pressed = false;
    led_states[index].fading = true;
    led_states[index].released_at = k_uptime_get();

    k_spin_unlock(&led_lock, key);

    k_work_reschedule(&animation_work, K_NO_WAIT);

    return ZMK_BEHAVIOR_OPAQUE;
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

    k_work_reschedule(
        &idle_timeout_work,
        K_MSEC(IDLE_TIMEOUT_MS)
    );

    k_work_reschedule(&animation_work, K_NO_WAIT);
    start_christmas_animation();
    return 0;
}

SYS_INIT(codeone_leds_init, APPLICATION, 90);

#endif
#endif

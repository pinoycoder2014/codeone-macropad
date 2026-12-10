
#define DT_DRV_COMPAT codeone_behavior_led_trigger

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/led_strip.h>
#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/sys/util.h>
#include <zephyr/sys/atomic.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include "codeone_leds.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>

/* Buzzer functions */
void codeone_buzzer_play_song(void);

/* LED settings */
#define LED_COUNT 4
#define FRAME_INTERVAL_MS 20
#define WHITE_FADE_MS 800
#define IDLE_TIMEOUT_MS 60000

/* Christmas animation */
#define CHRISTMAS_STEP_MS 180

/* Key 1 effect */
#define RED_HOLD_MS 600
#define RED_FADE_MS 1600

/* Key 2 effect */
#define POLICE_BLINK_MS 150
#define POLICE_DURATION_MS 1800
#define POLICE_FADE_MS 1200

/* Key 3 effect */
#define WAVE_STEP_MS 180
#define WAVE_CYCLES 3
#define WAVE_PERIOD_STEPS 6
#define WAVE_DURATION_MS \
    (WAVE_STEP_MS * WAVE_PERIOD_STEPS * WAVE_CYCLES)

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)
#if DT_NODE_EXISTS(DT_NODELABEL(led_strip))

#define LED_STRIP_NODE DT_NODELABEL(led_strip)

static const struct device *const led_strip =
    DEVICE_DT_GET(LED_STRIP_NODE);

/* -------------------------------------------------- */
/* DATA STRUCTURES                                    */
/* -------------------------------------------------- */

struct led_state {
    bool pressed;
    bool fading;
    int64_t released_at;
};

enum led_effect {
    EFFECT_NONE,
    EFFECT_RED,
    EFFECT_POLICE,
    EFFECT_WAVE
};

static struct led_state led_states[LED_COUNT];

static struct k_spinlock led_lock;

static struct led_rgb pixels[LED_COUNT];

static bool leds_enabled = true;
static bool music_mode = false;

static uint8_t music_mask = 0;
static uint8_t christmas_step = 0;

static enum led_effect active_effect = EFFECT_NONE;
static int64_t effect_started_at = 0;

/* True only while the Jingle Bells LED animation is running */
static atomic_t christmas_running;

/* -------------------------------------------------- */
/* WORK ITEMS                                         */
/* -------------------------------------------------- */

static void animation_worker(struct k_work *work);
static void idle_timeout_worker(struct k_work *work);
static void christmas_animation_worker(struct k_work *work);

K_WORK_DELAYABLE_DEFINE(animation_work, animation_worker);
K_WORK_DELAYABLE_DEFINE(idle_timeout_work, idle_timeout_worker);
K_WORK_DELAYABLE_DEFINE(christmas_work, christmas_animation_worker);

/* -------------------------------------------------- */
/* COLORS                                             */
/* -------------------------------------------------- */

static const struct led_rgb BLUE_COLOR = {
    .r = 0,
    .g = 100,
    .b = 255
};

static const struct led_rgb RED_COLOR = {
    .r = 255,
    .g = 0,
    .b = 0
};

static const struct led_rgb GREEN_COLOR = {
    .r = 0,
    .g = 255,
    .b = 0
};

static const struct led_rgb PURPLE_COLOR = {
    .r = 180,
    .g = 0,
    .b = 255
};

/* -------------------------------------------------- */
/* COLOR FUNCTIONS                                    */
/* -------------------------------------------------- */

static uint8_t interpolate(
    uint8_t start,
    uint8_t end,
    uint32_t position,
    uint32_t range)
{
    if (range == 0 || position >= range) {
        return end;
    }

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

static struct led_rgb scale_color(
    struct led_rgb color,
    uint8_t brightness)
{
    struct led_rgb result;

    result.r = ((uint16_t)color.r * brightness) / 255;
    result.g = ((uint16_t)color.g * brightness) / 255;
    result.b = ((uint16_t)color.b * brightness) / 255;

    return result;
}

/* -------------------------------------------------- */
/* EXISTING CHRISTMAS LED CONTROL                     */
/* -------------------------------------------------- */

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

/* Christmas LED patterns */
static const uint8_t christmas_patterns[] = {
    0x01, 0x02, 0x04, 0x08,
    0x0C, 0x03, 0x06, 0x09,
    0x0F, 0x00, 0x05, 0x0A,
    0x0F, 0x00
};

/* -------------------------------------------------- */
/* CHRISTMAS ANIMATION WORKER                         */
/* -------------------------------------------------- */

static void christmas_animation_worker(struct k_work *work)
{
    k_spinlock_key_t key = k_spin_lock(&led_lock);

    if (!atomic_get(&christmas_running)) {
        k_spin_unlock(&led_lock, key);
        return;
    }

    music_mode = true;
    music_mask = christmas_patterns[christmas_step];
    leds_enabled = true;

    christmas_step++;

    if (christmas_step >= ARRAY_SIZE(christmas_patterns)) {
        christmas_step = 0;
    }

    k_spin_unlock(&led_lock, key);

    k_work_reschedule(
        &animation_work,
        K_NO_WAIT
    );

    if (atomic_get(&christmas_running)) {
        k_work_reschedule(
            &christmas_work,
            K_MSEC(CHRISTMAS_STEP_MS)
        );
    } else {
        k_work_cancel_delayable(&christmas_work);
    }
}

/* -------------------------------------------------- */
/* START CHRISTMAS ANIMATION                          */
/* -------------------------------------------------- */

static void start_christmas_animation(void)
{
    k_work_cancel_delayable(&christmas_work);

    k_spinlock_key_t key = k_spin_lock(&led_lock);

    christmas_step = 0;

    atomic_set(&christmas_running, 1);

    active_effect = EFFECT_NONE;

    music_mode = true;
    music_mask = christmas_patterns[0];

    leds_enabled = true;

    k_spin_unlock(&led_lock, key);

    k_work_reschedule(
        &animation_work,
        K_NO_WAIT
    );

    k_work_reschedule(
        &christmas_work,
        K_MSEC(CHRISTMAS_STEP_MS)
    );
}

/* -------------------------------------------------- */
/* SONG FINISHED CALLBACK                             */
/* Called by codeone_buzzer.c after Jingle Bells      */
/* -------------------------------------------------- */

void codeone_leds_christmas_song_finished(void)
{
    k_spinlock_key_t key = k_spin_lock(&led_lock);

    atomic_set(&christmas_running, 0);

    music_mode = false;
    music_mask = 0;

    christmas_step = 0;

    k_spin_unlock(&led_lock, key);

    k_work_cancel_delayable(&christmas_work);

    k_work_reschedule(
        &animation_work,
        K_NO_WAIT
    );
}

/* -------------------------------------------------- */
/* START KEY EFFECTS                                  */
/* -------------------------------------------------- */

static void start_key_effect(enum led_effect effect)
{
    k_spinlock_key_t key = k_spin_lock(&led_lock);

    atomic_set(&christmas_running, 0);

    active_effect = effect;
    effect_started_at = k_uptime_get();

    music_mode = false;
    music_mask = 0;

    leds_enabled = true;

    k_spin_unlock(&led_lock, key);

    k_work_cancel_delayable(&christmas_work);

    k_work_reschedule(
        &animation_work,
        K_NO_WAIT
    );
}

/* -------------------------------------------------- */
/* IDLE TIMEOUT                                       */
/* -------------------------------------------------- */

static void idle_timeout_worker(struct k_work *work)
{
    k_spinlock_key_t key = k_spin_lock(&led_lock);

    leds_enabled = false;

    music_mode = false;
    music_mask = 0;

    active_effect = EFFECT_NONE;

    atomic_set(&christmas_running, 0);

    for (int i = 0; i < LED_COUNT; i++) {
        led_states[i].pressed = false;
        led_states[i].fading = false;
    }

    k_spin_unlock(&led_lock, key);

    k_work_cancel_delayable(&christmas_work);

    k_work_reschedule(
        &animation_work,
        K_NO_WAIT
    );
}

/* -------------------------------------------------- */
/* MAIN LED ANIMATION WORKER                          */
/* -------------------------------------------------- */

static void animation_worker(struct k_work *work)
{
    int64_t now = k_uptime_get();

    struct led_state current[LED_COUNT];

    bool enabled;
    bool playing_music;
    uint8_t current_mask;

    enum led_effect effect;
    int64_t effect_elapsed;

    k_spinlock_key_t key = k_spin_lock(&led_lock);

    enabled = leds_enabled;
    playing_music = music_mode;
    current_mask = music_mask;

    effect = active_effect;
    effect_elapsed = now - effect_started_at;

    for (int i = 0; i < LED_COUNT; i++) {

        if (led_states[i].fading &&
            now - led_states[i].released_at >= WHITE_FADE_MS) {

            led_states[i].fading = false;
        }

        current[i] = led_states[i];
    }

    k_spin_unlock(&led_lock, key);

    /* ============================================== */
    /* EFFECT 1: ALL RED, THEN FADE TO BLUE           */
    /* ============================================== */

    if (effect == EFFECT_RED) {

        if (effect_elapsed < RED_HOLD_MS) {

            for (int i = 0; i < LED_COUNT; i++) {
                pixels[i] = RED_COLOR;
            }

        } else if (effect_elapsed < RED_HOLD_MS + RED_FADE_MS) {

            uint32_t fade_elapsed =
                (uint32_t)(effect_elapsed - RED_HOLD_MS);

            struct led_rgb color = mix_colors(
                RED_COLOR,
                BLUE_COLOR,
                fade_elapsed,
                RED_FADE_MS
            );

            for (int i = 0; i < LED_COUNT; i++) {
                pixels[i] = color;
            }

        } else {

            key = k_spin_lock(&led_lock);
            active_effect = EFFECT_NONE;
            k_spin_unlock(&led_lock, key);

            effect = EFFECT_NONE;
        }
    }

    /* ============================================== */
    /* EFFECT 2: ALTERNATING RED AND BLUE             */
    /* ============================================== */

    if (effect == EFFECT_POLICE) {

        if (effect_elapsed < POLICE_DURATION_MS) {

            bool alternate =
                ((effect_elapsed / POLICE_BLINK_MS) % 2) != 0;

            for (int i = 0; i < LED_COUNT; i++) {

                bool red_led = ((i % 2) == 0);

                if (alternate) {
                    red_led = !red_led;
                }

                pixels[i] = red_led ? RED_COLOR : BLUE_COLOR;
            }

        } else if (effect_elapsed <
                   POLICE_DURATION_MS + POLICE_FADE_MS) {

            uint32_t fade_elapsed =
                (uint32_t)(effect_elapsed - POLICE_DURATION_MS);

            bool alternate =
                ((POLICE_DURATION_MS / POLICE_BLINK_MS) % 2) != 0;

            for (int i = 0; i < LED_COUNT; i++) {

                bool red_led = ((i % 2) == 0);

                if (alternate) {
                    red_led = !red_led;
                }

                struct led_rgb start_color =
                    red_led ? RED_COLOR : BLUE_COLOR;

                pixels[i] = mix_colors(
                    start_color,
                    BLUE_COLOR,
                    fade_elapsed,
                    POLICE_FADE_MS
                );
            }

        } else {

            key = k_spin_lock(&led_lock);
            active_effect = EFFECT_NONE;
            k_spin_unlock(&led_lock, key);

            effect = EFFECT_NONE;
        }
    }

    /* ============================================== */
    /* EFFECT 3: GREEN-TO-PURPLE MOVING WAVE           */
    /* ============================================== */

    if (effect == EFFECT_WAVE) {

        if (effect_elapsed < WAVE_DURATION_MS) {

            uint32_t step =
                (uint32_t)(effect_elapsed / WAVE_STEP_MS);

            uint32_t position = step % WAVE_PERIOD_STEPS;

            uint32_t wave_position;

            if (position <= 3) {
                wave_position = position;
            } else {
                wave_position = WAVE_PERIOD_STEPS - position;
            }

            struct led_rgb wave_color = mix_colors(
                GREEN_COLOR,
                PURPLE_COLOR,
                wave_position,
                3
            );

            for (int i = 0; i < LED_COUNT; i++) {

                int distance = i - (int)wave_position;

                if (distance < 0) {
                    distance = -distance;
                }

                uint8_t brightness;

                if (distance == 0) {
                    brightness = 255;
                } else if (distance == 1) {
                    brightness = 110;
                } else {
                    brightness = 20;
                }

                pixels[i] = scale_color(
                    wave_color,
                    brightness
                );
            }

        } else {

            key = k_spin_lock(&led_lock);
            active_effect = EFFECT_NONE;
            k_spin_unlock(&led_lock, key);

            effect = EFFECT_NONE;
        }
    }

    /* ============================================== */
    /* DISPLAY ACTIVE KEY EFFECT                      */
    /* ============================================== */

    if (effect != EFFECT_NONE) {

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

    /* ============================================== */
    /* CHRISTMAS LED ANIMATION                        */
    /* ============================================== */

    if (playing_music) {

        for (int i = 0; i < LED_COUNT; i++) {

            if (current[i].pressed) {

                pixels[i].r = 255;
                pixels[i].g = 255;
                pixels[i].b = 255;

            } else if (current_mask & (1U << i)) {

                pixels[i].r = 255;
                pixels[i].g = 255;
                pixels[i].b = 255;

            } else {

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

    /* ============================================== */
    /* NORMAL LED OFF MODE                            */
    /* ============================================== */

    if (!enabled) {

        for (int i = 0; i < LED_COUNT; i++) {
            pixels[i].r = 0;
            pixels[i].g = 0;
            pixels[i].b = 0;
        }

        if (device_is_ready(led_strip)) {
            led_strip_update_rgb(
                led_strip,
                pixels,
                LED_COUNT
            );
        }

        return;
    }

    /* ============================================== */
    /* NORMAL KEYPRESS AND WHITE-TO-BLUE FADE         */
    /* ============================================== */

    for (int i = 0; i < LED_COUNT; i++) {

        if (current[i].pressed) {

            pixels[i].r = 255;
            pixels[i].g = 255;
            pixels[i].b = 255;

        } else if (current[i].fading) {

            int64_t elapsed =
                now - current[i].released_at;

            if (elapsed < 0) {
                elapsed = 0;
            }

            if (elapsed > WHITE_FADE_MS) {
                elapsed = WHITE_FADE_MS;
            }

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
}

/* -------------------------------------------------- */
/* KEY PRESSED                                        */
/* -------------------------------------------------- */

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

    /* Reset inactivity timeout */
    k_work_reschedule(
        &idle_timeout_work,
        K_MSEC(IDLE_TIMEOUT_MS)
    );

    k_work_reschedule(
        &animation_work,
        K_NO_WAIT
    );

    if (index == 0) {

        start_key_effect(EFFECT_RED);

    } else if (index == 1) {

        start_key_effect(EFFECT_POLICE);

    } else if (index == 2) {

        start_key_effect(EFFECT_WAVE);

    } else if (index == 3) {

        /* Key 4: Christmas LEDs + Jingle Bells */
        start_christmas_animation();

        codeone_buzzer_play_song();
    }

    return ZMK_BEHAVIOR_OPAQUE;
}

/* -------------------------------------------------- */
/* KEY RELEASED                                       */
/* -------------------------------------------------- */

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

    k_work_reschedule(
        &animation_work,
        K_NO_WAIT
    );

    return ZMK_BEHAVIOR_OPAQUE;
}

/* -------------------------------------------------- */
/* LED TOGGLE                                         */
/* -------------------------------------------------- */

void codeone_leds_toggle(void)
{
    k_spinlock_key_t key = k_spin_lock(&led_lock);

    leds_enabled = !leds_enabled;

    k_spin_unlock(&led_lock, key);

    k_work_reschedule(
        &animation_work,
        K_NO_WAIT
    );
}

/* -------------------------------------------------- */
/* BEHAVIOR DRIVER                                    */
/* -------------------------------------------------- */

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

/* -------------------------------------------------- */
/* INITIALIZATION                                     */
/* -------------------------------------------------- */

static int codeone_leds_init(void)
{
    if (!device_is_ready(led_strip)) {
        return -ENODEV;
    }

    atomic_set(&christmas_running, 0);

    k_work_reschedule(
        &idle_timeout_work,
        K_MSEC(IDLE_TIMEOUT_MS)
    );

    /* Start normal LED operation.
       Do NOT start Christmas animation at boot. */
    k_work_reschedule(
        &animation_work,
        K_NO_WAIT
    );

    return 0;
}

SYS_INIT(codeone_leds_init, APPLICATION, 90);

#endif
#endif


#define DT_DRV_COMPAT codeone_behavior_shutdown

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include "codeone_leds.h"

#include <stdint.h>

K_SEM_DEFINE(christmas_play_sem, 0, 1);

/* Called by codeone_leds.c when Key 4 is pressed */
void codeone_christmas_play(void)
{
    k_sem_give(&christmas_play_sem);
}

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#define BUZZER_NODE DT_NODELABEL(codeone_buzzer)

#if DT_NODE_EXISTS(BUZZER_NODE)

static const struct pwm_dt_spec buzzer =
    PWM_DT_SPEC_GET(BUZZER_NODE);

struct music_note {
    uint16_t frequency;
    uint16_t duration;
};

/* Deck the Halls melody */
static const struct music_note melody[] = {

    /* Deck the halls with boughs of holly */
    {440, 220}, {392, 220}, {349, 220}, {330, 220},
    {294, 220}, {330, 220}, {349, 220}, {294, 220},
    {330, 220}, {349, 220}, {392, 220}, {330, 220},
    {349, 220}, {330, 220}, {294, 220}, {262, 440},

    /* Fa-la-la-la-la, la-la-la-la */
    {294, 180}, {262, 180}, {294, 180}, {330, 180},
    {349, 180}, {330, 180}, {294, 180}, {262, 180},
    {294, 180}, {262, 180}, {247, 180}, {220, 360},

    /* 'Tis the season to be jolly */
    {440, 220}, {392, 220}, {349, 220}, {330, 220},
    {294, 220}, {330, 220}, {349, 220}, {294, 220},
    {330, 220}, {349, 220}, {392, 220}, {330, 220},
    {349, 220}, {330, 220}, {294, 220}, {262, 440},

    /* Fa-la-la-la-la, la-la-la-la */
    {294, 180}, {262, 180}, {294, 180}, {330, 180},
    {349, 180}, {330, 180}, {294, 180}, {262, 180},
    {294, 180}, {262, 180}, {247, 180}, {220, 360},

    /* Don we now our gay apparel */
    {523, 220}, {440, 220}, {440, 220}, {440, 220},
    {392, 220}, {349, 220}, {392, 220}, {440, 220},
    {392, 220}, {349, 220}, {330, 220}, {294, 440},

    /* Troll the ancient Yule-tide carol */
    {349, 220}, {392, 220}, {440, 220}, {392, 220},
    {349, 220}, {330, 220}, {294, 220}, {262, 440},

    /* Final Fa-la-la-la-la */
    {294, 180}, {262, 180}, {294, 180}, {330, 180},
    {349, 180}, {330, 180}, {294, 180}, {262, 180},
    {294, 180}, {262, 180}, {247, 180}, {220, 500},
};

#define MELODY_COUNT (sizeof(melody) / sizeof(melody[0]))

static uint32_t music_random_state = 0x79A31B5D;

static uint32_t music_random(void)
{
    music_random_state ^= music_random_state << 13;
    music_random_state ^= music_random_state >> 17;
    music_random_state ^= music_random_state << 5;

    return music_random_state;
}

static void play_christmas_melody(void)
{
    codeone_leds_music_set(true, 0x01);

    for (size_t i = 0; i < MELODY_COUNT; i++) {

        const struct music_note *note = &melody[i];

        /* Randomly select one or more keys to flash white */
        uint8_t mask = (music_random() % 15) + 1;

        codeone_leds_music_set(true, mask);

        if (pwm_is_ready_dt(&buzzer)) {

            uint32_t period = PWM_HZ(note->frequency);

            pwm_set_dt(
                &buzzer,
                period,
                period / 2
            );
        }

        k_msleep(note->duration);

        /* Short silence between notes */
        pwm_set_dt(&buzzer, PWM_HZ(440), 0);
        k_msleep(25);
    }

    pwm_set_dt(&buzzer, PWM_HZ(440), 0);

    /* Restore normal blue LED animation */
    codeone_leds_music_set(false, 0);
}

/* Startup melody and subsequent Key 4 requests */
static void christmas_music_thread(
    void *a,
    void *b,
    void *c)
{
    ARG_UNUSED(a);
    ARG_UNUSED(b);
    ARG_UNUSED(c);

    while (!pwm_is_ready_dt(&buzzer)) {
        k_msleep(100);
    }

    /* Allow the rest of the board to initialize */
    k_msleep(1000);

    /* Play once automatically at startup */
    play_christmas_melody();

    /* Wait for Key 4 to request another playback */
    while (true) {
        k_sem_take(&christmas_play_sem, K_FOREVER);
        play_christmas_melody();
    }
}

K_THREAD_DEFINE(
    codeone_christmas_music_thread,
    2048,
    christmas_music_thread,
    NULL, NULL, NULL,
    7,
    0,
    0
);

/* Existing shutdown behavior */
static int codeone_shutdown_pressed(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event)
{
    if (pwm_is_ready_dt(&buzzer)) {

        pwm_set_dt(&buzzer, PWM_HZ(2000), PWM_HZ(2000) / 2);
        k_msleep(150);
        pwm_set_dt(&buzzer, PWM_HZ(2000), 0);

        k_msleep(100);

        pwm_set_dt(&buzzer, PWM_HZ(2600), PWM_HZ(2600) / 2);
        k_msleep(150);
        pwm_set_dt(&buzzer, PWM_HZ(2600), 0);
    }

    codeone_leds_toggle();

    return ZMK_BEHAVIOR_OPAQUE;
}

static int codeone_shutdown_released(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event)
{
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api codeone_shutdown_api = {
    .binding_pressed = codeone_shutdown_pressed,
    .binding_released = codeone_shutdown_released,
};

BEHAVIOR_DT_INST_DEFINE(
    0,
    NULL,
    NULL,
    NULL,
    NULL,
    POST_KERNEL,
    CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,
    &codeone_shutdown_api
);

#endif /* DT_NODE_EXISTS(BUZZER_NODE) */
#endif /* DT_HAS_COMPAT_STATUS_OKAY */

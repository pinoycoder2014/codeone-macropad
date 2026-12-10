
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/pwm.h>
#include <stdint.h>

#if DT_NODE_EXISTS(DT_NODELABEL(codeone_buzzer))

#define BUZZER_NODE DT_NODELABEL(codeone_buzzer)

static const struct pwm_dt_spec buzzer =
    PWM_DT_SPEC_GET(BUZZER_NODE);

K_SEM_DEFINE(song_request, 0, 1);

static void play_note(uint32_t frequency, uint32_t duration)
{
    if (frequency == 0) {
        pwm_set_dt(&buzzer, PWM_HZ(1000), 0);
        k_sleep(K_MSEC(duration));
        return;
    }

    uint32_t period = PWM_HZ(frequency);

    pwm_set_dt(&buzzer, period, period / 2);
    k_sleep(K_MSEC(duration));

    pwm_set_dt(&buzzer, period, 0);
    k_sleep(K_MSEC(45));
}

static void startup_chime(void)
{
    play_note(2600, 120);
    play_note(3000, 120);
    play_note(3200, 180);

    k_sleep(K_MSEC(100));

    play_note(3200, 450);

    pwm_set_dt(&buzzer, PWM_HZ(3200), 0);
}

/* Deck the Halls melody */
static void play_deck_the_halls(void)
{
    /* Deck the halls with boughs of holly */
    play_note(523, 300);  // C5
    play_note(466, 300);  // Bb4
    play_note(440, 300);  // A4
    play_note(392, 300);  // G4
    play_note(349, 300);  // F4
    play_note(392, 300);  // G4
    play_note(440, 450);  // A4
    play_note(349, 300);  // F4

    /* Fa la la la la, la la la la */
    play_note(392, 200);  // G4
    play_note(440, 200);  // A4
    play_note(466, 200);  // Bb4
    play_note(440, 200);  // A4
    play_note(392, 200);  // G4
    play_note(349, 200);  // F4
    play_note(392, 200);  // G4
    play_note(440, 400);  // A4

    k_sleep(K_MSEC(120));

    /* 'Tis the season to be jolly */
    play_note(523, 300);  // C5
    play_note(466, 300);  // Bb4
    play_note(440, 300);  // A4
    play_note(392, 300);  // G4
    play_note(349, 300);  // F4
    play_note(392, 300);  // G4
    play_note(440, 450);  // A4
    play_note(349, 300);  // F4

    /* Fa la la la la, la la la la */
    play_note(392, 200);
    play_note(440, 200);
    play_note(466, 200);
    play_note(440, 200);
    play_note(392, 200);
    play_note(349, 200);
    play_note(392, 200);
    play_note(440, 400);

    k_sleep(K_MSEC(120));

    /* Don we now our gay apparel */
    play_note(440, 300);
    play_note(466, 300);
    play_note(523, 300);
    play_note(440, 300);
    play_note(392, 300);
    play_note(440, 300);
    play_note(466, 450);
    play_note(392, 300);

    /* Fa la la la la, la la la la */
    play_note(440, 200);
    play_note(466, 200);
    play_note(523, 200);
    play_note(466, 200);
    play_note(440, 200);
    play_note(392, 200);
    play_note(440, 200);
    play_note(466, 400);

    pwm_set_dt(&buzzer, PWM_HZ(1000), 0);
}

void codeone_buzzer_play_song(void)
{
    k_sem_give(&song_request);
}

static void buzzer_thread(void *a, void *b, void *c)
{
    if (!pwm_is_ready_dt(&buzzer)) {
        return;
    }

    k_sleep(K_MSEC(500));

    /* Boot intro */
    startup_chime();

    /* Play song automatically after boot intro */
    play_deck_the_halls();

    /* Wait for Key 4 requests */
    while (1) {
        k_sem_take(&song_request, K_FOREVER);
        play_deck_the_halls();
    }
}

K_THREAD_DEFINE(
    buzzer_thread_id,
    1024,
    buzzer_thread,
    NULL, NULL, NULL,
    5, 0, 0
);

#endif

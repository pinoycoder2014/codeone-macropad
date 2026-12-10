
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/sys/atomic.h>
#include <stdint.h>

#if DT_NODE_EXISTS(DT_NODELABEL(codeone_buzzer))

#define BUZZER_NODE DT_NODELABEL(codeone_buzzer)

static const struct pwm_dt_spec buzzer =
    PWM_DT_SPEC_GET(BUZZER_NODE);

extern void codeone_leds_christmas_song_finished(void);

K_SEM_DEFINE(song_request, 0, 1);

static atomic_t song_busy;

struct song_note {
    uint16_t frequency;
    uint16_t duration;
};

/* Jingle Bells:
   Jingle bells, jingle bells, jingle all the way.
   Oh what fun it is to ride in a one-horse open sleigh.
*/
static const struct song_note jingle_bells[] = {
    {330, 250}, {330, 250}, {330, 500},
    {330, 250}, {330, 250}, {330, 500},

    {330, 250}, {392, 250}, {262, 350},
    {294, 350}, {330, 700},

    {349, 250}, {349, 250}, {349, 250},
    {349, 250}, {349, 250},

    {330, 250}, {330, 250}, {330, 250},
    {330, 250},

    {392, 250}, {392, 250}, {349, 350},
    {294, 350}, {262, 700}
};

static void play_note(uint32_t frequency, uint32_t duration)
{
    uint32_t period = PWM_HZ(frequency);

    pwm_set_dt(&buzzer, period, period / 2);
    k_sleep(K_MSEC(duration));

    pwm_set_dt(&buzzer, period, 0);
    k_sleep(K_MSEC(35));
}

static void play_jingle_bells(void)
{
    for (size_t i = 0;
         i < sizeof(jingle_bells) / sizeof(jingle_bells[0]);
         i++) {

        play_note(
            jingle_bells[i].frequency,
            jingle_bells[i].duration
        );
    }

    pwm_set_dt(&buzzer, PWM_HZ(1000), 0);
}

void codeone_buzzer_play_song(void)
{
    /* Ignore another request while the song is playing */
    if (atomic_cas(&song_busy, 0, 1)) {
        k_sem_give(&song_request);
    }
}

static void buzzer_thread(void *a, void *b, void *c)
{
    while (1) {
        k_sem_take(&song_request, K_FOREVER);

        if (pwm_is_ready_dt(&buzzer)) {
            play_jingle_bells();
        }

        /* Tell the LED controller the song has ended */
        codeone_leds_christmas_song_finished();

        atomic_set(&song_busy, 0);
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

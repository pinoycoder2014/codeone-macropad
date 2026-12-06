
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/pwm.h>

#if DT_NODE_EXISTS(DT_NODELABEL(codeone_buzzer))

#define BUZZER_NODE DT_NODELABEL(codeone_buzzer)

static const struct pwm_dt_spec buzzer =
    PWM_DT_SPEC_GET(BUZZER_NODE);

static void play_note(uint32_t frequency, uint32_t duration)
{
    uint32_t period = PWM_HZ(frequency);

    pwm_set_dt(&buzzer, period, period / 2);
    k_sleep(K_MSEC(duration));

    pwm_set_dt(&buzzer, period, 0);
    k_sleep(K_MSEC(70));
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

static void buzzer_thread(void *a, void *b, void *c)
{
    if (!pwm_is_ready_dt(&buzzer)) {
        return;
    }

    k_sleep(K_MSEC(500));

    startup_chime();
}

K_THREAD_DEFINE(
    buzzer_thread_id,
    1024,
    buzzer_thread,
    NULL, NULL, NULL,
    5, 0, 0
);

#endif

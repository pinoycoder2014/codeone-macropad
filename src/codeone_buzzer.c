
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/pwm.h>

#if DT_NODE_EXISTS(DT_NODELABEL(codeone_buzzer))

#define BUZZER_NODE DT_NODELABEL(codeone_buzzer)

static const struct pwm_dt_spec buzzer =
    PWM_DT_SPEC_GET(BUZZER_NODE);

static void play_tone(uint32_t frequency, uint32_t duration_ms)
{
    uint32_t period = PWM_HZ(frequency);

    pwm_set_dt(&buzzer, period, period / 2);
    k_sleep(K_MSEC(duration_ms));

    pwm_set_dt(&buzzer, period, 0);
    k_sleep(K_MSEC(80));
}

static void buzzer_test_thread(void *a, void *b, void *c)
{
    if (!pwm_is_ready_dt(&buzzer)) {
        return;
    }

    while (1) {
        play_tone(2000, 250);
        play_tone(2700, 250);
        play_tone(3200, 400);

        k_sleep(K_SECONDS(2));
    }
}

K_THREAD_DEFINE(
    buzzer_test_thread_id,
    1024,
    buzzer_test_thread,
    NULL, NULL, NULL,
    5, 0, 0
);

#endif


#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/pwm.h>

#if DT_NODE_EXISTS(DT_NODELABEL(codeone_buzzer))

#define BUZZER_NODE DT_NODELABEL(codeone_buzzer)

static const struct pwm_dt_spec buzzer =
    PWM_DT_SPEC_GET(BUZZER_NODE);

static void buzzer_test_thread(void *a, void *b, void *c)
{
    if (!pwm_is_ready_dt(&buzzer)) {
        return;
    }

    while (1) {
        /* 2 kHz, 50% duty cycle */
        pwm_set_dt(&buzzer, PWM_HZ(2000), PWM_HZ(2000) / 2);

        k_sleep(K_SECONDS(2));

        /* Turn buzzer off */
        pwm_set_dt(&buzzer, PWM_HZ(2000), 0);

        k_sleep(K_SECONDS(1));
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

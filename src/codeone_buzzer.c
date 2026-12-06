
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <errno.h>

#if DT_NODE_EXISTS(DT_NODELABEL(codeone_buzzer))

#define BUZZER_NODE DT_NODELABEL(codeone_buzzer)

static const struct pwm_dt_spec buzzer =
    PWM_DT_SPEC_GET(BUZZER_NODE);

static int codeone_buzzer_startup(void)
{
    if (!pwm_is_ready_dt(&buzzer)) {
        return -ENODEV;
    }

    /* 2.7 kHz tone, 50% duty cycle */
    int ret = pwm_set_dt(
        &buzzer,
        PWM_HZ(2700),
        PWM_HZ(2700) / 2
    );

    if (ret < 0) {
        return ret;
    }

    k_sleep(K_MSEC(800));

    /* Stop buzzer */
    return pwm_set_dt(&buzzer, PWM_HZ(2700), 0);
}

SYS_INIT(codeone_buzzer_startup, APPLICATION, 90);

#endif

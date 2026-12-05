
#define DT_DRV_COMPAT codeone_behavior_shutdown

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/kernel.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include "codeone_leds.h"

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#define BUZZER_NODE DT_NODELABEL(codeone_buzzer)

#if DT_NODE_EXISTS(BUZZER_NODE)

static const struct pwm_dt_spec buzzer =
    PWM_DT_SPEC_GET(BUZZER_NODE);

static int codeone_shutdown_pressed(
    struct zmk_behavior_binding *binding,
    struct zmk_behavior_binding_event event)
{
    if (pwm_is_ready_dt(&buzzer)) {

        /* First tone: 2000 Hz */
        pwm_set_dt(
            &buzzer,
            PWM_HZ(2000),
            PWM_HZ(2000) / 2
        );

        k_msleep(150);
        pwm_set_dt(&buzzer, PWM_HZ(2000), 0);

        k_msleep(100);

        /* Second tone: 2600 Hz */
        pwm_set_dt(
            &buzzer,
            PWM_HZ(2600),
            PWM_HZ(2600) / 2
        );

        k_msleep(150);
        pwm_set_dt(&buzzer, PWM_HZ(2600), 0);
    }

    /* Toggle external LEDs instead of entering soft-off */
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

#endif
#endif

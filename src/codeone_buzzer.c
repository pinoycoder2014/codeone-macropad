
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
    k_sleep(K_MSEC(50));
}

static void rest(uint32_t duration)
{
    pwm_set_dt(&buzzer, PWM_HZ(3200), 0);
    k_sleep(K_MSEC(duration));
}

static void happy_birthday(void)
{
    // Happy Birthday - first phrase
    play_note(1568, 300);  // G6
    play_note(1568, 150);  // G6
    play_note(1760, 450);  // A6
    play_note(1568, 450);  // G6
    play_note(2093, 450);  // C7
    play_note(1976, 750);  // B6

    rest(150);

    // Second phrase
    play_note(1568, 300);  // G6
    play_note(1568, 150);  // G6
    play_note(1760, 450);  // A6
    play_note(1568, 450);  // G6
    play_note(2349, 450);  // D7
    play_note(2093, 750);  // C7

    rest(150);

    // Third phrase
    play_note(1568, 300);  // G6
    play_note(1568, 150);  // G6
    play_note(3136, 450);  // G7
    play_note(2637, 450);  // E7
    play_note(2093, 450);  // C7
    play_note(1976, 450);  // B6
    play_note(1760, 750);  // A6

    rest(150);

    // Final phrase
    play_note(2794, 300);  // F7
    play_note(2794, 150);  // F7
    play_note(2637, 450);  // E7
    play_note(2093, 450);  // C7
    play_note(2349, 450);  // D7
    play_note(2093, 900);  // C7
}

static void buzzer_thread(void *a, void *b, void *c)
{
    if (!pwm_is_ready_dt(&buzzer)) {
        return;
    }

    while (1) {
        happy_birthday();
        rest(3000);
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

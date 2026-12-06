
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>

#define BUZZER_PIN 11

static int buzzer_test(void)
{
    const struct device *gpio = DEVICE_DT_GET(DT_NODELABEL(gpio1));

    if (!device_is_ready(gpio)) {
        return -1;
    }

    gpio_pin_configure(gpio, BUZZER_PIN, GPIO_OUTPUT_INACTIVE);

    while (1) {
        for (int i = 0; i < 2700; i++) {
            gpio_pin_set(gpio, BUZZER_PIN, 1);
            k_busy_wait(185);

            gpio_pin_set(gpio, BUZZER_PIN, 0);
            k_busy_wait(185);
        }

        k_sleep(K_SECONDS(2));
    }

    return 0;
}

SYS_INIT(buzzer_test, APPLICATION, 90);

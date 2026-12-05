
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/init.h>
#include <zephyr/bluetooth/conn.h>

#define RED_LED_NODE DT_ALIAS(led0)
#define BLUE_LED_NODE DT_ALIAS(led2)

static const struct gpio_dt_spec red_led =
    GPIO_DT_SPEC_GET(RED_LED_NODE, gpios);

static const struct gpio_dt_spec blue_led =
    GPIO_DT_SPEC_GET(BLUE_LED_NODE, gpios);

static bool led_ready = false;

static void set_status_led(bool connected)
{
    if (!led_ready) {
        return;
    }

    /* Active-low LEDs: logical 1 means ON */
    gpio_pin_set_dt(&red_led, connected ? 0 : 1);
    gpio_pin_set_dt(&blue_led, connected ? 1 : 0);
}

static void connected(struct bt_conn *conn, uint8_t err)
{
    if (err == 0) {
        set_status_led(true);
    }
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
    set_status_led(false);
}

BT_CONN_CB_DEFINE(codeone_bt_callbacks) = {
    .connected = connected,
    .disconnected = disconnected,
};

static int codeone_status_led_init(void)
{
    if (!gpio_is_ready_dt(&red_led) ||
        !gpio_is_ready_dt(&blue_led)) {
        return -ENODEV;
    }

    gpio_pin_configure_dt(&red_led, GPIO_OUTPUT_INACTIVE);
    gpio_pin_configure_dt(&blue_led, GPIO_OUTPUT_INACTIVE);

    led_ready = true;

    /* Default startup color: RED */
    set_status_led(false);

    return 0;
}

SYS_INIT(codeone_status_led_init, APPLICATION, 90);

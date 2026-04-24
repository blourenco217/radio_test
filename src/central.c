/*
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include "conn_time_sync.h"
#include "raw_radio_link.h"

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

K_MSGQ_DEFINE(central_rx_msgq, sizeof(int32_t), 16, 4);

static const struct gpio_dt_spec rx_toggle_gpio =
	GPIO_DT_SPEC_GET_OR(DT_ALIAS(led0), gpios, {0});

static void central_rx_handler(int32_t value)
{
	if (value < 1 || value > 10) {
		return;
	}

	(void)k_msgq_put(&central_rx_msgq, &value, K_NO_WAIT);
}

void central_start(void)
{
	int err;

	bool rx_gpio_enabled = false;

	if (!device_is_ready(rx_toggle_gpio.port)) {
		printk("RX toggle GPIO not ready, continuing without GPIO toggle\n");
	} else {
		err = gpio_pin_configure_dt(&rx_toggle_gpio, GPIO_OUTPUT_INACTIVE);
		if (err) {
			printk("Failed to configure RX toggle GPIO: %d\n", err);
		} else {
			rx_gpio_enabled = true;
		}
	}


	err = raw_radio_init();
	if (err) {
		printk("Failed to initialize proprietary radio: %d\n", err);
		return;
	}

	err = raw_radio_start_rx(central_rx_handler);
	if (err) {
		printk("Failed to start RX: %d\n", err);
		return;
	}

	printk("Listening on proprietary radio channel %u\n", RAW_RADIO_CHANNEL);

	while (true) {
		int32_t value;

		if (k_msgq_get(&central_rx_msgq, &value, K_FOREVER) == 0) {
			if (rx_gpio_enabled) {
				gpio_pin_toggle_dt(&rx_toggle_gpio);
			}
			// printk("Received value: %d\n", value);
		}
	}
}

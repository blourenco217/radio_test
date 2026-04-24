/*
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include "conn_time_sync.h"
#include "raw_radio_link.h"

#include <zephyr/drivers/gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

static const struct gpio_dt_spec tx_toggle_gpio =
	GPIO_DT_SPEC_GET_OR(DT_ALIAS(led0), gpios, {0});

void peripheral_start(void)
{
	int err;
	bool tx_gpio_enabled = false;

	if (!device_is_ready(tx_toggle_gpio.port)) {
		printk("TX toggle GPIO not ready, continuing without GPIO toggle\n");
	} else {
		err = gpio_pin_configure_dt(&tx_toggle_gpio, GPIO_OUTPUT_INACTIVE);
		if (err) {
			printk("Failed to configure TX toggle GPIO: %d\n", err);
		} else {
			tx_gpio_enabled = true;
		}
	}

	err = raw_radio_init();
	if (err) {
		printk("Failed to initialize proprietary radio: %d\n", err);
		return;
	}

	printk("Starting burst in 1 second on proprietary radio channel %u\n",
	       RAW_RADIO_CHANNEL);
	k_sleep(K_SECONDS(1));

	for (int32_t value = 1; value <= 10; ++value) {
		err = raw_radio_send_int(value);
		if (err) {
			printk("Failed to send value %d: %d\n", value, err);
			return;
		}

		if (tx_gpio_enabled) {
			gpio_pin_toggle_dt(&tx_toggle_gpio);
		}

		printk("Sent value: %d\n", value);

		if (value < 10) {
			k_busy_wait(RAW_RADIO_SEND_INTERVAL_US);
		}
	}

	printk("Finished sending values 1 through 10\n");

	while (true) {

		for (int32_t value = 1; value <= 10; ++value) {
			err = raw_radio_send_int(value);
			if (err) {
				printk("Failed to send value %d: %d\n", value, err);
				return;
			}

			if (tx_gpio_enabled) {
				gpio_pin_toggle_dt(&tx_toggle_gpio);
			}

			// printk("Sent value: %d\n", value);

			if (value < 10) {
				// k_busy_wait(RAW_RADIO_SEND_INTERVAL_US);
				k_sleep(K_MSEC(RAW_RADIO_SEND_INTERVAL_US));
			}
		}
	}
}

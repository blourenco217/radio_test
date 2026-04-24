/*
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include "conn_time_sync.h"
#include "raw_radio_link.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

K_MSGQ_DEFINE(central_rx_msgq, sizeof(int32_t), 16, 4);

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
			printk("Received value: %d\n", value);
		}
	}
}

/*
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#include "raw_radio_link.h"

#include <stdbool.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>

#include <hal/nrf_radio.h>

#if defined(CONFIG_SOC_SERIES_NRF54HX)
#define RAW_RADIO_IRQn                    RADIO_0_IRQn
#define RAW_RADIO_EVENT_END               NRF_RADIO_EVENT_PHYEND
#define RAW_RADIO_INT_END_MASK            NRF_RADIO_INT_PHYEND_MASK
#define RAW_RADIO_SHORT_END_DISABLE_MASK  NRF_RADIO_SHORT_PHYEND_DISABLE_MASK
#elif defined(CONFIG_SOC_SERIES_NRF54LX)
#define RAW_RADIO_IRQn                    RADIO_0_IRQn
#define RAW_RADIO_EVENT_END               NRF_RADIO_EVENT_PHYEND
#define RAW_RADIO_INT_END_MASK            NRF_RADIO_INT_PHYEND_MASK
#define RAW_RADIO_SHORT_END_DISABLE_MASK  NRF_RADIO_SHORT_PHYEND_DISABLE_MASK
#else
#define RAW_RADIO_IRQn                    RADIO_IRQn
#define RAW_RADIO_EVENT_END               NRF_RADIO_EVENT_END
#define RAW_RADIO_INT_END_MASK            NRF_RADIO_INT_END_MASK
#define RAW_RADIO_SHORT_END_DISABLE_MASK  NRF_RADIO_SHORT_END_DISABLE_MASK
#endif

#define RAW_RADIO_ADDRESS_PREFIX 0xABU
#define RAW_RADIO_ADDRESS_BASE   0xABABABABUL

enum raw_radio_state {
	RAW_RADIO_STATE_IDLE,
	RAW_RADIO_STATE_RX,
	RAW_RADIO_STATE_TX,
};

static enum raw_radio_state radio_state = RAW_RADIO_STATE_IDLE;
static raw_radio_rx_handler_t rx_handler;
static bool radio_initialized;

static uint8_t tx_packet[1 + RAW_RADIO_PACKET_VALUE_SIZE];
static uint8_t rx_packet[1 + RAW_RADIO_PACKET_VALUE_SIZE];

static K_SEM_DEFINE(tx_done_sem, 0, 1);

static void radio_disable_blocking(void)
{
	nrf_radio_shorts_set(NRF_RADIO, 0);
	nrf_radio_int_disable(NRF_RADIO, ~0U);
	nrf_radio_event_clear(NRF_RADIO, RAW_RADIO_EVENT_END);
	nrf_radio_event_clear(NRF_RADIO, NRF_RADIO_EVENT_DISABLED);
	nrf_radio_task_trigger(NRF_RADIO, NRF_RADIO_TASK_DISABLE);

	while (!nrf_radio_event_check(NRF_RADIO, NRF_RADIO_EVENT_DISABLED)) {
	}

	nrf_radio_event_clear(NRF_RADIO, NRF_RADIO_EVENT_DISABLED);
}

static void radio_configure_common(void)
{
	nrf_radio_packet_conf_t packet_conf = {0};

#if defined(CONFIG_SOC_SERIES_NRF54HX) || defined(CONFIG_SOC_SERIES_NRF54LX)
	nrf_radio_fast_ramp_up_enable_set(NRF_RADIO, true);
#else
	nrf_radio_modecnf0_set(NRF_RADIO, true, RADIO_MODECNF0_DTX_Center);
#endif

	nrf_radio_mode_set(NRF_RADIO, NRF_RADIO_MODE_NRF_1MBIT);
	nrf_radio_frequency_set(NRF_RADIO, 2400 + RAW_RADIO_CHANNEL);
	nrf_radio_txpower_set(NRF_RADIO, NRF_RADIO_TXPOWER_0DBM);

	nrf_radio_crc_configure(NRF_RADIO, RADIO_CRCCNF_LEN_Disabled,
				NRF_RADIO_CRC_ADDR_INCLUDE, 0);

	nrf_radio_txaddress_set(NRF_RADIO, 0);
	nrf_radio_rxaddresses_set(NRF_RADIO, 1);
	nrf_radio_prefix0_set(NRF_RADIO, RAW_RADIO_ADDRESS_PREFIX);
	nrf_radio_base0_set(NRF_RADIO, RAW_RADIO_ADDRESS_BASE);
	nrf_radio_datawhiteiv_set(NRF_RADIO, RAW_RADIO_CHANNEL);

	packet_conf.lflen = 8;
	packet_conf.maxlen = RAW_RADIO_PACKET_VALUE_SIZE;
	packet_conf.statlen = 0;
	packet_conf.balen = 4;
	packet_conf.big_endian = true;
	packet_conf.whiteen = true;
	packet_conf.plen = NRF_RADIO_PREAMBLE_LENGTH_8BIT;

	nrf_radio_packet_configure(NRF_RADIO, &packet_conf);
}

static void raw_radio_isr(const void *unused)
{
	ARG_UNUSED(unused);

	if (!nrf_radio_event_check(NRF_RADIO, RAW_RADIO_EVENT_END)) {
		return;
	}

	nrf_radio_event_clear(NRF_RADIO, RAW_RADIO_EVENT_END);

	if (radio_state == RAW_RADIO_STATE_TX) {
		k_sem_give(&tx_done_sem);
		return;
	}

	if (radio_state == RAW_RADIO_STATE_RX && rx_handler != NULL &&
	    rx_packet[0] == RAW_RADIO_PACKET_VALUE_SIZE) {
		int32_t value = (int32_t)sys_get_le32(&rx_packet[1]);

		rx_handler(value);
	}
}

int raw_radio_init(void)
{
	if (radio_initialized) {
		return 0;
	}

	IRQ_CONNECT(RAW_RADIO_IRQn, IRQ_PRIO_LOWEST, raw_radio_isr, NULL, 0);
	irq_enable(RAW_RADIO_IRQn);

	radio_disable_blocking();
	radio_initialized = true;

	return 0;
}

int raw_radio_start_rx(raw_radio_rx_handler_t handler)
{
	if (handler == NULL) {
		return -EINVAL;
	}

	raw_radio_init();

	radio_disable_blocking();
	rx_handler = handler;
	radio_state = RAW_RADIO_STATE_RX;

	radio_configure_common();

	rx_packet[0] = 0;
	nrf_radio_packetptr_set(NRF_RADIO, rx_packet);
	nrf_radio_event_clear(NRF_RADIO, RAW_RADIO_EVENT_END);
	nrf_radio_int_enable(NRF_RADIO, RAW_RADIO_INT_END_MASK);
	nrf_radio_shorts_set(NRF_RADIO,
			     NRF_RADIO_SHORT_READY_START_MASK |
			     NRF_RADIO_SHORT_END_START_MASK);
	nrf_radio_task_trigger(NRF_RADIO, NRF_RADIO_TASK_RXEN);

	return 0;
}

int raw_radio_send_int(int32_t value)
{
	int err;

	raw_radio_init();

	radio_disable_blocking();
	radio_state = RAW_RADIO_STATE_TX;

	tx_packet[0] = RAW_RADIO_PACKET_VALUE_SIZE;
	sys_put_le32((uint32_t)value, &tx_packet[1]);

	radio_configure_common();

	nrf_radio_packetptr_set(NRF_RADIO, tx_packet);
	nrf_radio_event_clear(NRF_RADIO, RAW_RADIO_EVENT_END);
	nrf_radio_int_enable(NRF_RADIO, RAW_RADIO_INT_END_MASK);
	nrf_radio_shorts_set(NRF_RADIO,
			     NRF_RADIO_SHORT_READY_START_MASK |
			     RAW_RADIO_SHORT_END_DISABLE_MASK);
	k_sem_reset(&tx_done_sem);
	nrf_radio_task_trigger(NRF_RADIO, NRF_RADIO_TASK_TXEN);

	err = k_sem_take(&tx_done_sem, K_MSEC(10));
	if (err) {
		printk("Timed out waiting for TX to finish\n");
		return err;
	}

	while (!nrf_radio_event_check(NRF_RADIO, NRF_RADIO_EVENT_DISABLED)) {
	}

	nrf_radio_event_clear(NRF_RADIO, NRF_RADIO_EVENT_DISABLED);
	radio_state = RAW_RADIO_STATE_IDLE;

	return 0;
}

void raw_radio_stop(void)
{
	radio_state = RAW_RADIO_STATE_IDLE;
	rx_handler = NULL;
	radio_disable_blocking();
}

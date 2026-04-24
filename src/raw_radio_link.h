/*
 * SPDX-License-Identifier: LicenseRef-Nordic-5-Clause
 */

#ifndef RAW_RADIO_LINK_H_
#define RAW_RADIO_LINK_H_

#include <stdint.h>

#define RAW_RADIO_CHANNEL           7U
#define RAW_RADIO_PACKET_VALUE_SIZE 4U
#define RAW_RADIO_SEND_INTERVAL_US  1000U

typedef void (*raw_radio_rx_handler_t)(int32_t value);

int raw_radio_init(void);
int raw_radio_start_rx(raw_radio_rx_handler_t handler);
int raw_radio_send_int(int32_t value);
void raw_radio_stop(void);

#endif /* RAW_RADIO_LINK_H_ */

// SPDX-License-Identifier: MIT
#pragma once
/* Test controls of the host CST92xx device: the report it returns from
 * 0xD000 and the acknowledgements it received. One device, thread-unsafe. */
#include <stddef.h>
#include <stdint.h>
#include "xiaotai/port/err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The bytes the next reads of 0xD000 return (up to 16; the rest read 0). */
void xiaotai_cst92xx_host_report(const uint8_t *bytes, size_t size);
/* The next read or write fails with error, once. XIAOTAI_OK cancels. */
void xiaotai_cst92xx_host_fail(xiaotai_err_t error);
/* Reads and acknowledgements ({0xD0, 0x00, 0xAB}) since the device opened. */
unsigned xiaotai_cst92xx_host_reads(void);
unsigned xiaotai_cst92xx_host_acks(void);
/* Whether the device is open (between start and stop). */
int xiaotai_cst92xx_host_open(void);

#ifdef __cplusplus
}
#endif

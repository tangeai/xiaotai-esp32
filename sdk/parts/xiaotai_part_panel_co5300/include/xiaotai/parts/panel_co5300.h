// SPDX-License-Identifier: MIT
#pragma once
/* Parts library: the CO5300 AMOLED controller as a controller object for
 * xiaotai/parts/panel_spi.h. With xiaotai_panel_spi_config_t.quad the
 * controller frames every command for quad SPI itself. Its frame memory takes
 * areas that start on an even column and row and end on an odd one: the
 * display descriptor carries XIAOTAI_DISPLAY_EVEN_AREAS and
 * XIAOTAI_DISPLAY_EVEN_ROWS. The board gives the panel's initialization
 * sequence in xiaotai_panel_spi_config_t.init, or none for the library's. */
#include "xiaotai/parts/panel_spi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* [any] Static object. */
const xiaotai_panel_spi_controller_t *xiaotai_panel_co5300(void);

#ifdef __cplusplus
}
#endif

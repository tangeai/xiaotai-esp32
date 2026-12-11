// SPDX-License-Identifier: MIT
/* Host build: there is no launcher. start only checks its arguments, so board
 * tests can run; the network is the one a test sets. */
#include "xiaotai/parts/launcher.h"

#include <string.h>

static const xiaotai_launcher_config_t *s_config;
static char s_ssid[64], s_password[80];
static xiaotai_err_t s_result = XIAOTAI_ERR_NOT_FOUND;

xiaotai_err_t xiaotai_launcher_start(const xiaotai_launcher_config_t *config)
{
    if (!config || !config->store || (config->network_space && (!config->ssid_key || !config->password_key)))
        return XIAOTAI_ERR_INVALID_ARG;
    if (!s_config) s_config = config;
    return XIAOTAI_OK;
}

/* Host tests: the network the launcher keeps from now on; NULL ssid: none. */
void xiaotai_launcher_host_set_network(const char *ssid, const char *password, xiaotai_err_t result)
{
    memset(s_ssid, 0, sizeof(s_ssid));
    memset(s_password, 0, sizeof(s_password));
    if (ssid) strncpy(s_ssid, ssid, sizeof(s_ssid) - 1);
    if (password) strncpy(s_password, password, sizeof(s_password) - 1);
    s_result = ssid ? result : XIAOTAI_ERR_NOT_FOUND;
}

xiaotai_err_t xiaotai_launcher_network(void *self, char *ssid, size_t ssid_capacity, char *password,
                                       size_t password_capacity)
{
    (void)self;
    if (!ssid || !password || !ssid_capacity || !password_capacity) return XIAOTAI_ERR_INVALID_ARG;
    memset(ssid, 0, ssid_capacity);
    memset(password, 0, password_capacity);
    if (!s_config || !s_config->network_space) return XIAOTAI_ERR_NOT_FOUND;
    if (s_result != XIAOTAI_OK) return s_result;
    if (strlen(s_ssid) >= ssid_capacity || strlen(s_password) >= password_capacity) return XIAOTAI_ERR_INVALID_SIZE;
    memcpy(ssid, s_ssid, strlen(s_ssid));
    memcpy(password, s_password, strlen(s_password));
    return XIAOTAI_OK;
}

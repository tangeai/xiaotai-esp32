// SPDX-License-Identifier: MIT
/* The device profile's firmware_version and build_number
 * (xiaotai_platform_firmware_version): the server keeps only "X.Y.Z" and
 * ignores any other version text, so the firmware's own "X.Y.Z-rc.N" and
 * "X.Y.Z-dev" are sent as their X.Y.Z with a build number that orders the
 * builds of one version as the versions order (dev, rc.1, rc.2, release). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "xiaotai/platform.h"

static void split(const char *version, xiaotai_platform_version_t kind, const char *core, uint32_t build)
{
    char out[XIAOTAI_PLATFORM_VERSION_MAX];
    memset(out, 'x', sizeof(out));
    uint32_t number = 77U;
    const xiaotai_platform_version_t got = xiaotai_platform_firmware_version(version, out, sizeof(out), &number);
    if (got != kind) {
        fprintf(stderr, "%s: kind %d, expected %d\n", version ? version : "(null)", (int)got, (int)kind);
        assert(0);
    }
    if (kind != XIAOTAI_PLATFORM_VERSION_NONE) assert(!strcmp(out, core));
    else assert(out[0] == 'x');
    assert(number == (kind == XIAOTAI_PLATFORM_VERSION_BUILD ? build : 77U));
}

int main(void)
{
    /* What PROJECT_VER is between, for and after the releases. */
    split("0.5.4-dev", XIAOTAI_PLATFORM_VERSION_BUILD, "0.5.4", XIAOTAI_PLATFORM_BUILD_DEV);
    split("0.5.4-rc.1", XIAOTAI_PLATFORM_VERSION_BUILD, "0.5.4", 1U);
    split("0.5.4-rc.2", XIAOTAI_PLATFORM_VERSION_BUILD, "0.5.4", 2U);
    split("0.5.4-rc.999", XIAOTAI_PLATFORM_VERSION_BUILD, "0.5.4", 999U);
    split("0.5.4", XIAOTAI_PLATFORM_VERSION_BUILD, "0.5.4", XIAOTAI_PLATFORM_BUILD_RELEASE);
    split("10.0.12", XIAOTAI_PLATFORM_VERSION_BUILD, "10.0.12", XIAOTAI_PLATFORM_BUILD_RELEASE);
    assert(XIAOTAI_PLATFORM_BUILD_DEV < 1U && 999U < XIAOTAI_PLATFORM_BUILD_RELEASE);

    /* Another suffix keeps the version; the build number is not guessed. */
    split("1.2.3-beta.1", XIAOTAI_PLATFORM_VERSION_CORE, "1.2.3", 0);
    split("1.2.3+build.7", XIAOTAI_PLATFORM_VERSION_CORE, "1.2.3", 0);
    split("1.2.3-rc.0", XIAOTAI_PLATFORM_VERSION_CORE, "1.2.3", 0);
    split("1.2.3-rc.01", XIAOTAI_PLATFORM_VERSION_CORE, "1.2.3", 0);
    split("1.2.3-rc.1000", XIAOTAI_PLATFORM_VERSION_CORE, "1.2.3", 0);
    split("1.2.3-rc.2x", XIAOTAI_PLATFORM_VERSION_CORE, "1.2.3", 0);
    split("1.2.3-devel", XIAOTAI_PLATFORM_VERSION_CORE, "1.2.3", 0);

    /* Not X.Y.Z: the server would ignore it, so nothing is sent. */
    const char *const bad[] = {NULL, "", "host", "unknown", "1.2", "1.2.", "1..3", "01.2.3", "1.02.3", "1.2.03",
                               "v1.2.3", "1.2.3.4", "1.2.3x", " 1.2.3", "1.2.-3",
                               "1234567890.1234567890.1234567890"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); ++i) split(bad[i], XIAOTAI_PLATFORM_VERSION_NONE, "", 0);

    /* The core must fit the caller's buffer. */
    char small[5];
    uint32_t build = 0;
    assert(xiaotai_platform_firmware_version("1.2.3", small, sizeof(small), &build) == XIAOTAI_PLATFORM_VERSION_NONE);
    char six[6];
    assert(xiaotai_platform_firmware_version("1.2.3", six, sizeof(six), &build) == XIAOTAI_PLATFORM_VERSION_BUILD &&
           !strcmp(six, "1.2.3"));
    assert(xiaotai_platform_firmware_version("1.2.3", NULL, 8, &build) == XIAOTAI_PLATFORM_VERSION_NONE);
    assert(xiaotai_platform_firmware_version("1.2.3", six, sizeof(six), NULL) == XIAOTAI_PLATFORM_VERSION_NONE);
    puts("platform_profile_version: ok");
    return 0;
}

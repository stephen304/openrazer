// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone tests, no headset or kernel module required.
// cc -Wall -Wextra -Werror test_power.c -o test_power && ./test_power
#include <assert.h>
#include <linux/const.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef uint8_t u8;
typedef int64_t time64_t;
#define DIV_ROUND_UP __KERNEL_DIV_ROUND_UP
#include "../../../driver/razerkraken_v4.h"

static void test_sysfs_values(void)
{
    assert(kraken_v4_charge_level(-1) == -1);
    assert(kraken_v4_charge_level(43) == 110);
    for (int percent = 0; percent <= 100; percent++) {
        int raw = kraken_v4_charge_level(percent);

        assert(raw >= 0 && raw <= 255);
        // The daemon returns a double and the Python client truncates it.
        assert((int)((raw / 255.0) * 100) == percent);
    }
    assert(kraken_v4_charge_status(-1) == 0);
    assert(kraken_v4_charge_status(0) == 0);
    assert(kraken_v4_charge_status(1) == 1);
}

static void test_arrival_order(void)
{
    struct kraken_v4_reading status = { .pending = true };

    // A newer push must win even if the reader has not resumed yet.
    assert(kraken_v4_update_reading(&status, KRAKEN_V4_REPLY, 1, 10));
    assert(!status.pending && status.value == 1);
    assert(!kraken_v4_update_reading(&status, KRAKEN_V4_NOTIFICATION, 0, 11));
    assert(status.value == 0 && status.expires == 11 + KRAKEN_V4_CACHE_SECONDS);

    // An unsolicited reply cannot change the cache or extend its lifetime.
    assert(!kraken_v4_update_reading(&status, KRAKEN_V4_REPLY, 1, 12));
    assert(status.value == 0 && status.expires == 11 + KRAKEN_V4_CACHE_SECONDS);

    // A push before the reply refreshes the value without completing the read.
    status.pending = true;
    assert(!kraken_v4_update_reading(&status, KRAKEN_V4_NOTIFICATION, 1, 30));
    assert(status.pending && status.value == 1);
    assert(kraken_v4_update_reading(&status, KRAKEN_V4_REPLY, 0, 31));
    assert(!status.pending && status.value == 0);
    assert(status.expires == 31 + KRAKEN_V4_CACHE_SECONDS);
}

static void test_packets(void)
{
    // Captured HyperSpeed packets from Sapd/HeadsetControl#587.
    const u8 level_query[64] = { 2, 0, 0x60, 0, 0, 0, 4, 0, 0, 0x80, 0x21, [62] = 0xC7 };
    const u8 status_query[64] = { 2, 0, 0x60, 0, 0, 0, 4, 0, 0, 0x80, 0x2A, [62] = 0xCC };
    u8 level[64] = { 2, 2, 0x60, 0, 0, 0, 5, 0, 0x80, 0x80, 0x21, 1, 1, 44, [62] = 0x6A };
    u8 status[64] = { 2, 2, 0x60, 0, 0, 0, 5, 0, 0x80, 0x80, 0x2A, 1, 1, 0, [62] = 0x4D };
    u8 push[64] = { 2, 0x0A, 0x60, 0x4E, 0, 0, 5, 0, 0x80, 0x80, 0x2A, 2, 1, 1, [62] = 0x09 };
    u8 request[64];

    kraken_v4_power_request(request, KRAKEN_V4_CHARGE_LEVEL);
    assert(!memcmp(request, level_query, sizeof(request)));
    kraken_v4_power_request(request, KRAKEN_V4_CHARGE_STATUS);
    assert(!memcmp(request, status_query, sizeof(request)));

    assert(kraken_v4_power_report(level, 64) == KRAKEN_V4_REPLY);
    assert(kraken_v4_power_report(status, 64) == KRAKEN_V4_REPLY);
    assert(kraken_v4_power_report(push, 64) == KRAKEN_V4_NOTIFICATION);
    assert(kraken_v4_power_report(level, 63) == KRAKEN_V4_IGNORE);
    level[62] ^= 0x02; // Including the report ID in a reply checksum is wrong.
    assert(kraken_v4_power_report(level, 64) == KRAKEN_V4_IGNORE);

    level[13] = 101;
    level[62] = kraken_v4_checksum(level, 1);
    assert(kraken_v4_power_report(level, 64) == KRAKEN_V4_IGNORE);
    status[13] = 0xFF;
    status[62] = kraken_v4_checksum(status, 1);
    assert(kraken_v4_power_report(status, 64) == KRAKEN_V4_IGNORE);
    push[11] = 1;
    push[62] = kraken_v4_checksum(push, 1);
    assert(kraken_v4_power_report(push, 64) == KRAKEN_V4_IGNORE);
}

int main(void)
{
    test_packets();
    test_arrival_order();
    test_sysfs_values();
    return 0;
}

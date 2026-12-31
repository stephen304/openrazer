/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef RAZERKRAKEN_V4_H
#define RAZERKRAKEN_V4_H

/*
 * Kraken V4 HyperSpeed (056c). Framing: CalcProgrammer1, OpenRazer #2298.
 * Battery commands and capture: desdelinux, Sapd/HeadsetControl#587.
 * Byte offsets include the report ID. Only requests include it in the XOR.
 */
#define KRAKEN_V4_REPORT_ID 0x02
#define KRAKEN_V4_REPORT_SIZE 64
#define KRAKEN_V4_CHECKSUM_OFFSET (KRAKEN_V4_REPORT_SIZE - 2)
#define KRAKEN_V4_TRANSACTION 0x60
#define KRAKEN_V4_WIRELESS 0x80
#define KRAKEN_V4_CHARGE_LEVEL 0x21
#define KRAKEN_V4_CHARGE_STATUS 0x2A
#define KRAKEN_V4_CACHE_SECONDS 10

static inline u8 kraken_v4_checksum(const u8 *data, unsigned int start)
{
    u8 checksum = 0;
    unsigned int i;

    for (i = start; i < KRAKEN_V4_CHECKSUM_OFFSET; i++)
        checksum ^= data[i];
    return checksum;
}

static inline void kraken_v4_power_request(u8 *data, u8 command)
{
    memset(data, 0, KRAKEN_V4_REPORT_SIZE);
    data[0] = KRAKEN_V4_REPORT_ID;
    data[2] = KRAKEN_V4_TRANSACTION;
    data[6] = 0x04;
    data[9] = KRAKEN_V4_WIRELESS;
    data[10] = command;
    data[KRAKEN_V4_CHECKSUM_OFFSET] = kraken_v4_checksum(data, 0);
}

enum kraken_v4_report_kind {
    KRAKEN_V4_IGNORE,
    KRAKEN_V4_REPLY,
    KRAKEN_V4_NOTIFICATION,
};

static inline enum kraken_v4_report_kind kraken_v4_power_report(const u8 *data, int size)
{
    static const u8 header[] = { 0x00, 0x00, 0x05, 0x00, 0x80, KRAKEN_V4_WIRELESS };

    if (size != KRAKEN_V4_REPORT_SIZE || data[0] != KRAKEN_V4_REPORT_ID ||
            data[2] != KRAKEN_V4_TRANSACTION || memcmp(data + 4, header, sizeof(header)) ||
            data[12] != 1 || data[KRAKEN_V4_CHECKSUM_OFFSET] != kraken_v4_checksum(data, 1))
        return KRAKEN_V4_IGNORE;

    if (!((data[10] == KRAKEN_V4_CHARGE_LEVEL && data[13] <= 100) ||
            (data[10] == KRAKEN_V4_CHARGE_STATUS && data[13] <= 1)))
        return KRAKEN_V4_IGNORE;

    if (data[1] == 0x02 && data[3] == 0 && data[11] == 0x01)
        return KRAKEN_V4_REPLY;
    // Byte 3 is a rolling counter on unsolicited notifications.
    if (data[1] == 0x0A && data[11] == 0x02)
        return KRAKEN_V4_NOTIFICATION;
    return KRAKEN_V4_IGNORE;
}

struct kraken_v4_reading {
    time64_t expires;
    int value;
    bool pending;
};

// Publish in arrival order under the caller's lock. Only the matching
// reply wakes the reader, even if a newer notification arrives before it runs.
static inline bool kraken_v4_update_reading(struct kraken_v4_reading *reading,
        enum kraken_v4_report_kind kind, u8 value, time64_t now)
{
    bool matched = kind == KRAKEN_V4_REPLY && reading->pending;

    if (!matched && kind != KRAKEN_V4_NOTIFICATION)
        return false;

    reading->value = value;
    reading->expires = now + KRAKEN_V4_CACHE_SECONDS;
    if (matched)
        reading->pending = false;
    return matched;
}

static inline int kraken_v4_charge_level(int percent)
{
    // Round up so the client's integer truncation recovers the original percent.
    return percent < 0 ? -1 : DIV_ROUND_UP(percent * 255, 100);
}

static inline int kraken_v4_charge_status(int status)
{
    // Only charge_level has an unavailable sentinel. The daemon expects 0 or 1 here.
    return status == 1;
}

#endif

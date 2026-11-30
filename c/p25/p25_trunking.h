/*
 * P25 Phase 1 control-channel messages used for receive-only call following.
 */
#ifndef P25_TRUNKING_H
#define P25_TRUNKING_H

#include <stdint.h>

#include "p25_tsbk.h"

typedef struct {
    uint64_t base_hz;
    uint32_t spacing_hz;
    uint8_t valid;
} p25_band_plan_entry;

typedef struct {
    p25_band_plan_entry channel[16];
} p25_band_plan;

typedef struct {
    uint8_t channel_id;
    uint16_t channel_number;
    uint16_t group_id;
    uint32_t source_id;
    uint8_t service_options;
} p25_group_grant;

void p25_band_plan_reset(p25_band_plan *plan);
/* Adds standard FDMA IDEN_UP / IDEN_UP_VU entries; rejects other or invalid blocks. */
int p25_band_plan_update(p25_band_plan *plan, const p25_tsbk *block);
/* Resolves a channel identifier to its downlink frequency in Hz. */
int p25_band_plan_frequency(const p25_band_plan *plan, uint8_t channel_id, uint16_t channel_number,
                            uint64_t *frequency_hz);
/* Parses group voice grant / update TSBKs into up to two grants; returns the count. */
int p25_group_grants(const p25_tsbk *block, p25_group_grant grants[2]);
/* P25 trunk following accepts only a nonzero grant for the selected channel target. */
int p25_group_grant_matches_target(const p25_group_grant *grant, uint16_t target_group_id);

#endif

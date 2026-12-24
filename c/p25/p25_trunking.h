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

/* An RFSS / network / adjacent-site status broadcast (standard TSBK, MFID 0x00), used for multisite following. */
typedef struct {
    uint16_t system_id;     /* 12 bits; RFSS_STS_BCAST / NET_STS_BCAST */
    uint32_t wacn;          /* 20 bits; NET_STS_BCAST only (0 elsewhere) */
    uint8_t rfss;           /* RFSS id */
    uint8_t site;           /* Site id */
    uint8_t channel_id;     /* the site's downlink channel identifier: high 4 bits */
    uint16_t channel_number; /* ... low 12 bits */
} p25_site_status_t;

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
/* Parses RFSS_STS_BCAST (0x3A), NET_STS_BCAST (0x3B) and ADJ_STS_BCAST (0x3C); returns the opcode, 0 otherwise.
   RFSS_STS_BCAST carries the RFSS/Site identity and the control-channel identifier; NET_STS_BCAST the WACN and
   system id; ADJ_STS_BCAST the neighbour site's RFSS/Site and downlink-channel identifier. */
int p25_site_status(const p25_tsbk *block, p25_site_status_t *out);
/* The same status broadcasts as Alternate Multi-Block Trunking Control (AMBTC), sent on a PDU with the opcode in the
   header's last six bits (byte 7) and the site fields spread between the header and data block 0 (TIA-102.BAAA-A).
   Returns the opcode, 0 otherwise. */
int p25_ambtc_site(const uint8_t header[12], const uint8_t data[12], p25_site_status_t *out);

#endif

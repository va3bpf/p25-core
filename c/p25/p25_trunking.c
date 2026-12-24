/*
 * P25 Phase 1 control-channel fields (TIA-102.AABF).
 */
#include <string.h>

#include "p25_trunking.h"

void p25_band_plan_reset(p25_band_plan *plan)
{
    memset(plan, 0, sizeof(*plan));
}

int p25_band_plan_update(p25_band_plan *plan, const p25_tsbk *block)
{
    if (!block->ok || block->p || block->mfid != 0 ||
        ((block->opcode != 0x3D) && (block->opcode != 0x34))) {
        return 0;
    }

    const uint8_t *p = block->payload;
    uint8_t id = p[0] >> 4;
    uint16_t step = (uint16_t)(((p[2] & 0x03) << 8) | p[3]);
    uint32_t base_5hz = ((uint32_t)p[4] << 24) | ((uint32_t)p[5] << 16) | ((uint32_t)p[6] << 8) | p[7];
    p25_band_plan_entry *entry = &plan->channel[id];
    entry->base_hz = (uint64_t)base_5hz * 5;
    entry->spacing_hz = (uint32_t)step * 125;
    entry->valid = (entry->base_hz != 0) && (entry->spacing_hz != 0);
    return entry->valid;
}

int p25_band_plan_frequency(const p25_band_plan *plan, uint8_t channel_id, uint16_t channel_number,
                            uint64_t *frequency_hz)
{
    if ((channel_id >= 16) || (channel_number > 0x0FFF) || !plan->channel[channel_id].valid) {
        return 0;
    }
    const p25_band_plan_entry *entry = &plan->channel[channel_id];
    uint64_t offset = (uint64_t)entry->spacing_hz * channel_number;
    if (entry->base_hz > UINT64_MAX - offset) {
        return 0;
    }
    *frequency_hz = entry->base_hz + offset;
    return 1;
}

static void parse_channel(uint16_t field, p25_group_grant *grant)
{
    grant->channel_id = (uint8_t)(field >> 12);
    grant->channel_number = field & 0x0FFF;
}

int p25_group_grants(const p25_tsbk *block, p25_group_grant grants[2])
{
    memset(grants, 0, 2 * sizeof(*grants));
    if (!block->ok || block->p || block->mfid != 0) {
        return 0;
    }

    const uint8_t *p = block->payload;
    switch (block->opcode) {
    case 0x00: { /* GRP_V_CH_GRANT */
        parse_channel((uint16_t)(((uint16_t)p[1] << 8) | p[2]), &grants[0]);
        grants[0].service_options = p[0];
        grants[0].group_id = (uint16_t)(((uint16_t)p[3] << 8) | p[4]);
        grants[0].source_id = ((uint32_t)p[5] << 16) | ((uint32_t)p[6] << 8) | p[7];
        return 1;
    }
    case 0x02: /* GRP_V_CH_GRANT_UPDT */
        parse_channel((uint16_t)(((uint16_t)p[0] << 8) | p[1]), &grants[0]);
        grants[0].group_id = (uint16_t)(((uint16_t)p[2] << 8) | p[3]);
        parse_channel((uint16_t)(((uint16_t)p[4] << 8) | p[5]), &grants[1]);
        grants[1].group_id = (uint16_t)(((uint16_t)p[6] << 8) | p[7]);
        return 2;
    case 0x03: /* GRP_V_CH_GRANT_UPDT_EXP */
        grants[0].service_options = p[0];
        parse_channel((uint16_t)(((uint16_t)p[2] << 8) | p[3]), &grants[0]);
        grants[0].group_id = (uint16_t)(((uint16_t)p[6] << 8) | p[7]);
        return 1;
    default:
        return 0;
    }
}

int p25_group_grant_matches_target(const p25_group_grant *grant, uint16_t target_group_id)
{
    return (grant->group_id != 0) && (grant->group_id == target_group_id);
}

static void parse_site_channel(uint16_t field, p25_site_status_t *out)
{
    out->channel_id = (uint8_t)(field >> 12);
    out->channel_number = field & 0x0FFF;
}

int p25_site_status(const p25_tsbk *block, p25_site_status_t *out)
{
    if (!block->ok || block->p || (block->mfid != 0) || (out == NULL)) {
        return 0;
    }

    memset(out, 0, sizeof(*out));

    const uint8_t *p = block->payload;
    switch (block->opcode) {
    case 0x3A: /* RFSS_STS_BCAST */
        out->system_id = (uint16_t)(((p[1] & 0x0F) << 8) | p[2]);
        out->rfss = p[3];
        out->site = p[4];
        parse_site_channel((uint16_t)(((uint16_t)p[5] << 8) | p[6]), out);
        return 0x3A;
    case 0x3B: /* NET_STS_BCAST */
        out->wacn = ((uint32_t)p[1] << 12) | ((uint32_t)p[2] << 4) | (p[3] >> 4);
        out->system_id = (uint16_t)(((p[3] & 0x0F) << 8) | p[4]);
        parse_site_channel((uint16_t)(((uint16_t)p[5] << 8) | p[6]), out);
        return 0x3B;
    case 0x3C: /* ADJ_STS_BCAST */
        out->rfss = p[3];
        out->site = p[4];
        parse_site_channel((uint16_t)(((uint16_t)p[5] << 8) | p[6]), out);
        return 0x3C;
    default:
        return 0;
    }
}

/* AMBTC (Alternate Multi-Block Trunking Control): the same RFSS / NET / ADJ status broadcasts, but on a PDU. The
   opcode is the header's last six bits (byte 7); the site fields are spread between the header and data block 0.
   Field positions taken from sdrtrunk's pdu/ambtc/osp parsers (TIA-102.BAAA-A). */
int p25_ambtc_site(const uint8_t header[12], const uint8_t data[12], p25_site_status_t *out)
{
    if ((header == NULL) || (data == NULL) || (out == NULL)) {
        return 0;
    }

    memset(out, 0, sizeof(*out));

    const uint8_t opcode = header[7] & 0x3F;
    /* The system id is in the header (bits 36..47): byte 4 low nibble + byte 5. */
    switch (opcode) {
    case 0x3A: /* RFSS_STS_BCAST: RFSS / Site / channel are in data block 0 */
        out->system_id = (uint16_t)(((uint16_t)(header[4] & 0x0F) << 8) | header[5]);
        out->rfss = data[0];
        out->site = data[1];
        out->channel_id = data[2] >> 4;
        out->channel_number = (uint16_t)(((uint16_t)(data[2] & 0x0F) << 8) | data[3]);
        return 0x3A;
    case 0x3B: /* NET_STS_BCAST: WACN / channel in data block 0, system id in the header */
        out->wacn = ((uint32_t)data[0] << 12) | ((uint32_t)data[1] << 4) | (data[2] >> 4);
        out->system_id = (uint16_t)(((uint16_t)(header[4] & 0x0F) << 8) | header[5]);
        out->channel_id = data[3] >> 4;
        out->channel_number = (uint16_t)(((uint16_t)(data[3] & 0x0F) << 8) | data[4]);
        return 0x3B;
    case 0x3C: /* ADJ_STS_BCAST: RFSS / Site in the header (bytes 8, 9), channel in data block 0 */
        out->system_id = (uint16_t)(((uint16_t)(header[4] & 0x0F) << 8) | header[5]);
        out->rfss = header[8];
        out->site = header[9];
        out->channel_id = data[0] >> 4;
        out->channel_number = (uint16_t)(((uint16_t)(data[0] & 0x0F) << 8) | data[1]);
        return 0x3C;
    default:
        return 0;
    }
}

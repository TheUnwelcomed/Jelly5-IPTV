/*
 * Jelly5 — Jellyfin for PS5
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What an H.264 access unit (Annex B) and its sequence parameter set say about
 * the picture: kept apart from evo_vdec_native.c so that a host test can run
 * it (app/tests/host/avcsps.sh).
 *
 * JELLY5_PICSIZE_V1: the hardware decoder reports the coded picture (1920x1088
 * for 1080p, H.264 codes whole 16-row macroblocks) and no crop. The shown size
 * came from the demuxer's probe, so a channel whose first 1.5 s held no SPS
 * (Cooking Channel, 2026-11-30: "unspecified size") showed 1920x1088: 8 rows
 * of padding at the bottom and the picture squeezed. And a channel that
 * changes size as it airs (Cartoon Network: 768x432 and 1920x1080) would have
 * been cut to the size it opened at. The SPS that comes with every keyframe
 * says both sizes; this reads them (ITU-T H.264 7.3.2.1.1 and 7.4.2.1.1).
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* RBSP bits: skips emulation prevention bytes (00 00 03), reads past the end
 * as zeros and says so (over). */
typedef struct {
    const uint8_t *p;
    int n, byte, bit, zeros, over;
} evo_avc_bits;

static inline int evo_avc_bit(evo_avc_bits *b)
{
    if (b->byte >= b->n) {
        b->over = 1;
        return 0;
    }
    if (b->bit == 0 && b->zeros >= 2 && b->p[b->byte] == 3) {
        b->byte++;
        b->zeros = 0;
        if (b->byte >= b->n) {
            b->over = 1;
            return 0;
        }
    }
    const int v = (b->p[b->byte] >> (7 - b->bit)) & 1;
    if (++b->bit == 8) {
        b->zeros = b->p[b->byte] == 0 ? b->zeros + 1 : 0;
        b->bit = 0;
        b->byte++;
    }
    return v;
}

static inline unsigned evo_avc_u(evo_avc_bits *b, int n)
{
    unsigned v = 0;
    while (n-- > 0)
        v = (v << 1) | (unsigned)evo_avc_bit(b);
    return v;
}

static inline unsigned evo_avc_ue(evo_avc_bits *b)
{
    int lz = 0;
    while (lz < 31 && !evo_avc_bit(b) && !b->over)
        lz++;
    if (lz >= 31) {
        b->over = 1;
        return 0;
    }
    return ((1u << lz) - 1) + evo_avc_u(b, lz);
}

static inline int evo_avc_se(evo_avc_bits *b)
{
    const unsigned k = evo_avc_ue(b);
    return (k & 1) ? (int)((k + 1) / 2) : -(int)(k / 2);
}

typedef struct {
    uint32_t coded_w, coded_h;   /* whole macroblocks: 1920x1088 */
    uint32_t shown_w, shown_h;   /* after the crop: 1920x1080 */
} evo_avc_size;

/*
 * The SPS's payload, after its one-byte NAL header. Returns 1 with *out filled,
 * 0 when it does not read as one (cut short, out of range).
 */
static inline int evo_avc_sps_size(const uint8_t *payload, int len, evo_avc_size *out)
{
    evo_avc_bits b = { payload, len, 0, 0, 0, 0 };
    const unsigned profile = evo_avc_u(&b, 8);
    evo_avc_u(&b, 16);                       /* constraint flags, level */
    if (evo_avc_ue(&b) > 31)                 /* seq_parameter_set_id */
        return 0;
    unsigned chroma = 1, separate = 0;       /* 4:2:0 unless said */
    if (profile == 100 || profile == 110 || profile == 122 || profile == 244 || profile == 44 ||
        profile == 83 || profile == 86 || profile == 118 || profile == 128 || profile == 138 ||
        profile == 139 || profile == 134 || profile == 135) {
        chroma = evo_avc_ue(&b);
        if (chroma > 3)
            return 0;
        if (chroma == 3)
            separate = evo_avc_u(&b, 1);
        evo_avc_ue(&b);                      /* bit_depth_luma_minus8 */
        evo_avc_ue(&b);                      /* bit_depth_chroma_minus8 */
        evo_avc_u(&b, 1);                    /* qpprime_y_zero_transform_bypass */
        if (evo_avc_u(&b, 1)) {              /* seq_scaling_matrix_present */
            const int lists = chroma != 3 ? 8 : 12;
            for (int i = 0; i < lists && !b.over; i++) {
                if (!evo_avc_u(&b, 1))
                    continue;
                const int size = i < 6 ? 16 : 64;
                int last = 8, next = 8;
                for (int j = 0; j < size && next != 0 && !b.over; j++) {
                    next = (last + evo_avc_se(&b) + 256) % 256;
                    if (next != 0)
                        last = next;
                }
            }
        }
    }
    if (evo_avc_ue(&b) > 12)                 /* log2_max_frame_num_minus4 */
        return 0;
    const unsigned poc = evo_avc_ue(&b);
    if (poc == 0) {
        if (evo_avc_ue(&b) > 12)             /* log2_max_pic_order_cnt_lsb_minus4 */
            return 0;
    } else if (poc == 1) {
        evo_avc_u(&b, 1);
        evo_avc_se(&b);
        evo_avc_se(&b);
        const unsigned cycle = evo_avc_ue(&b);
        if (cycle > 255)
            return 0;
        for (unsigned i = 0; i < cycle && !b.over; i++)
            evo_avc_se(&b);
    } else if (poc != 2) {
        return 0;
    }
    evo_avc_ue(&b);                          /* max_num_ref_frames */
    evo_avc_u(&b, 1);                        /* gaps_in_frame_num_value_allowed */
    const unsigned wmbs = evo_avc_ue(&b) + 1;
    const unsigned hmap = evo_avc_ue(&b) + 1;
    const unsigned frame_mbs_only = evo_avc_u(&b, 1);
    if (!frame_mbs_only)
        evo_avc_u(&b, 1);                    /* mb_adaptive_frame_field */
    evo_avc_u(&b, 1);                        /* direct_8x8_inference */
    unsigned cl = 0, cr = 0, ct = 0, cb = 0;
    if (evo_avc_u(&b, 1)) {                  /* frame_cropping */
        cl = evo_avc_ue(&b);
        cr = evo_avc_ue(&b);
        ct = evo_avc_ue(&b);
        cb = evo_avc_ue(&b);
    }
    if (b.over || wmbs > 512 || hmap > 512)  /* past the end: not trusted; 8192 at most */
        return 0;
    const uint32_t w = wmbs * 16u;
    const uint32_t h = (2u - frame_mbs_only) * hmap * 16u;
    /* the crop's units (7.4.2.1.1): ChromaArrayType 0 counts luma samples */
    const unsigned type = separate ? 0 : chroma;
    const unsigned ux = type == 0 ? 1 : (type == 3 ? 1 : 2);
    const unsigned uy = (type == 0 ? 1 : (type == 1 ? 2 : 1)) * (2 - frame_mbs_only);
    if ((uint64_t)(cl + cr) * ux >= w || (uint64_t)(ct + cb) * uy >= h)
        return 0;
    out->coded_w = w;
    out->coded_h = h;
    out->shown_w = w - (cl + cr) * ux;
    out->shown_h = h - (ct + cb) * uy;
    return 1;
}

/*
 * An access unit's first picture NAL type (1 to 5, 5 an IDR), or -1 when it
 * has none; *sps, *sps_len: the last SPS before it (its payload, after the NAL
 * header), NULL when there is none.
 */
static inline int evo_avc_au_scan(const uint8_t *au, int size, const uint8_t **sps, int *sps_len)
{
    const uint8_t *cur = 0;
    int cur_type = -1;
    *sps = 0;
    *sps_len = 0;
    for (int i = 0; i + 3 < size; i++) {
        if (au[i] != 0 || au[i + 1] != 0)
            continue;
        int pl;
        if (au[i + 2] == 1)
            pl = i + 3;
        else if (au[i + 2] == 0 && au[i + 3] == 1)
            pl = i + 4;
        else
            continue;
        if (pl >= size)
            break;
        if (cur && cur_type == 7) {          /* the NAL before this start code ends here */
            *sps = cur;
            *sps_len = (int)(au + i - cur);
        }
        const int type = au[pl] & 0x1f;
        if (type >= 1 && type <= 5)
            return type;
        cur = au + pl + 1;
        cur_type = type;
        i = pl;
    }
    if (cur && cur_type == 7) {
        *sps = cur;
        *sps_len = (int)(au + size - cur);
    }
    return -1;
}

#ifdef __cplusplus
}
#endif

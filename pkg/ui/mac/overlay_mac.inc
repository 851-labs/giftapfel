// The layer over the native panes is drawn only when it looks different. Included by metal_mac.m.
//
// It holds a toolbar and a composer that mostly stay as they are while the transcript moves under them.
// A frame that leaves it alone takes no surface, which is as large as the window, and draws one layer less.

// How many frames in a row leave the layer alone before its spare surfaces go.
enum { OVERLAY_SPARE_FRAMES = 30 };

typedef struct { uint64_t hash; } FrameSum;

static void sum_add(FrameSum *s, const void *bytes, size_t len) {
    const uint8_t *at = bytes;
    uint64_t h = s->hash;
    for (; len >= 8u; len -= 8u, at += 8u) {
        uint64_t word;
        memcpy(&word, at, 8u);
        h = (h ^ word) * 0x9E3779B97F4A7C15uLL;
        h ^= h >> 32;
    }
    uint64_t rest = len;
    memcpy(&rest, at, len);
    h = (h ^ rest) * 0x9E3779B97F4A7C15uLL;
    s->hash = h ^ (h >> 32);
}

// What the clip in `ix` cuts, not where it lies: its number changes with what comes before it. Letters and symbols
// have their soft edge and their kind of ink above the number.
static void sum_add_clip(FrameSum *s, const InstanceBuffer *clips, uint32_t ix) {
    uint32_t at = ix & 0xFFFFu, marks = ix & ~0xFFFFu;
    if (at >= clips->capacity) { sum_add(s, &ix, sizeof(ix)); return; }
    sum_add(s, &((const ClipRect *)clips->items)[at], sizeof(ClipRect));
    sum_add(s, &marks, sizeof(marks));
}

static void overlay_add_glyphs(FrameSum *s, const GlyphInst *g, uint32_t n, const InstanceBuffer *clips) {
    for (uint32_t i = 0; i < n; i++) {
        GlyphInst one = g[i];
        one.clip_ix = 0u;
        sum_add(s, &one, sizeof(one));
        sum_add_clip(s, clips, g[i].clip_ix);
    }
}

// A number for all that the overlay of `f` shows, or 0 when something in it can change by itself.
static uint64_t overlay_key(UiMetal *m, const UiLastFrame *f, uint32_t clip_n) {
    if (f->ov_i_count || m->materials.any || m->icon_atlas_prev) return 0u;
    if (m->atlas_needs_clear || m->color_atlas_needs_clear) return 0u;
    const InstanceSlot *slot = &m->slots[f->ri];
    const InstanceBuffer *clips = &slot->clips;
    (void)clip_n;
    FrameSum s = { 1u };
    sum_add(&s, &m->shader_reload_gen, sizeof(m->shader_reload_gen));
    sum_add(&s, &f->uniforms, offsetof(FrameUniforms, frame_ix));
    const uint32_t counts[] = {
        f->ov_q_count, f->ov_t_count, f->ov_s_count, f->ov_ic_count, f->ov_g_count, f->ov_max_band,
    };
    sum_add(&s, counts, sizeof(counts));
    for (uint32_t i = 0; i < f->ov_q_count; i++) {
        QuadInst q = ((const QuadInst *)slot->quads.items)[f->ov_q_start + i];
        if (q.flags & UI_FLAG_CLIP_INDEX) {
            sum_add_clip(&s, clips, q.flags >> 16u);
            q.flags &= 0xFFFFu;
        }
        sum_add(&s, &q, sizeof(q));
    }
    for (uint32_t i = 0; i < f->ov_t_count; i++) {
        TriInst t = ((const TriInst *)slot->tris.items)[f->base_t_count + i];
        sum_add_clip(&s, clips, t.meta[0]);
        t.meta[0] = 0u;
        sum_add(&s, &t, sizeof(t));
    }
    for (uint32_t i = 0; i < f->ov_s_count; i++) {
        StrokeInst t = ((const StrokeInst *)slot->strokes.items)[f->ov_s_start + i];
        sum_add_clip(&s, clips, t.meta[0]);
        t.meta[0] = 0u;
        sum_add(&s, &t, sizeof(t));
    }
    overlay_add_glyphs(&s, (const GlyphInst *)slot->icons.items + f->ov_ic_start, f->ov_ic_count, clips);
    overlay_add_glyphs(&s, (const GlyphInst *)slot->glyphs.items + f->ov_g_start, f->ov_g_count, clips);
    sum_add(&s, glyph_textures(&slot->glyphs) + f->ov_g_start, f->ov_g_count * sizeof(uint16_t));
    if (f->ov_max_band) {
        sum_add(&s, slot->ov_bands.icons.count, sizeof(slot->ov_bands.icons.count));
        sum_add(&s, slot->ov_bands.glyphs.count, sizeof(slot->ov_bands.glyphs.count));
    }
    return s.hash ? s.hash : 1u;
}

// Whether the layer already shows `key`, so that this frame can leave it alone.
static bool overlay_stays(UiMetal *m, uint64_t key) {
    const UiLayerRing *r = &m->overlay_ring;
    bool shows = r->layer.superlayer == m->overlay_layer && (r->layer.contents || r->bands);
    if (!key || key != m->overlay_shown || !shows) {
        m->overlay_same = 0u;
        return false;
    }
    if (++m->overlay_same == OVERLAY_SPARE_FRAMES) layer_ring_trim(&m->overlay_ring, false);
    return true;
}

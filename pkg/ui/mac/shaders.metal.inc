// Owned Metal shaders for ui (libs/ui/mac/shaders.metal.inc):
// - Instanced 80-byte QuadInst: continuous squircle corners, crisp 1px borders,
//   Wallace analytical Gaussian box shadows (polynomial erf), rounded clip, Jimenez dither.
// - Instanced 32-byte GlyphInst: CoreText R8 4-subpixel-bin atlas blended as encoded sRGB,
//   a run in motion moved between pixels by its fractional origin, BGRA8 color-glyph atlas
//   (color_glyph_fs), and BGRA8 icon/symbol/emoji atlas (icon_fs) sharing glyph_vs.
// - Instanced 64-byte StrokeInst: quadratic Bézier and circle-arc distance fields, an arc-length
//   window with a feathered tail, dashes, and round caps, so a canvas line is one instance.
// - Instanced 64-byte ImageInst: an uploaded RGBA8 texture or an external texture slot stretched over
//   a rect, clipped and tinted.
// QuadInst, GlyphInst, StrokeInst, ImageInst and FrameUniforms, with their layout asserts,
// are ui_types.metal.inc, derived from libs/ui/gpu_abi.blood with the same layouts as ui_types.h.
#ifndef UI_TYPES_METAL
#include "ui_types.metal.inc"
#endif
#pragma METAL fp contract(off)

struct QuadVOut {
    float4 pos       [[position]];
    float2 pt;
    uint   iid       [[flat]];
};

// index(0) is premultiplied color and index(1).a how much of the target it hides, which is the color's own
// alpha for all but an eraser (Gradient.erase).
struct QuadFOut {
    float4 color [[color(0), index(0)]];
    float4 mask  [[color(0), index(1)]];
};

static inline float txb_srgb_encode(float l) {
    return (l <= 0.0031308f) ? (l * 12.92f) : (1.055f * pow(max(l, 0.0031308f), 1.0f / 2.4f) - 0.055f);
}

// Core Animation blends sRGB-encoded values, and so does every target here: the pixel formats are
// plain unorm and blending happens on encoded, premultiplied color. Colors arrive linear and
// premultiplied; this is the one conversion. Each fragment converts its inputs first and then only
// mixes encoded color, so 10% white over a gray is the same pixel AppKit makes.
static inline float4 to_target(float4 c) {
    if (c.a <= 0.0f) return c;
    float3 l = c.rgb / c.a;
    return float4(float3(txb_srgb_encode(l.r), txb_srgb_encode(l.g), txb_srgb_encode(l.b)) * c.a, c.a);
}

// Linear Display P3, as sRGB with values outside 0 to 1 for the colors that sRGB has no place for.
static inline float3 p3_to_srgb(float3 c) {
    return float3(1.2249401f * c.r - 0.2249402f * c.g, 1.0420571f * c.g - 0.0420569f * c.r,
                  1.0982735f * c.b - 0.0196376f * c.r - 0.0786361f * c.g);
}

// The same for premultiplied P3. The curve goes on below 0 as it does above. A target of 8 bits cuts off what it
// can't hold, and a wide one keeps it (UI_WIDE_FORMAT).
static inline float4 p3_to_target(float4 c) {
    if (c.a <= 0.0f) return c;
    float3 l = p3_to_srgb(c.rgb / c.a), m = abs(l);
    return float4(sign(l) * float3(txb_srgb_encode(m.r), txb_srgb_encode(m.g), txb_srgb_encode(m.b)) * c.a, c.a);
}

static inline float txb_srgb_decode(float e) {
    return e <= 0.04045f ? e / 12.92f : pow((e + 0.055f) / 1.055f, 2.4f);
}

static inline QuadFOut quad_over(float4 c) {
    return QuadFOut { c, float4(0.0f, 0.0f, 0.0f, c.a) };
}

static inline float2 to_ndc_pt(float2 pt, float2 viewport_pt) {
    float2 vp = max(viewport_pt, float2(1.0f));
    return float2((pt.x / vp.x) * 2.0f - 1.0f, 1.0f - (pt.y / vp.y) * 2.0f);
}

// Derive logical point coordinates directly from the rasterized fragment position instead of
// barycentrically interpolated vertex attributes, so every primitive sharing a pixel center
// computes the exact same bit-for-bit `pt` for clipping and sharp rectangle coverage (b1839).
static inline float2 frag_pt(float4 pos, float2 viewport_pt, float2 target_px, float scale) {
    float s = max(scale, 1e-4f);
    float2 vp = max(viewport_pt, float2(1.0f));
    float2 px = max(target_px, float2(1.0f));
    return select((pos.xy * vp) / px, pos.xy / s, px == vp * s);
}

// Slots in the clip table the host uploads (UI_CLIP_CAP in ui_clips.h / MAX_CLIPS in the hosts).
// A clip index at or past this bound is treated as unclipped here, but the hosts drop it first.
// Half-open [x0, x1) x [y0, y1) prevents double-blending or 1px gaps at fractional-scale edges.
static inline bool clip_reject(float4 c, float2 pt) {
    if (!any(c != 0.0f)) return false;
    return !(c.z > 0.0f) || !(c.w > 0.0f) ||
           pt.x < c.x || pt.x >= c.x + c.z ||
           pt.y < c.y || pt.y >= c.y + c.w;
}

// Where the continuous corner of radius 1 begins, along each side.
constant float SMOOTH_REACH = 1.528665f;

// How far a point is from a corner of macOS, which bends ever more on its way in and out instead of all at once.
// `q` is how far the point is past the two sides, below 0 inside. `circle` goes from 0 to 1 as the box becomes a pill,
// whose ends are plain half circles.
//
// Seen from the point where both bends begin, the curve is 1 away along the sides and a little more in between.
// How much more is fitted to SwiftUI's `Path(roundedRect:cornerRadius:style: .continuous)`, and is off by 0.002 of the
// radius at most. `slope` is 0 along a side and 1 on the diagonal, over which the curve stays smooth.
static inline float corner_edge(float2 q, float r, float circle) {
    float reach = r * SMOOTH_REACH;
    float2 a = max(q / reach + 1.0f, 0.0f);
    float slope = min(a.x, a.y) / max(max(a.x, a.y), 1e-6f);
    float away = 1.0f + slope * slope * (0.54559f + slope * (-0.12536f + slope * (-0.66896f + slope * 0.39215f)));
    float smooth = (length(a) - away) * reach + min(max(q.x, q.y) + reach, 0.0f);
    if (circle <= 0.0f) return smooth;
    float2 in = q + r;
    return mix(smooth, length(max(in, 0.0f)) + min(max(in.x, in.y), 0.0f) - r, circle);
}

// The same for what a box clips. `v` is how far inside the point is from both sides of the clip, `r` the radius there.
// `bend` is `squircle_bend` of the box itself: its radius in 64ths of a point, and `circle` as the fraction. What its
// radius is larger is the border between them, so the clip ends where the border does.
static inline float clip_corner(float2 v, float r, float bend) {
    if (!(bend > 0.0f)) return (v.x < r && v.y < r) ? length(r - v) - r : -r;
    float whole = floor(bend), own = whole / 64.0f, border = max(own - r, 0.0f);
    float2 q = -v - border;
    if (min(v.x, v.y) + border >= own * SMOOTH_REACH) return -r;
    return corner_edge(q, own, bend - whole) + border;
}

// Exact 4-corner CSG intersection clip coverage in [0, 1].
// All-zero rect is unclipped (1.0); max(radii) <= 0.01 keeps the exact AABB fast path (0 or 1).
// Inherited radii are never shrunk to the sub-rect, avoiding bleed on short lines/nested clips
// and eliminating midline discontinuities when r_i > min(w, h) * 0.5.
static inline float clip_coverage(ClipRect cr, float2 pt, float aa) {
    float4 c = cr.rect;
    if (!any(c != 0.0f)) return 1.0f;
    float x0 = c.x, y0 = c.y, x1 = c.x + c.z, y1 = c.y + c.w;
    if (!(c.z > 0.0f && c.w > 0.0f && c.z < 1e9f && c.w < 1e9f) ||
        !(pt.x >= x0 && pt.x <= x1 && pt.y >= y0 && pt.y <= y1)) {
        return 0.0f;
    }
    float tl = (cr.radii.x > 0.01f && cr.radii.x < 1e9f) ? cr.radii.x : 0.0f;
    float tr = (cr.radii.y > 0.01f && cr.radii.y < 1e9f) ? cr.radii.y : 0.0f;
    float br = (cr.radii.z > 0.01f && cr.radii.z < 1e9f) ? cr.radii.z : 0.0f;
    float bl = (cr.radii.w > 0.01f && cr.radii.w < 1e9f) ? cr.radii.w : 0.0f;
    float max_r = max(max(tl, tr), max(br, bl));
    if (max_r <= 0.01f) return (pt.x < x1 && pt.y < y1) ? 1.0f : 0.0f;
    float2 qbox = float2(max(x0 - pt.x, pt.x - x1), max(y0 - pt.y, pt.y - y1));
    float d = length(max(qbox, float2(0.0f))) + min(max(qbox.x, qbox.y), 0.0f);
    float4 e = cr.bend;
    if (tl > 0.0f) d = max(d, clip_corner(pt - float2(x0, y0), tl, e.x));
    if (tr > 0.0f) d = max(d, clip_corner(float2(x1 - pt.x, pt.y - y0), tr, e.y));
    if (br > 0.0f) d = max(d, clip_corner(float2(x1, y1) - pt, br, e.z));
    if (bl > 0.0f) d = max(d, clip_corner(float2(pt.x - x0, y1 - pt.y), bl, e.w));
    return clamp(0.5f - d / (2.0f * aa), 0.0f, 1.0f);
}

struct GlyphVOut {
    float4 pos       [[position]];
    float2 uv;
    float2 pt;
    // The pixel's place in the glyph's bitmap, in texels from its top left.
    float2 cell;
    half4  color     [[flat]];
    uint   clip_ix   [[flat]];
    // How far right of and below the pixel grid the glyph sits, 0..1 pixels: zero for text at rest.
    float2 frac      [[flat]];
    float2 size      [[flat]];
};


struct StrokeVOut {
    float4 pos      [[position]];
    float2 pt;
    uint   iid      [[flat]];
};

struct ImageVOut {
    float4 pos      [[position]];
    float2 pt;
    float2 uv;
    uint   iid      [[flat]];
};

// Abramowitz & Stegun 7.1.26 polynomial erf (max error < 1.5e-7) for Wallace analytical box shadows.
static inline float poly_erf(float x) {
    float s = sign(x);
    float a = abs(x);
    float t = 1.0f / (1.0f + 0.3275911f * a);
    float y = 1.0f - (((((1.061405429f * t - 1.453152027f) * t) + 1.421413741f) * t - 0.284496736f) * t + 0.254829592f) * t * exp(-a * a);
    return s * y;
}

// Analytical Gaussian-convolved rounded box shadow. Straight edges stay flush with the box
// (half-plane erf at signed distance d); rounded corners add a 3-point tangential Gauss-Hermite
// curvature correction for the corner arc, smoothed into the straight-edge segments.
static inline float shadow_rounded_box(float2 p, float2 half_size, float r, float sigma, bool sharp) {
    float s = max(sigma * 0.5f, 0.5f);
    float inv_s = 1.0f / (1.41421356f * s);
    float2 qa = abs(p);
    // Sharp rectangle: exact separable Wallace convolution across the entire quad.
    if (sharp) {
        float gx = 0.5f * (poly_erf((half_size.x - qa.x) * inv_s) + poly_erf((half_size.x + qa.x) * inv_s));
        float gy = 0.5f * (poly_erf((half_size.y - qa.y) * inv_s) + poly_erf((half_size.y + qa.y) * inv_s));
        return clamp(gx * gy, 0.0f, 1.0f);
    }
    float rad = clamp(r, 0.0f, min(half_size.x, half_size.y));
    float2 q = qa - (half_size - float2(rad));
    float2 qp = max(q, float2(0.0f));
    float d = length(qp) + min(max(q.x, q.y), 0.0f) - rad;
    float base = 0.5f * (1.0f - poly_erf(d * inv_s));
    float delta = 3.0f * s * s / (2.0f * max(rad, 1e-3f));
    float arc = 0.6666667f * base + 0.3333333f * (0.5f * (1.0f - poly_erf((d + delta) * inv_s)));
    // One ramp on each axis. A step where the arc begins would show as a line in a wide shadow.
    float2 near_corner = clamp(0.5f + q * (0.5f / s), 0.0f, 1.0f);
    float corner_w = near_corner.x * near_corner.y;
    return clamp(mix(base, arc, corner_w), 0.0f, 1.0f);
}

// How far a point is from a box with round corners. With `squircle` they are those of `corner_edge`.
// `squircle_bend` in gpu/abi.blood has the same numbers for what such a box clips.
static inline float sdf_rrect(float2 p, float2 half_size, float r, bool squircle) {
    float min_half = min(half_size.x, half_size.y);
    float rad = min(r, min_half);
    float2 q = abs(p) - half_size;
    if (squircle && rad > 0.25f) return corner_edge(q, rad, smoothstep(min_half * 0.65f, min_half * 0.98f, rad));
    q += rad;
    return length(max(q, 0.0f)) + min(max(q.x, q.y), 0.0f) - rad;
}

// Selects the quadrant corner radius for p from (TL, TR, BR, BL) = (x, y, z, w).
static inline float quad_corner_radius(float2 p, half4 radii) {
    half2 pair = (p.x > 0.0f) ? radii.yz : radii.xw;
    return max(float((p.y > 0.0f) ? pair.y : pair.x), 0.0f);
}

// Smoothly interpolates corner radii across the Gaussian blur scale so asymmetric shadows
// remain C1-continuous across sp.x == 0 and sp.y == 0 (exact r when all four corners match).
static inline float shadow_corner_radius(float2 sp, half4 radii, float sigma) {
    float s = max(sigma * 0.5f, 0.5f);
    float tx = smoothstep(-s, s, sp.x);
    float ty = smoothstep(-s, s, sp.y);
    float top_r = mix(max(float(radii.x), 0.0f), max(float(radii.y), 0.0f), tx);
    float bot_r = mix(max(float(radii.w), 0.0f), max(float(radii.z), 0.0f), tx);
    return mix(top_r, bot_r, ty);
}

// Jimenez interleaved gradient noise against 8-bit banding on color ramps.
static inline float ign_dither(float2 pixel_pos) {
    float n = fract(52.9829189f * fract(dot(pixel_pos, float2(0.06711056f, 0.00583715f))));
    return (n - 0.5f) / 255.0f;
}

// The noise stays within half a step of the 8-bit target, which holds encoded color.
static inline float3 ign_dither_srgb(float2 pixel_pos, float4 premul) {
    return max(premul.rgb + ign_dither(pixel_pos) * premul.a, float3(0.0f));
}

vertex QuadVOut quad_vs(
    uint vid [[vertex_id]],
    uint iid [[instance_id]],
    device const QuadInst *quads [[buffer(0)]],
    constant FrameUniforms &u    [[buffer(1)]]
) {
    device const QuadInst &q = quads[iid];
    float blur = float(q.shadow.x);
    float dy   = float(q.shadow.y);
    // Only a plain rect casts a shadow: a glow and a gradient keep something else in the shadow lanes.
    float pad  = (q.kind == 0u && blur > 0.01f && float(q.shadow.w) > 0.001f) ? (blur * 2.4f + abs(dy) + 2.0f) : 1.5f;

    float x0 = q.rect.x - pad;
    float y0 = q.rect.y - pad;
    float x1 = q.rect.x + q.rect.z + pad;
    float y1 = q.rect.y + q.rect.w + pad;

    float2 corners[6] = {
        float2(x0, y0), float2(x1, y0), float2(x0, y1),
        float2(x1, y0), float2(x1, y1), float2(x0, y1)
    };
    float2 pt = corners[vid];
    float2 ndc = to_ndc_pt(pt, u.viewport_pt);
    QuadVOut out;
    out.pos = float4(ndc, 0.0f, 1.0f);
    out.pt = pt;
    out.iid = iid;
    return out;
}

fragment QuadFOut quad_fs(
    QuadVOut in                    [[stage_in]],
    device const QuadInst *quads   [[buffer(0)]],
    constant FrameUniforms &u      [[buffer(1)]],
    device const ClipRect *clips   [[buffer(2)]],
    constant float2 &target_px     [[buffer(4)]]
) {
    device const QuadInst &q = quads[in.iid];
    float2 pt = frag_pt(in.pos, u.viewport_pt, target_px, u.scale);
    float aa = 0.5f / max(u.scale, 1.0f);
    // Per-instance clip: bit 5 (UI_FLAG_CLIP_INDEX) selects clips[flags >> 16] (rounded);
    // otherwise q.clip is an inline AABB where all-zero is none and zero-area hides the quad.
    float clip_cov = 1.0f;
    if ((q.flags & 32u) != 0u) {
        uint cslot = q.flags >> 16u;
        if (cslot >= 16384u) discard_fragment();
        clip_cov = clip_coverage(clips[cslot], pt, aa);
        if (clip_cov <= 0.0005f) discard_fragment();
    } else if (clip_reject(q.clip, pt)) {
        discard_fragment();
    }

    float4 fill = to_target(float4(q.fill));
    float4 ink2 = to_target(float4(q.second_ink));
    float2 center = q.rect.xy + q.rect.zw * 0.5f;
    float2 half_sz = q.rect.zw * 0.5f;
    float2 p = pt - center;
    float rad = quad_corner_radius(p, q.radii);
    float max_rad = max(max(float(q.radii.x), float(q.radii.y)), max(float(q.radii.z), float(q.radii.w)));
    bool squircle = (q.flags & 1u) != 0u;

    float d = sdf_rrect(p, half_sz, rad, squircle);
    // Sharp axis-aligned rectangles (panes, 1px hairlines, scrims) use direct half-open corner
    // bounds against `pt` (avoiding `center +/- half_sz` rounding drift) so adjacent quads share
    // an exact boundary with zero 1px gaps or double-blended seams.
    float fill_cov = (max_rad <= 0.01f)
        ? ((pt.x >= q.rect.x && pt.x < q.rect.x + q.rect.z &&
            pt.y >= q.rect.y && pt.y < q.rect.y + q.rect.w) ? 1.0f : 0.0f)
        : clamp(0.5f - d / (2.0f * aa), 0.0f, 1.0f);

    // Radial Gaussian glow (kind 4): rect = center/half-extents, fill = peak color, shadow.x = sigma.
    if (q.kind == 4u) {
        float2 ur = p / max(half_sz, float2(1e-4f));
        float d2 = dot(ur, ur);
        if (d2 >= 1.0f) discard_fragment();
        float s0 = float(q.shadow.x);
        float sigma = (s0 > 0.01f) ? s0 : 0.45f;
        float k = 0.5f / (sigma * sigma);
        float edge = exp(-k);
        float fall = clamp((exp(-k * d2) - edge) / max(1.0f - edge, 1e-5f), 0.0f, 1.0f) * (1.0f - d2);
        float4 out_col = fill * (fall * clip_cov);
        if (out_col.a <= 0.0005f) discard_fragment();
        out_col.rgb = ign_dither_srgb(in.pos.xy, out_col);
        return quad_over(out_col);
    }

    // Rounded 2-stop linear gradient (kind 5): fill -> second_ink, shadow.x > 0.5 vertical,
    // border.x + shadow.y optional inner rim.
    if (q.kind == 5u) {
        if (fill_cov <= 0.0005f) discard_fragment();
        float t = (float(q.shadow.x) > 0.5f)
            ? clamp((pt.y - q.rect.y) / max(q.rect.w, 1.0f), 0.0f, 1.0f)
            : clamp((pt.x - q.rect.x) / max(q.rect.z, 1.0f), 0.0f, 1.0f);
        float4 grad = mix(fill, ink2, t);
        // An eraser: nothing of its own, and less of what is under it.
        if (float(q.shadow.z) > 0.5f) return QuadFOut { float4(0.0f), float4(0.0f, 0.0f, 0.0f, grad.a * fill_cov * clip_cov) };
        float bw = float(q.border.x);
        float rim_a = float(q.shadow.y);
        float ra = 0.0f;
        if (bw > 0.01f && rim_a > 0.001f) {
            float inner_cov = clamp(0.5f - (d + bw) / (2.0f * aa), 0.0f, 1.0f);
            float ring = clamp(fill_cov - inner_cov, 0.0f, 1.0f);
            ra = clamp(rim_a * ring, 0.0f, 1.0f);
        }
        float4 out_col = float4(ra, ra, ra, ra) + grad * max(fill_cov - ra, 0.0f);
        out_col *= clip_cov;
        if (out_col.a <= 0.0005f) discard_fragment();
        out_col.rgb = ign_dither_srgb(in.pos.xy, out_col);
        return quad_over(out_col);
    }

    // 1. Wallace analytical Gaussian box shadow (drawn outside/behind box).
    float4 out_col = float4(0.0f);
    float blur = float(q.shadow.x);
    float sh_alpha = float(q.shadow.w);
    bool has_shadow = blur > 0.01f && sh_alpha > 0.001f;
    if (has_shadow) {
        float2 sp = p - float2(0.0f, float(q.shadow.y));
        float sh = shadow_rounded_box(sp, half_sz, shadow_corner_radius(sp, q.radii, blur), blur, max_rad <= 0.01f) * sh_alpha;
        // A box without a fill, such as one behind glass, isn't darkened by its own shadow.
        if (fill.a <= 0.0f) sh *= 1.0f - fill_cov;
        // Premultiplied black shadow.
        out_col = float4(0.0f, 0.0f, 0.0f, sh);
    }

    // 2. Partition the shared outer SDF coverage between inner border ring and interior fill
    //    so outer AA is never double-counted, then composite once over the shadow.
    float4 bc = float4(0.0f);
    float bw = float(q.border.x);
    if (bw > 0.01f && float(q.second_ink.w) > 0.001f) {
        float inner_d = d + bw;
        float inner_cov = clamp(0.5f - inner_d / (2.0f * aa), 0.0f, 1.0f);
        float ring = clamp(fill_cov - inner_cov, 0.0f, 1.0f);
        bc = ink2 * ring;
    }
    float4 quad_col = bc + fill * max(fill_cov - bc.a, 0.0f);
    out_col = quad_col + out_col * (1.0f - clamp(quad_col.a, 0.0f, 1.0f));

    out_col *= clip_cov;
    if (out_col.a <= 0.0005f) discard_fragment();
    // A constant fill has no ramp to band; dither only where the shadow ramp is visible.
    if (has_shadow && quad_col.a < 1.0f) {
        out_col.rgb = ign_dither_srgb(in.pos.xy, out_col);
    }
    return quad_over(out_col);
}

static inline float cross2(float2 a, float2 b) { return a.x * b.y - a.y * b.x; }

static inline float tri_edge_cov(float d, float2 e, float sgn, float aa, bool sharp) {
    if (!sharp) return clamp(0.5f + d / (2.0f * aa), 0.0f, 1.0f);
    float2 dir = e * sgn;
    bool tl = (dir.y < 0.0f) || (dir.y == 0.0f && dir.x > 0.0f);
    return (d > 0.0f || (d == 0.0f && tl)) ? 1.0f : 0.0f;
}

// One 64-byte Gouraud-shaded triangle over its padded bounding quad for analytical edge AA.
vertex QuadVOut tri_vs(
    uint vid [[vertex_id]], uint iid [[instance_id]],
    device const TriInst *tris [[buffer(0)]], constant FrameUniforms &u [[buffer(1)]]
) {
    device const TriInst &t = tris[iid];
    float2 lo = min(t.a, min(t.b, t.c)) - 1.5f, hi = max(t.a, max(t.b, t.c)) + 1.5f;
    float2 c[6] = { { lo.x, lo.y }, { hi.x, lo.y }, { lo.x, hi.y }, { hi.x, lo.y }, { hi.x, hi.y }, { lo.x, hi.y } };
    float2 pt = c[vid];
    float2 ndc = to_ndc_pt(pt, u.viewport_pt);
    return QuadVOut { float4(ndc, 0.0f, 1.0f), pt, iid };
}

fragment float4 tri_fs(
    QuadVOut in                  [[stage_in]],
    device const TriInst *tris   [[buffer(0)]],
    constant FrameUniforms &u    [[buffer(1)]],
    device const ClipRect *clips [[buffer(2)]],
    constant float2 &target_px   [[buffer(4)]]
) {
    device const TriInst &t = tris[in.iid];
    float2 pt = frag_pt(in.pos, u.viewport_pt, target_px, u.scale);
    float aa = 0.5f / max(u.scale, 1.0f);
    float clip_cov = 1.0f;
    uint cix = t.meta.x;
    if (cix != 0xFFFFFFFFu && cix < 16384u) {
        clip_cov = clip_coverage(clips[cix], pt, aa);
        if (clip_cov <= 0.0005f) discard_fragment();
    }
    float2 e0 = t.b - t.a, e1 = t.c - t.b, e2 = t.a - t.c;
    float area2 = cross2(e0, t.c - t.a);
    if (abs(area2) < 1e-5f) discard_fragment();
    float sgn = area2 >= 0.0f ? 1.0f : -1.0f;
    uint fl = t.meta.y;
    float c0 = tri_edge_cov(sgn * cross2(e0, pt - t.a) / max(length(e0), 1e-5f), e0, sgn, aa, (fl & 8u) != 0u);
    float c1 = tri_edge_cov(sgn * cross2(e1, pt - t.b) / max(length(e1), 1e-5f), e1, sgn, aa, (fl & 16u) != 0u);
    float c2 = tri_edge_cov(sgn * cross2(e2, pt - t.c) / max(length(e2), 1e-5f), e2, sgn, aa, (fl & 32u) != 0u);
    float cov = min(c0, min(c1, c2)) * clip_cov;
    if (cov <= 0.0005f) discard_fragment();
    float wa = cross2(e1, pt - t.b) / area2;
    float wc = cross2(e0, pt - t.a) / area2;
    float3 w = max(float3(wa, 1.0f - wa - wc, wc), float3(0.0f));
    w /= max(w.x + w.y + w.z, 1e-6f);
    float4 col = (to_target(float4(t.ink_a)) * w.x + to_target(float4(t.ink_b)) * w.y + to_target(float4(t.ink_c)) * w.z) * cov;
    if (col.a <= 0.0005f) discard_fragment();
    if (!(all(t.ink_a == t.ink_b) && all(t.ink_a == t.ink_c))) {
        col.rgb = ign_dither_srgb(in.pos.xy, col);
    }
    return col;
}

vertex GlyphVOut glyph_vs(
    uint vid [[vertex_id]],
    uint iid [[instance_id]],
    device const GlyphInst *glyphs [[buffer(0)]],
    constant FrameUniforms &u      [[buffer(1)]]
) {
    device const GlyphInst &g = glyphs[iid];
    // Text at rest and every icon sit on whole pixels, where px0 is g.pos and frac and grow are
    // zero. A run in motion (TextRun.shift) sits between pixels: its quad stays on the grid, a
    // pixel wider and taller, and glyph_fs moves the coverage by frac inside it.
    float2 px0 = floor(g.pos);
    float2 frac = g.pos - px0;
    float2 grow = ceil(frac);
    float2 sz  = float2(g.size);
    float2 uv0 = float2(g.uv_pos);
    float2 uvs = float2(g.uv_size);

    float2 offs[6] = {
        float2(0.0f, 0.0f), float2(1.0f, 0.0f), float2(0.0f, 1.0f),
        float2(1.0f, 0.0f), float2(1.0f, 1.0f), float2(0.0f, 1.0f)
    };
    float2 o = offs[vid];
    float2 px = px0 + o * sz + o * grow;
    float2 pt = px / max(u.scale, 1e-4f);
    float2 ndc = to_ndc_pt(pt, u.viewport_pt);
    GlyphVOut out;
    out.pos = float4(ndc, 0.0f, 1.0f);
    out.uv = uv0 + o * uvs + o * grow * (uvs / max(sz, float2(1.0f)));
    out.pt = pt;
    out.cell = o * sz + o * grow;
    out.color = g.color;
    out.clip_ix = g.clip_ix;
    out.frac = frac;
    out.size = sz;
    return out;
}

fragment float4 glyph_fs(
    GlyphVOut in                  [[stage_in]],
    constant FrameUniforms &u     [[buffer(1)]],
    texture2d<float> atlas        [[texture(0)]],
    device const ClipRect *clips  [[buffer(2)]],
    constant float2 &target_px    [[buffer(4)]]
) {
    float coverage_scale = 1.0f;
    // Bits 0..15 select one of MAX_CLIPS (0xFFFF = none); bits 16..29 carry a 14-bit vertical
    // edge feather in 1/64 pt.
    uint slot = in.clip_ix & 0xFFFFu;
    if (slot < 16384u) {
        float2 pt = frag_pt(in.pos, u.viewport_pt, target_px, u.scale);
        ClipRect cr = clips[slot];
        float aa = 0.5f / max(u.scale, 1.0f);
        float cc = clip_coverage(cr, pt, aa);
        if (cc <= 0.0005f) discard_fragment();
        coverage_scale = cc;
        float4 box = cr.rect;
        uint feather = (in.clip_ix >> 16) & 0x3FFFu;
        if (feather != 0u) {
            float edge = min(pt.y - box.y, box.y + box.w - pt.y);
            coverage_scale *= saturate(edge * (64.0f / float(feather)));
        }
    }
    constexpr sampler s(mag_filter::nearest, min_filter::nearest, address::clamp_to_edge);
    float cov = atlas.sample(s, in.uv).r;
    if (in.frac.x > 0.0f || in.frac.y > 0.0f) {
        // The glyph is frac of a pixel right of and below this pixel grid, so each pixel takes its
        // own texel and the ones to the left and above, weighted by frac: the bitmap moved by a
        // fraction of a pixel. A texel outside the glyph's own bitmap counts as empty, whatever
        // the atlas holds there.
        float2 texel = 1.0f / float2(atlas.get_width(), atlas.get_height());
        float2 here = step(in.cell, in.size);
        float2 back = step(float2(1.0f), in.cell);
        float c00 = cov * here.x * here.y;
        float c10 = atlas.sample(s, in.uv - float2(texel.x, 0.0f)).r * back.x * here.y;
        float c01 = atlas.sample(s, in.uv - float2(0.0f, texel.y)).r * here.x * back.y;
        float c11 = atlas.sample(s, in.uv - texel).r * back.x * back.y;
        cov = mix(mix(c00, c10, in.frac.x), mix(c01, c11, in.frac.x), in.frac.y);
    }
    if (cov <= 0.002f) discard_fragment();
    // Encoded blending gives the stem weight Core Graphics has, so coverage needs no correction.
    float4 ink = to_target(float4(in.color));
    return ink * (cov * coverage_scale);
}

// One color-glyph instance (e.g. AppleColorEmoji) from the sRGB-premultiplied BGRA8 color-glyph
// atlas or a dedicated oversized BGRA8 glyph texture, sharing glyph_vs, clip/feather handling,
// and fractional-pixel motion with glyph_fs while preserving the glyph's own colors scaled by
// the run's opacity (in.color.a).
fragment float4 color_glyph_fs(
    GlyphVOut in                  [[stage_in]],
    constant FrameUniforms &u     [[buffer(1)]],
    texture2d<float> color_atlas  [[texture(0)]],
    device const ClipRect *clips  [[buffer(2)]],
    constant float2 &target_px    [[buffer(4)]]
) {
    float clip_cov = 1.0f;
    uint slot = in.clip_ix & 0xFFFFu;
    if (slot < 16384u) {
        float2 pt = frag_pt(in.pos, u.viewport_pt, target_px, u.scale);
        ClipRect cr = clips[slot];
        float aa = 0.5f / max(u.scale, 1.0f);
        float cc = clip_coverage(cr, pt, aa);
        if (cc <= 0.0005f) discard_fragment();
        clip_cov = cc;
        float4 box = cr.rect;
        uint feather = (in.clip_ix >> 16) & 0x3FFFu;
        if (feather != 0u) {
            float edge = min(pt.y - box.y, box.y + box.w - pt.y);
            clip_cov *= saturate(edge * (64.0f / float(feather)));
            if (clip_cov <= 0.0005f) discard_fragment();
        }
    }
    constexpr sampler s(mag_filter::nearest, min_filter::nearest, address::clamp_to_edge);
    float4 tex = color_atlas.sample(s, in.uv);
    if (in.frac.x > 0.0f || in.frac.y > 0.0f) {
        float2 texel = 1.0f / float2(color_atlas.get_width(), color_atlas.get_height());
        float2 here = step(in.cell, in.size);
        float2 back = step(float2(1.0f), in.cell);
        float4 c00 = tex * (here.x * here.y);
        float4 c10 = color_atlas.sample(s, in.uv - float2(texel.x, 0.0f)) * (back.x * here.y);
        float4 c01 = color_atlas.sample(s, in.uv - float2(0.0f, texel.y)) * (here.x * back.y);
        float4 c11 = color_atlas.sample(s, in.uv - texel) * (back.x * back.y);
        tex = mix(mix(c00, c10, in.frac.x), mix(c01, c11, in.frac.x), in.frac.y);
    }
    if (tex.a <= 0.002f) discard_fragment();
    float alpha = saturate(float(in.color.a));
    float scale = alpha * clip_cov;
    if (tex.a * scale <= 0.002f) discard_fragment();
    return float4(min(tex.rgb, float3(tex.a)), tex.a) * scale;
}

// One icon instance from the BGRA8 icon atlas (sRGB-premultiplied, sampled unorm so bilinear
// filtering never applies sRGB decode to c_srgb * alpha), positioned by glyph_vs: positive color.a
// tints an alpha-mask symbol; negative color.a scales a full-color
// icon's opacity by -color.a; zero draws the texel at full opacity. Without a tint, a color.r of 1 says that the
// texels are Display P3.
fragment float4 icon_fs(
    GlyphVOut in                  [[stage_in]],
    constant FrameUniforms &u     [[buffer(1)]],
    texture2d<float> icon_atlas   [[texture(0)]],
    device const ClipRect *clips  [[buffer(2)]],
    constant float2 &target_px    [[buffer(4)]]
) {
    float clip_cov = 1.0f;
    uint slot = in.clip_ix;
    if (slot < 16384u) {
        float aa = 0.5f / max(u.scale, 1.0f);
        clip_cov = clip_coverage(clips[slot], frag_pt(in.pos, u.viewport_pt, target_px, u.scale), aa);
        if (clip_cov <= 0.0005f) discard_fragment();
    }
    constexpr sampler s(mag_filter::linear, min_filter::linear, address::clamp_to_edge);
    float4 tex = icon_atlas.sample(s, in.uv);
    if (tex.a <= 0.002f) discard_fragment();
    float4 tint = float4(in.color);
    if (tint.a > 0.001f) {
        return to_target(tint) * (tex.a * clip_cov);
    }
    float op = tint.a < -0.001f ? -tint.a : 1.0f;
    float4 c = float4(min(tex.rgb, float3(tex.a)), tex.a);
    if (tint.r > 0.5f) {
        float3 e = c.rgb / c.a;
        c = p3_to_target(float4(float3(txb_srgb_decode(e.r), txb_srgb_decode(e.g), txb_srgb_decode(e.b)) * c.a, c.a));
    }
    return c * (op * clip_cov);
}

// One stroke instance covers its curve's bounding box plus a point of feather; the fragment shader
// keeps only what lies within half_width of the centre line and inside the arc window.
vertex StrokeVOut stroke_vs(
    uint vid [[vertex_id]],
    uint iid [[instance_id]],
    device const StrokeInst *strokes [[buffer(0)]],
    constant FrameUniforms &u      [[buffer(1)]]
) {
    device const StrokeInst &s = strokes[iid];
    float pad = float(s.end_w.z) + 2.0f;
    float2 lo;
    float2 hi;
    if (s.meta.w == 2u) {
        float2 c = s.ctrl.xy;
        float r = float(s.end_w.x) + pad;
        lo = c - r;
        hi = c + r;
    } else {
        float2 p0 = s.ctrl.xy;
        float2 p1 = s.ctrl.zw;
        float2 p2 = s.end_w.xy;
        lo = min(p0, min(p1, p2)) - pad;
        hi = max(p0, max(p1, p2)) + pad;
    }
    float2 corners[6] = {
        float2(lo.x, lo.y), float2(hi.x, lo.y), float2(lo.x, hi.y),
        float2(hi.x, lo.y), float2(hi.x, hi.y), float2(lo.x, hi.y)
    };
    float2 pt = corners[vid];
    float2 ndc = to_ndc_pt(pt, u.viewport_pt);
    StrokeVOut out;
    out.pos = float4(ndc, 0.0f, 1.0f);
    out.pt = pt;
    out.iid = iid;
    return out;
}

static inline float2 bezier_at(float2 p0, float2 p1, float2 p2, float t) {
    float m = 1.0f - t;
    return m * m * p0 + 2.0f * m * t * p1 + t * t * p2;
}

// The t on a quadratic Bézier nearest p, by five Newton steps from the midpoint.
static inline float bezier_t(float2 p, float2 p0, float2 p1, float2 p2) {
    float t = 0.5f;
    for (int i = 0; i < 5; i++) {
        float u = 1.0f - t;
        float2 b = bezier_at(p0, p1, p2, t);
        float2 db = 2.0f * u * (p1 - p0) + 2.0f * t * (p2 - p1);
        t = clamp(t - dot(b - p, db) / (dot(db, db) + 1e-5f), 0.0f, 1.0f);
    }
    return t;
}

// Antiderivative of sqrt(u^2 + d2) for exact quadratic Bézier arc length (factor of 2 cancels).
static inline float bezier_speed_int(float u, float d2, float eps) {
    float r = sqrt(u * u + d2);
    float lt = (d2 > eps) ? (d2 * sign(u) * log(max((abs(u) + r) / sqrt(d2), 1.0f))) : 0.0f;
    return 0.5f * (u * r + lt);
}

// Half-arc-length integral int_0^t |a + x*b| dx where a = p1 - p0, b = p0 - 2*p1 + p2.
static inline float bezier_arc_len(float2 a, float2 b, float t) {
    float c2 = dot(a, a);
    float a2 = dot(b, b);
    if (a2 <= 1e-4f * c2) return t * length(a + (0.5f * t) * b);
    float sa = sqrt(a2);
    float u0 = dot(a, b) / sa;
    float u1 = u0 + sa * t;
    float d2 = max(c2 - u0 * u0, 0.0f);
    float eps = 1e-10f * max(c2, a2);
    return max((bezier_speed_int(u1, d2, eps) - bezier_speed_int(u0, d2, eps)) / sa, 0.0f);
}

// Safeguarded Newton inversion of normalized arc length target in (0, 1) to parameter t.
static inline float bezier_t_for_s(float2 a, float2 b, float total, float target) {
    if (target <= 0.0f || target >= 1.0f || total <= 1e-6f) return target;
    float goal = target * total;
    float lo = 0.0f;
    float hi = 1.0f;
    float t = target;
    for (int i = 0; i < 6; i++) {
        float err = bezier_arc_len(a, b, t) - goal;
        if (abs(err) <= 1e-5f * total) return t;
        if (err < 0.0f) { lo = t; } else { hi = t; }
        float spd = length(a + t * b);
        float cand = (spd > 1e-5f) ? (t - err / spd) : (0.5f * (lo + hi));
        t = (cand > lo && cand < hi) ? cand : (0.5f * (lo + hi));
    }
    return t;
}

fragment float4 stroke_fs(
    StrokeVOut in                    [[stage_in]],
    device const StrokeInst *strokes [[buffer(0)]],
    constant FrameUniforms &u        [[buffer(1)]],
    device const ClipRect *clips     [[buffer(2)]],
    constant float2 &target_px       [[buffer(4)]]
) {
    device const StrokeInst &s = strokes[in.iid];
    float aa = 0.75f / max(u.scale, 1.0f);
    float clip_cov = 1.0f;
    uint cix = s.meta.x;
    float2 pt = frag_pt(in.pos, u.viewport_pt, target_px, u.scale);
    if (cix != 0xFFFFFFFFu && cix < 16384u) {
        clip_cov = clip_coverage(clips[cix], pt, 0.5f / max(u.scale, 1.0f));
        if (clip_cov <= 0.0005f) discard_fragment();
    }
    float hw = float(s.end_w.z);
    float len = float(s.end_w.w);
    float2 p = pt;
    float s0 = float(s.arc.x);
    float s1 = float(s.arc.y);
    float feather = float(s.arc.z);
    float period = float(s.arc.w);
    bool dashed = (s.meta.z & 16u) != 0u && period > 0.01f;
    bool is_arc = (s.meta.w == 2u);
    float d;
    float t;
    if (is_arc) {
        // Where p falls along the swept angle, as a fraction of the sweep. Wrapping forward into
        // [0, 2*pi), or back into (-2*pi, 0] when the sweep runs the other way, keeps a sweep past
        // 180 degrees whole: rounding to the nearest full turn folds anything wider than a half
        // circle back on itself and cuts its far side off.
        float2 c = s.ctrl.xy;
        float2 v = p - c;
        d = abs(length(v) - float(s.end_w.x));
        float a0 = s.ctrl.z;
        float sweep = s.ctrl.w - a0;
        float ang = (dot(v, v) < 1e-12f) ? a0 : atan2(v.y, v.x);
        float rel = fmod(ang - a0, 6.2831853f);
        if (sweep >= 0.0f) {
            if (rel < 0.0f) rel += 6.2831853f;
        } else if (rel > 0.0f) {
            rel -= 6.2831853f;
        }
        t = (sweep == 0.0f) ? 0.0f : rel / sweep;
    } else {
        float2 p0 = s.ctrl.xy;
        float2 p1 = s.ctrl.zw;
        float2 p2 = s.end_w.xy;
        t = bezier_t(p, p0, p1, p2);
        d = length(p - bezier_at(p0, p1, p2, t));
    }
    bool use_arc_len = false;
    float2 ba = float2(0.0f);
    float2 bb = float2(0.0f);
    float bez_total = 0.0f;
    float t_raw = t;
    if (!is_arc && (s0 > 0.0f || s1 < 1.0f || feather > 0.01f || dashed)) {
        float2 p0 = s.ctrl.xy;
        float2 p1 = s.ctrl.zw;
        float2 p2 = s.end_w.xy;
        ba = p1 - p0;
        bb = p0 - 2.0f * p1 + p2;
        if (dot(bb, bb) > 1e-4f * dot(ba, ba)) {
            bez_total = bezier_arc_len(ba, bb, 1.0f);
            if (bez_total > 1e-6f) {
                use_arc_len = true;
                t = (t_raw <= 0.0f) ? 0.0f : ((t_raw >= 1.0f) ? 1.0f : clamp(bezier_arc_len(ba, bb, t_raw) / bez_total, 0.0f, 1.0f));
            }
        }
    }
    // A round cap is a disc of the half width at each end of the visible window, so its distance
    // folds in before the window discards anything: a sliced line and a ring alike keep a clean
    // round end instead of a butt cut, and only the ends the window actually shows get a cap.
    if ((s.meta.z & 1u) != 0u) {
        float2 e0;
        float2 e1;
        if (is_arc) {
            float2 c = s.ctrl.xy;
            float r = float(s.end_w.x);
            float a0 = s.ctrl.z;
            float sweep = s.ctrl.w - a0;
            e0 = c + r * float2(cos(a0 + sweep * s0), sin(a0 + sweep * s0));
            e1 = c + r * float2(cos(a0 + sweep * s1), sin(a0 + sweep * s1));
        } else {
            float2 p0 = s.ctrl.xy;
            float2 p1 = s.ctrl.zw;
            float2 p2 = s.end_w.xy;
            float t0 = use_arc_len ? bezier_t_for_s(ba, bb, bez_total, s0) : s0;
            float t1 = use_arc_len ? bezier_t_for_s(ba, bb, bez_total, s1) : s1;
            e0 = bezier_at(p0, p1, p2, t0);
            e1 = bezier_at(p0, p1, p2, t1);
        }
        float d0 = length(p - e0);
        float d1 = length(p - e1);
        float cap_d = min(d0, d1);
        if (t < s0 || t > s1) {
            if (cap_d > hw + aa) discard_fragment();
            d = cap_d;
            t = (d0 <= d1) ? s0 : s1;
        } else {
            d = min(d, cap_d);
        }
    } else {
        if (t < s0 || t > s1) discard_fragment();
        if (!is_arc) {
            float2 p0 = s.ctrl.xy;
            float2 p1 = s.ctrl.zw;
            float2 p2 = s.end_w.xy;
            if (s0 <= 0.0f && t_raw <= 0.0f) {
                float2 tg0 = p1 - p0;
                if (dot(tg0, tg0) < 1e-8f) tg0 = p2 - p0;
                if (dot(p - p0, tg0) < 0.0f) discard_fragment();
            }
            if (s1 >= 1.0f && t_raw >= 1.0f) {
                float2 tg1 = p2 - p1;
                if (dot(tg1, tg1) < 1e-8f) tg1 = p2 - p0;
                if (dot(p - p2, tg1) > 0.0f) discard_fragment();
            }
        }
    }
    float cov = clamp((hw + 0.5f * aa - d) / max(aa, 1e-4f), 0.0f, 1.0f) * clip_cov;
    if (cov <= 0.002f) discard_fragment();
    float fade = 1.0f;
    if (feather > 0.01f) {
        float span = max(len * u.scale, 1e-3f);
        fade = clamp((t - s0) * span / feather, 0.0f, 1.0f);
        fade = fade * fade;
    }
    if (dashed) {
        float duty = float(s.meta.y) / 255.0f;
        if (fract(t * len / period) > duty) discard_fragment();
    }
    float4 ink = to_target(float4(s.ink));
    float a = ink.a * cov * fade;
    if (a <= 0.0005f) discard_fragment();
    float4 out_col = float4(ink.rgb * cov * fade, a);
    if (feather > 0.01f) {
        out_col.rgb = ign_dither_srgb(in.pos.xy, out_col);
    }
    return out_col;
}

// One image instance is its rect as two triangles, its texture coordinates spread across it.
vertex ImageVOut image_vs(
    uint vid [[vertex_id]],
    uint iid [[instance_id]],
    device const ImageInst *images [[buffer(0)]],
    constant FrameUniforms &u      [[buffer(1)]]
) {
    device const ImageInst &m = images[iid];
    float2 offs[6] = {
        float2(0.0f, 0.0f), float2(1.0f, 0.0f), float2(0.0f, 1.0f),
        float2(1.0f, 0.0f), float2(1.0f, 1.0f), float2(0.0f, 1.0f)
    };
    float2 o = offs[vid];
    float2 pt = m.rect.xy + o * m.rect.zw;
    float2 ndc = to_ndc_pt(pt, u.viewport_pt);
    ImageVOut out;
    out.pos = float4(ndc, 0.0f, 1.0f);
    out.pt = pt;
    out.uv = mix(m.uv.xy, m.uv.zw, o);
    out.iid = iid;
    return out;
}

// The texture holds sRGB texels the sampler reads back linear, straight alpha unless bit 0 of
// `texels` says an external texture's are premultiplied already: premultiply, then tint. Bit 1 says that they are
// Display P3, which has the curve of sRGB. Bit 2 is for the frames of an app in a pane that shows wide color: they are
// what a target holds, and go on as they are.
fragment float4 image_fs(
    ImageVOut in                   [[stage_in]],
    device const ImageInst *images [[buffer(0)]],
    constant uint &texels          [[buffer(1)]],
    device const ClipRect *clips   [[buffer(2)]],
    constant FrameUniforms &u      [[buffer(3)]],
    constant float2 &target_px     [[buffer(4)]],
    texture2d<float> tex           [[texture(0)]]
) {
    device const ImageInst &m = images[in.iid];
    float clip_cov = 1.0f;
    float2 pt = frag_pt(in.pos, u.viewport_pt, target_px, u.scale);
    if ((m.flags & 32u) != 0u) {
        uint cslot = m.flags >> 16u;
        if (cslot >= 16384u) discard_fragment();
        clip_cov = clip_coverage(clips[cslot], pt, 0.5f / max(u.scale, 1.0f));
        if (clip_cov <= 0.0005f) discard_fragment();
    } else if (clip_reject(m.clip, pt)) {
        discard_fragment();
    }
    constexpr sampler s(mag_filter::linear, min_filter::linear, address::clamp_to_edge);
    float4 c = tex.sample(s, in.uv);
    float4 pm = (texels & 1u) != 0u ? c : float4(c.rgb * c.a, c.a);
    float4 out_col;
    if ((texels & 4u) != 0u) {
        // Another process made them, and one that is no number would stay in everything that blends with it.
        out_col = select(clamp(c, float4(-1.0f, -1.0f, -1.0f, 0.0f), float4(2.0f, 2.0f, 2.0f, 1.0f)), float4(0.0f), isnan(c))
                  * float(m.tint.a);
    } else {
        pm *= float4(m.tint);
        out_col = (texels & 2u) != 0u ? p3_to_target(pm) : to_target(pm);
    }
    out_col *= clip_cov;
    if (out_col.a <= 0.0005f) discard_fragment();
    return out_col;
}

// One new glyph or icon, drawn into its atlas from the staging buffer (uploads_mac.inc).
struct UploadUniforms {
    packed_uint4 rect;
    uint offset;
};

vertex float4 upload_vs(
    uint vid                    [[vertex_id]],
    constant UploadUniforms &u  [[buffer(0)]],
    constant float2 &atlas_px   [[buffer(1)]]
) {
    float2 corner = float2(float(vid & 1u), float(vid >> 1u));
    float2 px = float2(u.rect[0], u.rect[1]) + corner * float2(u.rect[2], u.rect[3]);
    return float4(px.x / atlas_px.x * 2.0f - 1.0f, 1.0f - px.y / atlas_px.y * 2.0f, 0.0f, 1.0f);
}

static inline uint upload_texel(float4 pos, constant UploadUniforms &u) {
    uint2 at = uint2(pos.xy) - uint2(u.rect[0], u.rect[1]);
    return at.y * u.rect[2] + at.x;
}

fragment float4 upload_mask_fs(
    float4 pos                  [[position]],
    constant UploadUniforms &u  [[buffer(0)]],
    device const uchar *bytes   [[buffer(1)]]
) {
    return float4(float(bytes[u.offset + upload_texel(pos, u)]) / 255.0f);
}

fragment float4 upload_fs(
    float4 pos                  [[position]],
    constant UploadUniforms &u  [[buffer(0)]],
    device const uchar *bytes   [[buffer(1)]]
) {
    device const uchar *bgra = bytes + u.offset + upload_texel(pos, u) * 4u;
    return float4(float(bgra[2]), float(bgra[1]), float(bgra[0]), float(bgra[3])) / 255.0f;
}

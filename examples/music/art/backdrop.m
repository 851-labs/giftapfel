// What moves behind the full-window player: three colors of the cover that flow into each other. It is painted small
// and stretched, which blurs it.
#include "../../../pkg/ui/mac/ui_pictures.h"
#include <string.h>

static const char source[] = R"metal(
#include <metal_stdlib>
using namespace metal;
struct Out { float4 at [[position]]; };
vertex Out pictureVertex(uint i [[vertex_id]]) {
    Out o;
    o.at = float4(i == 1 ? 3.0 : -1.0, i == 2 ? 3.0 : -1.0, 0, 1);
    return o;
}
// A color packed into one number.
static float3 color(float n) { return float3(floor(n / 65536.0), fmod(floor(n / 256.0), 256.0), fmod(n, 256.0)) / 255.0; }
static float grain(float2 p) { return fract(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453); }
fragment float4 pictureFragment(Out in [[stage_in]], constant float4 &n [[buffer(0)]], constant float4 &m [[buffer(1)]]) {
    float2 p = in.at.xy / n.xy * 2.0 - 1.0;
    p.x *= n.x / n.y;
    float t = abs(m.y);
    // The plane is bent a few times, so that edges between the colors curl.
    for (int i = 1; i < 5; i++) {
        float k = float(i);
        p += float2(sin(p.y * k * 0.9 + t * 0.31 + k * 1.7), cos(p.x * k * 0.8 - t * 0.27 + k * 2.3)) * 0.42 / k;
    }
    float a = 0.5 + 0.5 * sin(p.x * 1.6 + t * 0.21), b = 0.5 + 0.5 * cos(p.y * 1.9 - t * 0.17 + p.x * 0.6);
    float3 one = color(n.z), two = color(n.w), three = color(m.x);
    float3 c = mix(mix(one, two, smoothstep(0.15, 0.85, a)), three, smoothstep(0.35, 1.0, b) * 0.75);
    // White words lie on it, unless the time is below 0: bright covers get darker, and none gets grey.
    float y = dot(c, float3(0.299, 0.587, 0.114));
    c = mix(float3(y), c, 1.18);
    if (m.y >= 0.0) c *= 0.82 * 0.52 / max(0.52, y * 1.12);
    c = c + (grain(in.at.xy) - 0.5) / 255.0;
    return float4(saturate(c), 1);
}
)metal";

__attribute__((constructor)) static void register_backdrop(void) { ui_picture_shader("backdrop", source, strlen(source)); }

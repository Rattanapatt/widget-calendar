// Liquid Glass background: the wallpaper region under the widget, frosted (blur), bent at the
// rounded-rect bezel like a convex lens (with slight chromatic dispersion), tinted for legibility,
// and lit with a rim highlight. Output is premultiplied alpha; outside the panel is transparent.
//
// All lengths are in physical pixels. Layout must match GlassConstants in renderer.cpp.

cbuffer GlassConstants : register(b0)
{
    float2 panelSize;     // widget size
    float  cornerRadius;
    float  bezel;         // width of the refracting edge band
    float2 widgetOrigin;  // widget top-left in wallpaper-canvas pixels
    float  refraction;    // max inward displacement at the rim
    float  blurLod;       // mip level the blur taps read from
    float2 imageOrigin;   // where the wallpaper image sits on the canvas
    float2 imageSize;
    float4 tint;          // rgb + opacity
    float4 background;    // canvas colour outside the image (Fit / Center)
    float2 blurStepUV;    // tap spacing in texture UV
    float  tile;          // 1 = tiled wallpaper
    float  dpiScale;
};

Texture2D wallpaper : register(t0);
SamplerState linearClamp : register(s0);

float sdRoundRect(float2 p)
{
    float2 h = panelSize * 0.5;
    float2 q = abs(p - h) - (h - cornerRadius);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - cornerRadius;
}

float3 sampleWallpaper(float2 uv)
{
    if (tile > 0.5)
        uv = frac(uv);
    else if (any(uv < 0.0) || any(uv > 1.0))
        return background.rgb;
    return wallpaper.SampleLevel(linearClamp, uv, blurLod).rgb;
}

// 5x5 binomial blur around a canvas position.
float3 frosted(float2 canvasPx)
{
    static const float w[5] = { 0.0625, 0.25, 0.375, 0.25, 0.0625 };
    float2 uv = (canvasPx - imageOrigin) / imageSize;
    float3 acc = 0.0;
    [unroll] for (int y = -2; y <= 2; ++y)
    {
        [unroll] for (int x = -2; x <= 2; ++x)
            acc += w[x + 2] * w[y + 2] * sampleWallpaper(uv + float2(x, y) * blurStepUV);
    }
    return acc;
}

float4 main(float4 pos : SV_Position) : SV_Target
{
    float2 p = pos.xy;
    float d = sdRoundRect(p);              // < 0 inside the panel
    float alpha = saturate(0.5 - d);       // anti-aliased edge
    if (alpha <= 0.0)
        return 0.0;

    // Outward surface normal of the rounded rect.
    float2 n = float2(sdRoundRect(p + float2(1, 0)) - sdRoundRect(p - float2(1, 0)),
                      sdRoundRect(p + float2(0, 1)) - sdRoundRect(p - float2(0, 1)));
    n /= max(length(n), 1e-4);

    // Lens profile: 1 at the rim, 0 once we're `bezel` pixels inside.
    float edge = saturate(1.0 + d / bezel);
    float bend = edge * edge;
    float2 offset = -n * refraction * bend;  // sample further inside -> magnified, curved edge
    float2 base = widgetOrigin + p;

    float3 c;
    if (bend > 0.001)
    {
        // Slight dispersion: each channel bends a little differently.
        c.r = frosted(base + offset * 1.00).r;
        c.g = frosted(base + offset * 1.06).g;
        c.b = frosted(base + offset * 1.12).b;
    }
    else
    {
        c = frosted(base);
    }

    c = lerp(c, tint.rgb, tint.a);

    // Rim light from the top-left, fainter bounce on the opposite edge, soft sheen in the bezel.
    float rim = saturate(1.0 + d / (1.5 * dpiScale));
    float facing = dot(n, normalize(float2(-0.6, -0.8)));
    c += rim * (0.08 + 0.32 * saturate(facing) + 0.10 * saturate(-facing));
    c += bend * 0.05;

    c = saturate(c);
    return float4(c * alpha, alpha);
}

// Optron – all shaders. Compiled offline to bytecode (tools/fxc) so nothing is compiled at start-up.
cbuffer CB : register(b0)
{
    float4 dst;     // quad in pixels: x0,y0,x1,y1
    float4 uv0;     // uv origin.xy, axisX.xy
    float4 uv1;     // axisY.xy, unused
    float4 shp;     // rounded shape in pixels: x0,y0,x1,y1
    float4 col;     // fill colour, straight alpha
    float4 col2;    // second colour (gradient end / border)
    float4 prm;     // radius, softness, border width, opacity
    float4 view;    // 2/w, -2/h, w, h
    float4 ext;     // shader specific
    float4 ext2;    // shader specific
    float4 cut;     // cut corners in pixels: top left, top right, bottom right, bottom left
    float4 dir;     // slant (tangent), gradient direction x, y, place of a hard edge between two facets (0 = smooth)
};
Texture2D    t0 : register(t0);
SamplerState sl : register(s0);   // linear, clamp, trilinear mips
SamplerState sp : register(s1);   // point, clamp

struct V { float4 p : SV_Position; float2 uv : TEXCOORD0; float2 px : TEXCOORD1; };

V vs(uint id : SV_VertexID)
{
    float2 t = float2(id & 1, id >> 1);
    V o;
    o.px = lerp(dst.xy, dst.zw, t);
    o.uv = uv0.xy + uv0.zw * t.x + uv1.xy * t.y;
    o.p = float4(o.px * view.xy + float2(-1, 1), 0, 1);
    return o;
}

// ---- signed distance to a rounded rectangle with continuous ("squircle") corners
float sdrr(float2 p, float4 r, float rad, float n)
{
    float2 c = (r.xy + r.zw) * 0.5, h = (r.zw - r.xy) * 0.5;
    rad = min(rad, min(h.x, h.y));
    float2 q = abs(p - c) - h + rad;
    float2 m = max(q, 0.0001);
    float l = pow(pow(m.x, n) + pow(m.y, n), 1.0 / n);
    return l + min(max(q.x, q.y), 0) - rad;
}
// ---- signed distance to a box with cut corners that may lean like the fins of a scale
static const float K = 1.164;               // height of a cut to its width: the slope of the dashboard's glass
float sdcut(float2 p)
{
    float2 h = (shp.zw - shp.xy) * 0.5, q = p - (shp.xy + shp.zw) * 0.5;
    q.x += q.y * dir.x;                     // "/": the upper edge is moved to the right
    float2 a = abs(q) - h;
    float d = max(a.x / sqrt(1 + dir.x * dir.x), a.y);
    float c = q.x > 0 ? (q.y > 0 ? cut.z : cut.y) : (q.y > 0 ? cut.w : cut.x);
    if (c > 0) d = max(d, ((a.x + c) * K + a.y) * 0.65165);
    return d;
}
float sdf(float2 p) { return prm.x > 0 ? sdrr(p, shp, prm.x, ext.w) : sdcut(p); }
// place along the gradient, 0..1; ext.y, ext.z: where it starts and one over its length
float along(float2 p)
{
    float2 z = shp.zw - shp.xy; float L = max(1, abs(z.x * dir.y) + abs(z.y * dir.z)), t = dot(p - (shp.xy + shp.zw) * 0.5, dir.yz) + L * 0.5;
    return dir.w > 0 ? saturate(t - dir.w * L + 0.5) : saturate((t / L - ext.y) * ext.z);
}
float ign(float2 p) { return frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715)))) - 0.5; }

float4 ps_shape(V i) : SV_Target
{
    float d = sdf(i.px);
    float a = prm.y > 0 ? saturate(0.5 - d / (2 * prm.y)) : saturate(0.5 - d);
    if (prm.y > 0) a = a * a * (3 - 2 * a);
    if (prm.z > 0) {                       // border drawn inside the edge; ext.x: what is left of it at the far end
        float e = saturate(0.5 - (abs(d + prm.z * 0.5) - prm.z * 0.5)) * lerp(1, ext.x, along(i.px));
        float4 b = float4(col2.rgb * col2.a, col2.a) * e;
        float4 f = float4(col.rgb * col.a, col.a) * a;
        return (b + f * (1 - b.a)) * prm.w;
    }
    float4 c = lerp(col, col2, along(i.px) * ext.x);
    a *= c.a * prm.w;
    if (ext.x > 0) c.rgb += ign(i.p.xy) / 255.0;      // no banding in gradients
    return float4(c.rgb * a, a);
}

// ---- light: ext.x = 0 a soft spot (shp: its box), 1 the horizon, bright in the middle and gone at the ends (col middle, col2 sides)
float4 ps_light(V i) : SV_Target
{
    float2 h = (shp.zw - shp.xy) * 0.5, q = (i.px - (shp.xy + shp.zw) * 0.5) / h;
    float4 c = col; float a;
    if (ext.x > 0) {
        float u = abs(q.x); c = lerp(col, col2, saturate(u / 0.72));
        a = u < 0.72 ? c.a : col2.a * saturate((1 - u) / 0.28);
        a *= saturate(0.5 - (abs(q.y) - 1) * h.y);
    } else {
        a = saturate(1 - length(q)); a = a * a * (3 - 2 * a) * c.a;
        a = saturate(a + ign(i.p.xy) / 160.0 * (a > 0.002));
    }
    a *= prm.w;
    return float4(c.rgb * a, a);
}

// ---- scale of slanted fins (or, with ext.x = 0, a plain rail) lit up to a value
// shp: box, the fins stand on its lower edge;  ext: step, thickness, value 0..1, length of the bright end in pixels
// ext2: height of a common fin 0..1, every which one is taller, first light 0..1 along the ramp, unused;  col: unlit, col2: brightest
float3 ramp(float t)                 // cobalt, sky, ice
{
    float3 a = float3(0.110, 0.306, 1.0), b = float3(0.361, 0.706, 1.0), c = float3(0.910, 0.949, 1.0);
    return t < 0.5 ? lerp(a, b, t * 2) : lerp(b, c, saturate((t - 0.5) * 2.5));
}
float4 ps_fins(V i) : SV_Target
{
    float w = shp.z - shp.x, h = shp.w - shp.y, cs = 1 / sqrt(1 + dir.x * dir.x);
    float u = i.px.x - shp.x + (i.px.y - shp.w) * dir.x, x = u, a = 1, k, v = ext.z * w;
    if (ext.x > 0) {
        float n = floor(u / ext.x); x = (n + 0.5) * ext.x;
        a = saturate(0.5 - (abs(u - x) - ext.y * 0.5) * cs) * (x > 0 && x < w);
        float hh = ext2.y > 0 && fmod(n + 0.5, ext2.y) < 1 ? h : h * ext2.x;
        a *= saturate(0.5 + i.px.y - (shp.w - hh)) * saturate(0.5 + shp.w - i.px.y);
        k = saturate((v - x) / ext.x + 0.5);
    } else {
        a = saturate(0.5 - (abs(i.px.y - (shp.y + shp.w) * 0.5) - h * 0.5)) * saturate(0.5 + i.px.x - shp.x) * saturate(0.5 + shp.z - i.px.x);
        k = saturate(0.5 + v - x);
    }
    float e = saturate(1 - (v - x) / max(1, ext.w)); e = e * e;
    float3 lit = lerp(ramp(x / w), col2.rgb, e * 0.9);
    float4 c = lerp(float4(col.rgb * col.a, col.a), float4(lit * col2.a, col2.a), k);
    return c * a * prm.w;
}

// ---- a facet: convex shape with three or four corners given clockwise in ext and ext2; shp: from where to where its colour changes
float edge(float2 p, float2 a, float2 b) { float2 e = b - a; float l = length(e); return l < 0.01 ? -1e5 : dot(p - a, float2(e.y, -e.x)) / l; }
float4 ps_quad(V i) : SV_Target
{
    float2 p = i.px;
    float d = max(max(edge(p, ext.xy, ext.zw), edge(p, ext.zw, ext2.xy)), max(edge(p, ext2.xy, ext2.zw), edge(p, ext2.zw, ext.xy)));
    float2 g = shp.zw - shp.xy; float q = dot(g, g);
    float4 c = lerp(col, col2, q > 0 ? saturate(dot(p - shp.xy, g) / q) : 0);
    float a = saturate(0.5 - d) * c.a * prm.w;
    c.rgb += ign(i.p.xy) / 255.0;
    return float4(c.rgb * a, a);
}

// text and icons: single channel coverage, tinted
float4 ps_mask(V i) : SV_Target
{
    float a = t0.Sample(sl, i.uv).r;
    // ext.x: fade out to the right (long titles), in pixels
    if (ext.x > 0) a *= saturate((dst.z - i.px.x) / ext.x);
    a *= col.a * prm.w;
    return float4(col.rgb * a, a);
}

// plain texture, possibly with cut corners
float4 ps_tex(V i) : SV_Target
{
    float4 c = t0.Sample(sl, i.uv);
    float a = prm.x + dot(cut, 1) > 0 ? saturate(0.5 - sdf(i.px)) : 1;
    c = lerp(float4(c.rgb, 1), c, ext.z);  // ext.z: use alpha
    return c * a * prm.w;
}

// dark glass: what is behind it shows through blurred
float4 ps_glass(V i) : SV_Target
{
    float d = sdf(i.px);
    float a = saturate(0.5 - d) * prm.w;
    float3 b = t0.SampleLevel(sl, i.px * ext2.xy, 0).rgb;
    b = lerp(b, col.rgb, col.a);
    float e = saturate(0.5 - (abs(d + prm.z * 0.5) - prm.z * 0.5));
    b = lerp(b, col2.rgb, col2.a * e);
    b += ign(i.p.xy) / 255.0;
    return float4(b * a, a);
}

// dual filter blur
float4 ps_down(V i) : SV_Target
{
    float2 h = ext.xy * 0.5;    // half texel of the source
    float3 s = t0.SampleLevel(sl, i.uv, 0).rgb * 4;
    s += t0.SampleLevel(sl, i.uv - h, 0).rgb;
    s += t0.SampleLevel(sl, i.uv + h, 0).rgb;
    s += t0.SampleLevel(sl, i.uv + float2(h.x, -h.y), 0).rgb;
    s += t0.SampleLevel(sl, i.uv - float2(h.x, -h.y), 0).rgb;
    return float4(s / 8, 1);
}
float4 ps_up(V i) : SV_Target
{
    float2 h = ext.xy * 0.5;
    float3 s = t0.SampleLevel(sl, i.uv + float2(-h.x * 2, 0), 0).rgb;
    s += t0.SampleLevel(sl, i.uv + float2(-h.x, h.y), 0).rgb * 2;
    s += t0.SampleLevel(sl, i.uv + float2(0, h.y * 2), 0).rgb;
    s += t0.SampleLevel(sl, i.uv + float2(h.x, h.y), 0).rgb * 2;
    s += t0.SampleLevel(sl, i.uv + float2(h.x * 2, 0), 0).rgb;
    s += t0.SampleLevel(sl, i.uv + float2(h.x, -h.y), 0).rgb * 2;
    s += t0.SampleLevel(sl, i.uv + float2(0, -h.y * 2), 0).rgb;
    s += t0.SampleLevel(sl, i.uv + float2(-h.x, -h.y), 0).rgb * 2;
    return float4(s / 12, 1);
}

// ---- pictures: high quality scaling
// ext:  texture w, texture h (mip 0), pixels of screen per texel, flags (1 = alpha, 2 = draft quality, 4 = nearest look)
// ext2: checker size px, checker A, checker B, unused;   shp.xy: checker origin
float kern(float x)                 // Catmull-Rom / Lanczos-like cubic, sharp without halos
{
    x = abs(x);
    float a = 1.5 * x * x * x - 2.5 * x * x + 1;
    float b = -0.5 * x * x * x + 2.5 * x * x - 4 * x + 2;
    return x < 1 ? a : (x < 2 ? b : 0);
}
float4 cubicUp(float2 uv, float2 sz)
{
    float2 p = uv * sz - 0.5, ip = floor(p), f = p - ip;
    float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    float2 w3 = f * f * (-0.5 + 0.5 * f);
    float2 w12 = w1 + w2, o12 = w2 / w12;
    float2 t0p = (ip - 0.5) / sz, t3p = (ip + 2.5) / sz, t12 = (ip + 0.5 + o12) / sz;
    float4 r = 0;
    r += t0.SampleLevel(sl, float2(t0p.x, t0p.y), 0) * (w0.x * w0.y);
    r += t0.SampleLevel(sl, float2(t12.x, t0p.y), 0) * (w12.x * w0.y);
    r += t0.SampleLevel(sl, float2(t3p.x, t0p.y), 0) * (w3.x * w0.y);
    r += t0.SampleLevel(sl, float2(t0p.x, t12.y), 0) * (w0.x * w12.y);
    r += t0.SampleLevel(sl, float2(t12.x, t12.y), 0) * (w12.x * w12.y);
    r += t0.SampleLevel(sl, float2(t3p.x, t12.y), 0) * (w3.x * w12.y);
    r += t0.SampleLevel(sl, float2(t0p.x, t3p.y), 0) * (w0.x * w3.y);
    r += t0.SampleLevel(sl, float2(t12.x, t3p.y), 0) * (w12.x * w3.y);
    r += t0.SampleLevel(sl, float2(t3p.x, t3p.y), 0) * (w3.x * w3.y);
    return saturate(r);
}
float4 cubicDown(float2 uv, float r)
{
    float lod = max(0, floor(log2(r) + 0.001));
    uint mw, mh, ml;
    t0.GetDimensions((uint)lod, mw, mh, ml);
    lod = min(lod, ml - 1);
    t0.GetDimensions((uint)lod, mw, mh, ml);
    float2 sz = float2(mw, mh);
    float f = clamp(r * mw / ext.x, 1, 2);
    float2 p = uv * sz - 0.5, ip = floor(p), fr = p - ip;
    float4 s = 0; float ws = 0;
    int R = f > 1.5 ? 4 : 3;
    [loop] for (int y = 1 - R; y <= R; y++) {
        float wy = kern((y - fr.y) / f);
        [loop] for (int x = 1 - R; x <= R; x++) {
            float w = wy * kern((x - fr.x) / f);
            int2 q = clamp(int2(ip) + int2(x, y), int2(0, 0), int2(mw - 1, mh - 1));
            s += t0.Load(int3(q, (int)lod)) * w;
            ws += w;
        }
    }
    return saturate(s / ws);
}
float4 ps_image(V i) : SV_Target
{
    uint fl = (uint)ext.w;
    float4 c;
    float s = ext.z;
    if (fl & 2)            c = t0.Sample(sl, i.uv);
    else if (s < 0.999)    c = cubicDown(i.uv, 1.0 / s);
    else if (s < 1.001)    c = t0.SampleLevel(sp, i.uv, 0);
    else if (fl & 4) {     // crisp pixels with antialiased edges
        float2 p = i.uv * ext.xy, ip = floor(p + 0.5);
        p = ip + clamp((p - ip) * s, -0.5, 0.5);
        c = t0.SampleLevel(sl, p / ext.xy, 0);
    }
    else                   c = cubicUp(i.uv, ext.xy);
    if (fl & 1) {
        float2 k = floor((i.px - shp.xy) / ext2.x);
        float ch = lerp(ext2.y, ext2.z, fmod(abs(k.x + k.y), 2));
        c.rgb = c.rgb + ch * (1 - c.a);
    }
    float a = prm.x > 0 ? saturate(0.5 - sdrr(i.px, dst, prm.x, 2.4)) : 1;
    a *= prm.w;
    return float4(c.rgb * a, a);
}

import unreal

SHARED_GEO_HLSL = """
struct FAsteroidGeo
{
    float Hash12(float2 p)
    {
        float3 p3 = frac(float3(p.xyx) * 0.1031);
        p3 += dot(p3, p3.yzx + 33.33);
        return frac((p3.x + p3.y) * p3.z);
    }

    float3 Hash32(float2 p)
    {
        float3 p3 = frac(float3(p.xyx) * float3(0.1031, 0.1030, 0.0973));
        p3 += dot(p3, p3.yxz + 33.33);
        return frac((p3.xxy + p3.yzz) * p3.zyx);
    }

    float Hash13(float3 p3)
    {
        p3 = frac(p3 * 0.1031);
        p3 += dot(p3, p3.zyx + 31.32);
        return frac((p3.x + p3.y) * p3.z);
    }

    float3 Hash33(float3 p3)
    {
        p3 = frac(p3 * float3(0.1031, 0.1030, 0.0973));
        p3 += dot(p3, p3.yxz + 33.33);
        return frac((p3.xxy + p3.yxx) * p3.zyx);
    }

    float Noise3(float3 p)
    {
        float3 i = floor(p);
        float3 f = frac(p);
        float3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
        float n000 = Hash13(i + float3(0, 0, 0));
        float n100 = Hash13(i + float3(1, 0, 0));
        float n010 = Hash13(i + float3(0, 1, 0));
        float n110 = Hash13(i + float3(1, 1, 0));
        float n001 = Hash13(i + float3(0, 0, 1));
        float n101 = Hash13(i + float3(1, 0, 1));
        float n011 = Hash13(i + float3(0, 1, 1));
        float n111 = Hash13(i + float3(1, 1, 1));
        float nx00 = lerp(n000, n100, u.x);
        float nx10 = lerp(n010, n110, u.x);
        float nx01 = lerp(n001, n101, u.x);
        float nx11 = lerp(n011, n111, u.x);
        return lerp(lerp(nx00, nx10, u.y), lerp(nx01, nx11, u.y), u.z);
    }

    float FBM3(float3 p)
    {
        float v = 0.0;
        float a = 0.52;
        [unroll] for (int k = 0; k < 3; ++k)
        {
            v += a * Noise3(p);
            p = p * 2.07 + float3(19.3, 47.1, 31.7);
            a *= 0.48;
        }
        return v;
    }

    float RidgedFBM3(float3 p)
    {
        float v = 0.0;
        float a = 0.56;
        float weight = 1.0;
        [unroll] for (int k = 0; k < 3; ++k)
        {
            float n = 1.0 - abs(Noise3(p) * 2.0 - 1.0);
            n = n * n * weight;
            weight = saturate(n * 1.65);
            v += n * a;
            p = p * 2.13 + float3(11.7, 29.4, 53.2);
            a *= 0.46;
        }
        return v;
    }

    // Fast 3D cellular craters & fracture distance (27-neighbor not needed: 2x2x2 jittered grid = 8 taps!)
    // Returns float3(craterHeight, craterDustMask, crackEdge)
    float3 EvaluateMicroCraters(float3 p, float scale)
    {
        float3 sp = p * scale;
        float3 baseCell = floor(sp);
        float3 fracPos = frac(sp);
        float heightSum = 0.0;
        float dustSum = 0.0;
        float f1 = 8.0;
        float f2 = 8.0;

        [unroll] for (int z = 0; z <= 1; ++z)
        [unroll] for (int y = 0; y <= 1; ++y)
        [unroll] for (int x = 0; x <= 1; ++x)
        {
            float3 cellOffset = float3(x, y, z) - 0.5;
            float3 cell = baseCell + floor(fracPos + 0.5) + cellOffset - 0.5;
            float3 rnd = Hash33(cell);
            float3 feature = cell + 0.16 + 0.68 * rnd;
            float d = length(sp - feature);

            if (d < f1) { f2 = f1; f1 = d; }
            else if (d < f2) { f2 = d; }

            float spawn = Hash13(cell + 17.3);
            if (spawn > 0.36)
            {
                float r = lerp(0.14, 0.39, frac(spawn * 13.7));
                float q = d / r;
                if (q < 1.55)
                {
                    float depth = lerp(0.35, 1.0, frac(spawn * 29.1));
                    float bowl = saturate(1.0 - q * q);
                    bowl = bowl * bowl;
                    float rimArg = (q - 1.02) * 3.8;
                    float rim = exp(-rimArg * rimArg) * 0.34;
                    heightSum += (rim - bowl * 0.85) * depth;
                    dustSum = max(dustSum, bowl * 0.78 + rim * 0.55);
                }
            }
        }
        float edge = saturate((f2 - f1) * 2.2);
        return float3(clamp(heightSum, -1.0, 0.55), saturate(dustSum), edge);
    }

    // Hex / Simplex triangle grid coordinates for zero-repetition stochastic bombing
    void SimplexGrid(float2 uv, out float2 v1, out float2 v2, out float2 v3, out float3 bw)
    {
        float2 s = float2(uv.x - 0.57735027 * uv.y, 1.15470054 * uv.y);
        float2 i = floor(s);
        float2 f = frac(s);
        if (f.x + f.y < 1.0)
        {
            v1 = i;
            v2 = i + float2(1.0, 0.0);
            v3 = i + float2(0.0, 1.0);
            bw = float3(1.0 - f.x - f.y, f.x, f.y);
        }
        else
        {
            v1 = i + float2(1.0, 1.0);
            v2 = i + float2(1.0, 0.0);
            v3 = i + float2(0.0, 1.0);
            bw = float3(f.x + f.y - 1.0, 1.0 - f.y, 1.0 - f.x);
        }
    }

    void CellTransform(float2 cell, float2 uv, out float2 outUV, out float2 cs)
    {
        float3 h = Hash32(cell);
        float ang = h.x * 6.2831853;
        float sc = lerp(0.84, 1.18, h.y);
        cs = float2(cos(ang), sin(ang));
        float2 ruv = float2(cs.x * uv.x - cs.y * uv.y, cs.y * uv.x + cs.x * uv.y) * sc;
        outUV = ruv + h.yz * 7.31;
    }

    float3 HeightWeights(float3 bw, float3 heights, float sharpness)
    {
        float3 w = pow(max(bw, 0.0001), sharpness) * (0.20 + heights * 0.95);
        return w / max(w.x + w.y + w.z, 0.0001);
    }
};
"""

PIXEL_SHADER = SHARED_GEO_HLSL + """
FAsteroidGeo geo;

float3 p = Position - Center;
float3 radial = normalize(p);
float3 n = normalize(GeometryNormal);
float3 absN = abs(n);
float3 triW = pow(absN, 6.0);
triW /= max(triW.x + triW.y + triW.z, 0.0001);

// Multi-scale non-periodic domain warp (completely kills macro repetition across 500m)
float3 warpA = float3(
    geo.FBM3(p * 0.00037 + float3(12.3, 4.1, 7.9)),
    geo.FBM3(p * 0.00041 + float3(41.7, 19.2, 2.5)),
    geo.FBM3(p * 0.00035 + float3(8.4, 63.1, 27.6))
) - 0.5;
float3 warpB = float3(
    geo.Noise3(p * 0.0019 + warpA * 2.1 + 13.7),
    geo.Noise3(p * 0.0023 + warpA * 2.1 + 37.1),
    geo.Noise3(p * 0.0017 + warpA * 2.1 + 61.9)
) - 0.5;

float3 wp = p + warpA * 420.0 + warpB * 75.0;

// Macro geological provinces (dark mare basalt vs lighter ejecta highlands vs stratified ridges)
float province = geo.FBM3(radial * 5.4 + warpA * 1.65 + 14.2);
float strata = geo.RidgedFBM3(wp * 0.00095 + float3(0.0, 0.0, radial.z * 2.4));
float microStrata = geo.RidgedFBM3(wp * 0.0038 + 5.7);
float ashProvince = smoothstep(0.28, 0.74, province * 0.72 + strata * 0.28);

// Procedural two-scale impact craters + basalt fracture cracks
float3 craterMeso = geo.EvaluateMicroCraters(wp, 0.00115);   // ~8.7m cells
float3 craterSmall = geo.EvaluateMicroCraters(wp + 31.4, 0.0034); // ~2.9m cells
float craterH = craterMeso.x * 0.65 + craterSmall.x * 0.42;
float craterDust = saturate(craterMeso.y * 0.72 + craterSmall.y * 0.55);
float crackJitter = (geo.Noise3(wp * 0.0085 + 7.1) - 0.5) * 0.09;
float crackLine = 1.0 - smoothstep(0.02, 0.14, min(craterMeso.z, craterSmall.z * 1.15) + crackJitter);

// Compute analytical slope & vertex masks
float slopeMask = saturate(max(GroundMask.r, smoothstep(0.03, 0.22, 1.0 - saturate(dot(n, radial)))));
float padDust = smoothstep(0.06, 0.88, GroundMask.g);

// Coordinates for stochastic hex-bombed triplanar sampling
float tileScale = max(RockScale, 40.0);
float3 q = (p + warpB * 38.0) / tileScale;
float3 qx = ddx(q);
float3 qy = ddy(q);
float footprint = sqrt(max(length(qx) * length(qy), 1e-8));
float fineFade = 1.0 - smoothstep(0.015, 0.11, footprint);
float medFade = 1.0 - smoothstep(0.08, 0.42, footprint);

float3 basaltCol = 0;
float3 lunarCol = 0;
float3 rockNormDelta = 0;
float3 lunarNormDelta = 0;
float basaltHeight = 0;
float basaltRough = 0;
float basaltAO = 0;
float lunarRough = 0;

[unroll] for (int axis = 0; axis < 3; ++axis)
{
    float wt = triW[axis];
    [branch] if (wt > 0.02)
    {
        float2 st = axis == 0 ? q.yz : (axis == 1 ? q.xz : q.xy);
        float2 dx = axis == 0 ? qx.yz : (axis == 1 ? qx.xz : qx.xy);
        float2 dy = axis == 0 ? qy.yz : (axis == 1 ? qy.xz : qy.xy);
        float axisSign = axis == 0 ? (n.x >= 0.0 ? 1.0 : -1.0) : (axis == 1 ? (n.y >= 0.0 ? 1.0 : -1.0) : (n.z >= 0.0 ? 1.0 : -1.0));

        // 1) Primary 4K Icelandic Cracked Basalt — Stochastic Hex Bombing (ZERO tiling!)
        float2 v1, v2, v3;
        float3 bw;
        geo.SimplexGrid(st * 0.55, v1, v2, v3, bw);

        float2 uv1, uv2, uv3, cs1, cs2, cs3;
        geo.CellTransform(v1, st, uv1, cs1);
        geo.CellTransform(v2, st, uv2, cs2);
        geo.CellTransform(v3, st, uv3, cs3);

        float2 dx1 = float2(cs1.x * dx.x - cs1.y * dx.y, cs1.y * dx.x + cs1.x * dx.y);
        float2 dy1 = float2(cs1.x * dy.x - cs1.y * dy.y, cs1.y * dy.x + cs1.x * dy.y);
        float2 dx2 = float2(cs2.x * dx.x - cs2.y * dx.y, cs2.y * dx.x + cs2.x * dx.y);
        float2 dy2 = float2(cs2.x * dy.x - cs2.y * dy.y, cs2.y * dy.x + cs2.x * dy.y);
        float2 dx3 = float2(cs3.x * dx.x - cs3.y * dx.y, cs3.y * dx.x + cs3.x * dx.y);
        float2 dy3 = float2(cs3.x * dy.x - cs3.y * dy.y, cs3.y * dy.x + cs3.x * dy.y);

        float h1 = Texture2DSampleGrad(RockHeight, RockHeightSampler, uv1, dx1, dy1).r;
        float h2 = Texture2DSampleGrad(RockHeight, RockHeightSampler, uv2, dx2, dy2).r;
        float h3 = Texture2DSampleGrad(RockHeight, RockHeightSampler, uv3, dx3, dy3).r;
        float3 hw = geo.HeightWeights(bw, float3(h1, h2, h3), 4.5);

        float3 c1 = Texture2DSampleGrad(RockColor, RockColorSampler, uv1, dx1, dy1).rgb;
        float3 c2 = Texture2DSampleGrad(RockColor, RockColorSampler, uv2, dx2, dy2).rgb;
        float3 c3 = Texture2DSampleGrad(RockColor, RockColorSampler, uv3, dx3, dy3).rgb;
        float3 bCol = c1 * hw.x + c2 * hw.y + c3 * hw.z;

        float2 n1 = Texture2DSampleGrad(RockNormalTex, RockNormalTexSampler, uv1, dx1, dy1).rg * 2.0 - 1.0;
        float2 n2 = Texture2DSampleGrad(RockNormalTex, RockNormalTexSampler, uv2, dx2, dy2).rg * 2.0 - 1.0;
        float2 n3 = Texture2DSampleGrad(RockNormalTex, RockNormalTexSampler, uv3, dx3, dy3).rg * 2.0 - 1.0;
        n1 = float2(cs1.x * n1.x + cs1.y * n1.y, -cs1.y * n1.x + cs1.x * n1.y);
        n2 = float2(cs2.x * n2.x + cs2.y * n2.y, -cs2.y * n2.x + cs2.x * n2.y);
        n3 = float2(cs3.x * n3.x + cs3.y * n3.y, -cs3.y * n3.x + cs3.x * n3.y);
        float2 bNorm = (n1 * hw.x + n2 * hw.y + n3 * hw.z) * lerp(0.55, 1.15, fineFade);

        float3 orm1 = Texture2DSampleGrad(RockORM, RockORMSampler, uv1, dx1, dy1).rgb;
        float3 orm2 = Texture2DSampleGrad(RockORM, RockORMSampler, uv2, dx2, dy2).rgb;
        float3 orm3 = Texture2DSampleGrad(RockORM, RockORMSampler, uv3, dx3, dy3).rgb;
        float3 bORM = orm1 * hw.x + orm2 * hw.y + orm3 * hw.z;
        float bH = h1 * hw.x + h2 * hw.y + h3 * hw.z;

        // 2) Meso-scale rock variation (broken up with different hex grid, 0.21x scale)
        float2 mv1, mv2, mv3;
        float3 mbw;
        float2 mst = st * 0.21 + float2(3.17, 1.83);
        geo.SimplexGrid(mst * 0.65, mv1, mv2, mv3, mbw);
        float2 muv1, muv2, mcs1, mcs2;
        geo.CellTransform(mv1 + 11.0, mst, muv1, mcs1);
        geo.CellTransform(mv2 + 11.0, mst, muv2, mcs2);
        float mw = mbw.x / max(mbw.x + mbw.y, 0.001);
        float2 mdx = dx * 0.21, mdy = dy * 0.21;
        float3 mc1 = Texture2DSampleGrad(RockColor, RockColorSampler, muv1, mdx, mdy).rgb;
        float3 mc2 = Texture2DSampleGrad(RockColor, RockColorSampler, muv2, mdx, mdy).rgb;
        float2 mn1 = Texture2DSampleGrad(RockNormalTex, RockNormalTexSampler, muv1, mdx, mdy).rg * 2.0 - 1.0;
        float2 mn2 = Texture2DSampleGrad(RockNormalTex, RockNormalTexSampler, muv2, mdx, mdy).rg * 2.0 - 1.0;
        mn1 = float2(mcs1.x * mn1.x + mcs1.y * mn1.y, -mcs1.y * mn1.x + mcs1.x * mn1.y);
        mn2 = float2(mcs2.x * mn2.x + mcs2.y * mn2.y, -mcs2.y * mn2.x + mcs2.x * mn2.y);
        bCol = lerp(bCol, lerp(mc2, mc1, mw), lerp(0.55, 0.24, medFade));
        bNorm += lerp(mn2, mn1, mw) * lerp(0.45, 0.28, medFade);

        // 3) Close-up micro-grit (2.9x rotated normal detail when walking on surface)
        float microMask = 1.0 - smoothstep(0.003, 0.022, footprint);
        [branch] if (microMask > 0.01)
        {
            float2 guv = float2(st.x * 2.65 - st.y * 1.42, st.x * 1.42 + st.y * 2.65) + float2(0.37, 0.71);
            float2 gn = Texture2DSampleGrad(RockNormalTex, RockNormalTexSampler, guv, dx * 3.0, dy * 3.0).rg * 2.0 - 1.0;
            bNorm += gn * (0.28 * microMask);
        }

        // 4) Secondary 4K Lunar Regolith / Dusty Surface (hex-bombed at 0.42x scale)
        float2 luv1, luv2, lcs1, lcs2;
        float2 lst = st * 0.42 + float2(5.41, 2.19);
        geo.CellTransform(v1 + 29.0, lst, luv1, lcs1);
        geo.CellTransform(v2 + 29.0, lst, luv2, lcs2);
        float lw = bw.x / max(bw.x + bw.y, 0.001);
        float2 ldx = dx * 0.42, ldy = dy * 0.42;
        float3 lc1 = Texture2DSampleGrad(LunarColor, LunarColorSampler, luv1, ldx, ldy).rgb;
        float3 lc2 = Texture2DSampleGrad(LunarColor, LunarColorSampler, luv2, ldx, ldy).rgb;
        float2 ln1 = Texture2DSampleGrad(LunarNormal, LunarNormalSampler, luv1, ldx, ldy).rg * 2.0 - 1.0;
        float2 ln2 = Texture2DSampleGrad(LunarNormal, LunarNormalSampler, luv2, ldx, ldy).rg * 2.0 - 1.0;
        ln1 = float2(lcs1.x * ln1.x + lcs1.y * ln1.y, -lcs1.y * ln1.x + lcs1.x * ln1.y);
        ln2 = float2(lcs2.x * ln2.x + lcs2.y * ln2.y, -lcs2.y * ln2.x + lcs2.x * ln2.y);
        float lr1 = Texture2DSampleGrad(LunarRough, LunarRoughSampler, luv1, ldx, ldy).r;
        float lr2 = Texture2DSampleGrad(LunarRough, LunarRoughSampler, luv2, ldx, ldy).r;

        float3 lCol = lerp(lc2, lc1, lw);
        float2 lNorm = lerp(ln2, ln1, lw) * 0.72;

        float3 bDelta = axis == 0 ? float3(0.0, bNorm.x * axisSign, bNorm.y)
                      : (axis == 1 ? float3(bNorm.x * axisSign, 0.0, bNorm.y)
                                   : float3(bNorm.x, bNorm.y * axisSign, 0.0));
        float3 lDelta = axis == 0 ? float3(0.0, lNorm.x * axisSign, lNorm.y)
                      : (axis == 1 ? float3(lNorm.x * axisSign, 0.0, lNorm.y)
                                   : float3(lNorm.x, lNorm.y * axisSign, 0.0));

        basaltCol += wt * bCol;
        lunarCol += wt * lCol;
        rockNormDelta += wt * bDelta;
        lunarNormDelta += wt * lDelta;
        basaltHeight += wt * bH;
        basaltRough += wt * bORM.g;
        basaltAO += wt * bORM.r;
        lunarRough += wt * lerp(lr2, lr1, lw);
    }
}

// Analytical procedural normal perturbation from micro-craters & ridged strata
float eps = 18.0;
float baseProcH = craterH * CraterStrength + strata * 0.24 + microStrata * 0.14 - crackLine * 0.22;
float hX = geo.EvaluateMicroCraters(wp + float3(eps, 0, 0), 0.00115).x * 0.65 * CraterStrength
         + geo.EvaluateMicroCraters(wp + float3(eps, 0, 0) + 31.4, 0.0034).x * 0.42 * CraterStrength
         + geo.RidgedFBM3((wp + float3(eps, 0, 0)) * 0.0038 + 5.7) * 0.14;
float hY = geo.EvaluateMicroCraters(wp + float3(0, eps, 0), 0.00115).x * 0.65 * CraterStrength
         + geo.EvaluateMicroCraters(wp + float3(0, eps, 0) + 31.4, 0.0034).x * 0.42 * CraterStrength
         + geo.RidgedFBM3((wp + float3(0, eps, 0)) * 0.0038 + 5.7) * 0.14;
float hZ = geo.EvaluateMicroCraters(wp + float3(0, 0, eps), 0.00115).x * 0.65 * CraterStrength
         + geo.EvaluateMicroCraters(wp + float3(0, 0, eps) + 31.4, 0.0034).x * 0.42 * CraterStrength
         + geo.RidgedFBM3((wp + float3(0, 0, eps)) * 0.0038 + 5.7) * 0.14;
float hC = craterH * CraterStrength + microStrata * 0.14;
float3 procGrad = float3(hX - hC, hY - hC, hZ - hC) * 1.85;
procGrad = procGrad - n * dot(n, procGrad);

// Physical Height-Lerp between exposed Icelandic cracked basalt & pooled lunar regolith dust
// Dust collects in low crevices, crater bowls, flat pads, and avoids steep slopes & high rock ribs!
float dustPool = saturate(padDust * 0.85 + craterDust * 0.48 + (1.0 - ashProvince) * 0.25 + DustAmount - 0.35);
dustPool *= (1.0 - slopeMask * 0.82);
float rockProtrusion = basaltHeight * 0.78 + strata * 0.22 - crackLine * 0.32;
float dustBlend = saturate((dustPool - rockProtrusion * 0.72 + 0.24) * 3.8);

// Realistic mineral & lunar color grading (deep iron basalt + dusty silicate regolith + subtle ochre/slate strata)
float bLum = dot(basaltCol, float3(0.2126, 0.7152, 0.0722));
float lLum = dot(lunarCol, float3(0.2126, 0.7152, 0.0722));

float3 basaltMineral = lerp(bLum.xxx, basaltCol, 0.48);
float3 provinceTint = lerp(float3(0.76, 0.80, 0.87), float3(1.10, 1.03, 0.94), ashProvince);
float3 ironVein = float3(0.42, 0.36, 0.31) * smoothstep(0.62, 0.92, strata) * slopeMask * 0.38;

float3 exposedBasalt = (basaltMineral * 0.92 + 0.014) * provinceTint * lerp(0.55, 1.38, ashProvince) + ironVein;
// Highlight sharp exposed edges/ridges subtly like fresh micrometeorite-chipped stone
float edgeHighlight = smoothstep(0.62, 0.92, basaltHeight) * (1.0 - dustBlend) * 0.14;
exposedBasalt *= (1.0 + edgeHighlight + 0.16 * slopeMask);

float3 regolithDust = lerp(lLum.xxx, lunarCol, 0.32) * float3(1.04, 1.01, 0.97) * lerp(0.62, 1.18, ashProvince) + 0.025;
// Slight lighter ejecta halo on fresh micro-crater rims
float rimBright = smoothstep(0.08, 0.35, craterH) * CraterStrength * 0.22;
regolithDust *= (1.0 + rimBright);

float3 albedo = lerp(exposedBasalt, regolithDust, dustBlend);

// Deep crevice & crater bowl contact darkening
float cavity = saturate((1.0 - basaltAO) * 1.45 + crackLine * 0.55 + saturate(-craterH) * 0.45 * CraterStrength);
float aoValue = clamp(1.0 - cavity * lerp(0.68, 0.32, dustBlend), 0.16, 1.0);
albedo *= lerp(0.42, 1.0, aoValue);

// Final contrast punch for harsh space lighting
albedo = saturate(pow(max(albedo, 0.0005), Contrast) * 1.12);

// Final World-Space Normal (4K rock + 4K lunar + procedural craters/ridges)
float3 texDelta = lerp(rockNormDelta * lerp(0.95, 1.30, slopeMask), lunarNormDelta, dustBlend * 0.78);
texDelta = texDelta - n * dot(n, texDelta);
RockNormal = normalize(n + texDelta - procGrad);

// Micro-glint mineral sparkle on exposed basalt crystals
float glintNoise = geo.Noise3(p * 0.48 + RockNormal * 3.5);
float microGlint = pow(saturate(glintNoise), 14.0) * (1.0 - dustBlend) * fineFade;

RockRoughness = clamp(lerp(basaltRough * 0.74 + 0.19, max(0.84, lunarRough * 0.95 + 0.12), dustBlend)
                    + 0.10 * cavity - 0.08 * slopeMask - microGlint * 0.42, 0.36, 0.98);
RockAO = aoValue;
RockSpecular = clamp(lerp(0.46, 0.22, dustBlend) + 0.14 * slopeMask + microGlint * 0.45 - cavity * 0.20, 0.10, 0.85);

return albedo;
"""

DISPLACEMENT_SHADER = SHARED_GEO_HLSL + """
FAsteroidGeo geo;

float3 p = Position - Center;
float3 radial = normalize(p);
float3 n = normalize(GeometryNormal);
float3 absN = abs(n);
float3 triW = pow(absN, 6.0);
triW /= max(triW.x + triW.y + triW.z, 0.0001);

// Identical domain warp to Pixel Shader so Nanite displaced rock slabs match Albedo/Normals 1:1
float3 warpA = float3(
    geo.FBM3(p * 0.00037 + float3(12.3, 4.1, 7.9)),
    geo.FBM3(p * 0.00041 + float3(41.7, 19.2, 2.5)),
    geo.FBM3(p * 0.00035 + float3(8.4, 63.1, 27.6))
) - 0.5;
float3 warpB = float3(
    geo.Noise3(p * 0.0019 + warpA * 2.1 + 13.7),
    geo.Noise3(p * 0.0023 + warpA * 2.1 + 37.1),
    geo.Noise3(p * 0.0017 + warpA * 2.1 + 61.9)
) - 0.5;

float3 wp = p + warpA * 420.0 + warpB * 75.0;
float tileScale = max(RockScale, 40.0);
float3 q = (p + warpB * 38.0) / tileScale;

// Sample 4K Heightmap at crisp Mip 0.5 (instead of blurry Mip 4.0!) using matching Hex Bombing
float basaltH = 0.0;
[unroll] for (int axis = 0; axis < 3; ++axis)
{
    float wt = triW[axis];
    [branch] if (wt > 0.05)
    {
        float2 st = axis == 0 ? q.yz : (axis == 1 ? q.xz : q.xy);
        float2 v1, v2, v3;
        float3 bw;
        geo.SimplexGrid(st * 0.55, v1, v2, v3, bw);
        float2 uv1, uv2, uv3, cs1, cs2, cs3;
        geo.CellTransform(v1, st, uv1, cs1);
        geo.CellTransform(v2, st, uv2, cs2);
        geo.CellTransform(v3, st, uv3, cs3);
        float h1 = Texture2DSampleLevel(HeightMap, HeightMapSampler, uv1, 0.5).r;
        float h2 = Texture2DSampleLevel(HeightMap, HeightMapSampler, uv2, 0.5).r;
        float h3 = Texture2DSampleLevel(HeightMap, HeightMapSampler, uv3, 0.5).r;
        float3 hw = geo.HeightWeights(bw, float3(h1, h2, h3), 4.5);
        basaltH += wt * (h1 * hw.x + h2 * hw.y + h3 * hw.z);
    }
}

// Sharp geological relief: ridged basalt shelves + 3D micro-craters + deep Voronoi fractures
float strata = geo.RidgedFBM3(wp * 0.00095 + float3(0.0, 0.0, radial.z * 2.4));
float microStrata = geo.RidgedFBM3(wp * 0.0038 + 5.7);
float3 craterMeso = geo.EvaluateMicroCraters(wp, 0.00115);
float3 craterSmall = geo.EvaluateMicroCraters(wp + 31.4, 0.0034);
float craterH = (craterMeso.x * 0.65 + craterSmall.x * 0.42) * CraterStrength;
float crackJitter = (geo.Noise3(wp * 0.0085 + 7.1) - 0.5) * 0.09;
float crackLine = 1.0 - smoothstep(0.02, 0.14, min(craterMeso.z, craterSmall.z * 1.15) + crackJitter);

float slopeMask = saturate(max(GroundMask.r, smoothstep(0.03, 0.22, 1.0 - saturate(dot(n, radial)))));
float padDust = smoothstep(0.06, 0.88, GroundMask.g);

// Combine crisp 4K cracked rock height + fractured strata + 3D impact craters - sharp crevices
float rockDisplacement = (basaltH - 0.5) * 0.85
                       + (strata - 0.45) * 0.36
                       + (microStrata - 0.45) * 0.22
                       + craterH * 0.48
                       - crackLine * 0.28;

// Keep building pads & smooth dust basins gently damped so structures sit cleanly,
// while exposed rock & slopes get dramatic full Nanite basalt relief
float amp = DisplacementStrength * lerp(1.0 + 0.35 * slopeMask, 0.34, padDust);
return saturate(0.5 + rockDisplacement * amp);
"""


def add_custom_input(expr, name):
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", name)
    inputs = list(expr.get_editor_property("inputs"))
    inputs.append(ci)
    expr.set_editor_property("inputs", inputs)


def add_custom_output(expr, name, out_type):
    co = unreal.CustomOutput()
    co.set_editor_property("output_name", name)
    co.set_editor_property("output_type", out_type)
    outputs = list(expr.get_editor_property("additional_outputs"))
    outputs.append(co)
    expr.set_editor_property("additional_outputs", outputs)


def build_realistic_asteroid_material():
    mel = unreal.MaterialEditingLibrary
    eal = unreal.EditorAssetLibrary

    mat_path = "/Game/Space/Materials/M_Asteroid_IcelandicCrackedRock"
    mat = eal.load_asset(mat_path)
    if not mat:
        raise RuntimeError(f"Could not load {mat_path}")

    tex_b = eal.load_asset("/Game/Space/Materials/IcelandicCrackedRock/T_tecmcizb_4K_B")
    tex_n = eal.load_asset("/Game/Space/Materials/IcelandicCrackedRock/T_tecmcizb_4K_N")
    tex_orm = eal.load_asset("/Game/Space/Materials/IcelandicCrackedRock/T_tecmcizb_4K_ORM")
    tex_h = eal.load_asset("/Game/Space/Materials/IcelandicCrackedRock/T_tecmcizb_4K_H")
    tex_lc = eal.load_asset("/Game/Space/Textures/LunarReference/T_LunarRock_Color")
    tex_ln = eal.load_asset("/Game/Space/Textures/LunarReference/T_LunarRock_Normal")
    tex_lr = eal.load_asset("/Game/Space/Textures/LunarReference/T_LunarRock_Roughness")

    for name, t in [
        ("T_tecmcizb_4K_B", tex_b), ("T_tecmcizb_4K_N", tex_n),
        ("T_tecmcizb_4K_ORM", tex_orm), ("T_tecmcizb_4K_H", tex_h),
        ("T_LunarRock_Color", tex_lc), ("T_LunarRock_Normal", tex_ln),
        ("T_LunarRock_Roughness", tex_lr),
    ]:
        if not t:
            raise RuntimeError(f"Missing required texture {name}")

    mel.delete_all_material_expressions(mat)

    # Enable Nanite Tessellation with high-relief displacement scaling (22 cm!)
    mat.set_editor_property("tangent_space_normal", False)
    mat.set_editor_property("enable_tessellation", True)
    disp_scale = unreal.DisplacementScaling()
    disp_scale.set_editor_property("magnitude", 22.0)
    disp_scale.set_editor_property("center", 0.5)
    mat.set_editor_property("displacement_scaling", disp_scale)
    disp_fade = unreal.DisplacementFadeRange()
    disp_fade.set_editor_property("start_size_pixels", 4.0)
    disp_fade.set_editor_property("end_size_pixels", 1.0)
    mat.set_editor_property("displacement_fade_range", disp_fade)

    def make(cls, x, y, **props):
        e = mel.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def connect(src, out_pin, dst, in_pin):
        if not mel.connect_material_expressions(src, out_pin, dst, in_pin):
            raise RuntimeError(f"Failed to connect {src.get_name()}.{out_pin} -> {dst.get_name()}.{in_pin}")

    # Shared geometry inputs
    n_wpos = make(unreal.MaterialExpressionWorldPosition, -900, -400)
    n_apos = make(unreal.MaterialExpressionActorPositionWS, -900, -280)
    n_vnorm = make(unreal.MaterialExpressionVertexNormalWS, -1100, -160)
    n_vinterp = make(unreal.MaterialExpressionVertexInterpolator, -880, -160)
    connect(n_vnorm, "", n_vinterp, "")
    n_vcol = make(unreal.MaterialExpressionVertexColor, -900, -40)

    # Tunable scalar parameters
    p_scale = make(unreal.MaterialExpressionScalarParameter, -900, 120, parameter_name="RockScale", default_value=175.0)
    p_crater = make(unreal.MaterialExpressionScalarParameter, -900, 220, parameter_name="CraterStrength", default_value=0.95)
    p_dust = make(unreal.MaterialExpressionScalarParameter, -900, 320, parameter_name="DustAmount", default_value=0.38)
    p_contrast = make(unreal.MaterialExpressionScalarParameter, -900, 420, parameter_name="Contrast", default_value=1.08)
    p_disp = make(unreal.MaterialExpressionScalarParameter, -900, 520, parameter_name="DisplacementStrength", default_value=1.05)

    # Texture Objects (explicit sampler types matching each texture's compression)
    st = unreal.MaterialSamplerType
    t_b = make(unreal.MaterialExpressionTextureObject, -620, -420, texture=tex_b, sampler_type=st.SAMPLERTYPE_COLOR)
    t_n = make(unreal.MaterialExpressionTextureObject, -620, -260, texture=tex_n, sampler_type=st.SAMPLERTYPE_NORMAL)
    t_orm = make(unreal.MaterialExpressionTextureObject, -620, -100, texture=tex_orm, sampler_type=st.SAMPLERTYPE_MASKS)
    t_h = make(unreal.MaterialExpressionTextureObject, -620, 60, texture=tex_h, sampler_type=st.SAMPLERTYPE_ALPHA)
    t_lc = make(unreal.MaterialExpressionTextureObject, -620, 220, texture=tex_lc, sampler_type=st.SAMPLERTYPE_COLOR)
    t_ln = make(unreal.MaterialExpressionTextureObject, -620, 380, texture=tex_ln, sampler_type=st.SAMPLERTYPE_NORMAL)
    t_lr = make(unreal.MaterialExpressionTextureObject, -620, 540, texture=tex_lr, sampler_type=st.SAMPLERTYPE_MASKS)

    # Pixel Shader Custom Node
    c_pix = make(
        unreal.MaterialExpressionCustom,
        -150, -180,
        description="Realistic Asteroid Surface (Hex-Bombed 4K Basalt + Lunar Regolith + Micro-Craters)",
        output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3,
        code=PIXEL_SHADER,
    )
    c_pix.set_editor_property("inputs", [])
    pix_inputs = [
        ("Position", n_wpos, ""),
        ("Center", n_apos, ""),
        ("GeometryNormal", n_vinterp, ""),
        ("GroundMask", n_vcol, ""),
        ("RockColor", t_b, ""),
        ("RockNormalTex", t_n, ""),
        ("RockORM", t_orm, ""),
        ("RockHeight", t_h, ""),
        ("LunarColor", t_lc, ""),
        ("LunarNormal", t_ln, ""),
        ("LunarRough", t_lr, ""),
        ("RockScale", p_scale, ""),
        ("CraterStrength", p_crater, ""),
        ("DustAmount", p_dust, ""),
        ("Contrast", p_contrast, ""),
    ]
    for nm, _, _ in pix_inputs:
        add_custom_input(c_pix, nm)

    c_pix.set_editor_property("additional_outputs", [])
    add_custom_output(c_pix, "RockNormal", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    add_custom_output(c_pix, "RockRoughness", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    add_custom_output(c_pix, "RockAO", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    add_custom_output(c_pix, "RockSpecular", unreal.CustomMaterialOutputType.CMOT_FLOAT1)

    for nm, src, out_pin in pix_inputs:
        connect(src, out_pin, c_pix, nm)

    # Displacement Custom Node
    c_disp = make(
        unreal.MaterialExpressionCustom,
        -150, 320,
        description="Realistic Asteroid Nanite Displacement (4K Height + Ridged Strata + Micro-Craters)",
        output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
        code=DISPLACEMENT_SHADER,
    )
    c_disp.set_editor_property("inputs", [])
    disp_inputs = [
        ("Position", n_wpos, ""),
        ("Center", n_apos, ""),
        ("GeometryNormal", n_vinterp, ""),
        ("GroundMask", n_vcol, ""),
        ("HeightMap", t_h, ""),
        ("RockScale", p_scale, ""),
        ("CraterStrength", p_crater, ""),
        ("DisplacementStrength", p_disp, ""),
    ]
    for nm, _, _ in disp_inputs:
        add_custom_input(c_disp, nm)
    for nm, src, out_pin in disp_inputs:
        connect(src, out_pin, c_disp, nm)

    # Connect all PBR + Nanite Displacement material outputs
    mel.connect_material_property(c_pix, "return", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(c_pix, "RockNormal", unreal.MaterialProperty.MP_NORMAL)
    mel.connect_material_property(c_pix, "RockRoughness", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(c_pix, "RockAO", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mel.connect_material_property(c_pix, "RockSpecular", unreal.MaterialProperty.MP_SPECULAR)
    mel.connect_material_property(c_disp, "", unreal.MaterialProperty.MP_DISPLACEMENT)

    errs = mel.recompile_material(mat)
    if errs:
        raise RuntimeError(f"Material compile errors: {errs}")
    eal.save_loaded_asset(mat)
    return {
        "material": mat.get_path_name(),
        "expressions": mel.get_num_material_expressions(mat),
        "tessellation": mat.get_editor_property("enable_tessellation"),
        "magnitude": mat.get_editor_property("displacement_scaling").get_editor_property("magnitude"),
    }


if __name__ == "__main__":
    print(build_realistic_asteroid_material())

LENS = """
HoleDirection = normalize(HoleDirection);
float3 warpedVector = CameraVector;
float alignment = dot(-CameraVector, HoleDirection);
[branch] if (Intensity > 0.0 && HorizonSin > 0.0 && alignment > 0.0)
{
    float3 tangent = -CameraVector - alignment * HoleDirection;
    float sinSq = min(HorizonSin * HorizonSin, 0.95);
    float radiusSq = dot(tangent, tangent) * (1.0 - sinSq) / max(alignment * alignment * sinSq, 1e-8);
    float weight = (1.0 - smoothstep(5.0, 20.25, radiusSq)) * saturate(Intensity * 4.0);
    float deflection = 1.65 * weight / max(radiusSq - 0.32, 0.43);
    warpedVector = normalize(CameraVector + tangent * deflection);
}
return warpedVector;
"""

SHADER = """
HoleDirection = normalize(HoleDirection);
struct FOrbitalFlow
{
    float Noise(float2 uv)
    {
        float2 cell = floor(uv);
        float2 f = frac(uv);
        f = f * f * (3.0 - 2.0 * f);
        float4 x = frac((cell.x + float4(0, 1, 0, 1)) * 0.1031);
        float4 y = frac((cell.y + float4(0, 0, 1, 1)) * 0.0973);
        float4 h = x * (y + 33.33) + y * (x + 19.19);
        h = frac((x + h) * (y + h));
        float2 row = lerp(h.xz, h.yw, f.x);
        return lerp(row.x, row.y, f.y);
    }

    float Strand(float frequency, float radius, float offset, float footprint)
    {
        float weight = 1.0 - smoothstep(0.2, 0.55, frequency * footprint);
        float wave = 0.5 + 0.5 * cos(6.2831853 * frequency * radius + offset);
        return lerp(0.375, wave * wave, weight);
    }
};

float3 viewRay = normalize(-CameraVector);
float pixelWidth = max(length(ddx(viewRay)), length(ddy(viewRay)));
float facing = dot(viewRay, HoleDirection);
float horizonTan = HorizonSin * rsqrt(max(1.0 - HorizonSin * HorizonSin, 0.05));
float limit = 4.0 * horizonTan;
[branch] if (Intensity <= 0.0 || HorizonSin <= 0.0 || facing < rsqrt(1.0 + limit * limit))
{
    return SkyColor;
}

float3 pole = abs(HoleDirection.z) < 0.9999 ? float3(0,0,1) : float3(1,0,0);
float3 east = normalize(cross(pole, HoleDirection));
float3 north = cross(HoleDirection, east);
float invScale = rcp(max(horizonTan * facing, 1e-5));
float2 tangentXY = float2(dot(viewRay, east), dot(viewRay, north)) * invScale;
float st, ct;
sincos(Tilt, st, ct);
float2 p = float2(dot(tangentXY, float2(ct, st)), dot(tangentXY, float2(-st, ct)));
float r = length(p);
float aa = max(pixelWidth * invScale, 0.001);
float shadow = 1.0 - smoothstep(0.994 - aa, 1.006 + aa, r);
float edge = abs(r - 1.0);
float width = max(0.013, aa * 0.65);
float photon = exp2(-edge * edge / (width * width)) * (0.013 / width);
float corona = exp2(-edge * 23.0) + 0.10 * exp2(-edge * 5.2);
corona *= smoothstep(0.64, 1.0, r);
float phaseAngle = Phase * 6.2831853;
float approaching = saturate(0.5 + 0.5 * p.x / max(r, 0.01));
float beam = lerp(0.52, 1.75, approaching * approaching);
float caustic = 0.90 + 0.10 * sin(p.x * 5.1 + p.y * 3.2 + phaseAngle + Seconds * 0.18);
float3 light = float3(1.0, 0.61, 0.22) * (photon * 11.0 * caustic);
light += float3(1.0, 0.245, 0.053) * (corona * 1.65);
light *= 0.55 + 0.65 * beam;

float opening = clamp(Inclination, 0.08, 0.5);
float lensHeightSq = p.y > 0.0 ? 0.99 : 0.87;
float slopeSq = opening * opening;
float b = lensHeightSq - slopeSq * p.x * p.x - p.y * p.y;
float solution = sqrt(b * b + 4.0 * slopeSq * lensHeightSq * p.x * p.x);
float radiusSq = max(0.0, 0.5 * (solution - b) / slopeSq);
float stretch = sqrt(slopeSq + lensHeightSq / max(radiusSq, 1e-5));
float2 orbit = float2(p.x, p.y / stretch);
float diskRadius = length(orbit);
float outer = 1.0 - smoothstep(2.1, 3.92, diskRadius);
[branch] if (outer > 0.0 && diskRadius > 1.04)
{
    FOrbitalFlow flow;
    float2 axis = orbit / diskRadius;
    float spin = phaseAngle + 0.14 * Seconds - 1.4 * log2(diskRadius)
               + 0.52 * sin(0.13 * Seconds + diskRadius * 2.3);
    float sn, cs;
    sincos(spin, sn, cs);
    float2 advected = float2(dot(axis, float2(cs, sn)), dot(axis, float2(-sn, cs)));
    float2 coords = float2(diskRadius * 5.0 + advected.x * 0.73, advected.y * 3.0 + advected.x);
    float eddy = flow.Noise(coords + Phase * 19.0);
    float fine = flow.Noise(coords * float2(3.9, 2.3) + eddy);
    float warped = diskRadius + 0.085 * (eddy - 0.5) + 0.023 * fine;
    float2 gradient = float2(axis.x * (lensHeightSq + slopeSq * radiusSq), p.y * diskRadius);
    float footprint = aa * length(gradient) / max(solution, 1e-4);
    float lanes = 0.59 * flow.Strand(5.7, warped, phaseAngle, footprint)
                + 0.28 * flow.Strand(13.2, warped, eddy * 4.0, footprint)
                + 0.13 * flow.Strand(32.4, warped, fine * 3.0, footprint);
    float inner = smoothstep(1.04, 1.19, warped);
    float heat = exp2(-1.85 * (diskRadius - 1.16));
    float rimWidth = max(0.034, footprint);
    float rim = exp2(-abs(warped - 1.22) / rimWidth) * 0.034 / rimWidth;
    float turbulence = pow(0.15 + 0.82 * eddy + 0.69 * fine, 2.0);
    float density = (0.045 + lanes * lanes * 2.7 + rim * 1.1) * turbulence;
    float visibility = (1.0 - shadow) * lerp(0.4, 1.0, smoothstep(-0.1, 0.35, p.y));
    float power = density * outer * inner * heat * visibility * beam;
    float3 gold = lerp(float3(1.0, 0.13, 0.024), float3(1.0, 0.63, 0.24), saturate(heat * 0.78 + rim * 0.3));
    light += gold * (power * 1.3);
}
float arc = abs(r - 1.085 - 0.064 * p.y);
light += float3(1.0, 0.35, 0.075) * exp2(-arc * 65.0) * (0.24 + 0.65 * beam);
float3 core = float3(0.004, 0.013, 0.024) * saturate(0.54 - 0.63 * p.y);
return lerp(SkyColor, core, shadow * saturate(Intensity * 4.0)) + Intensity * light * (1.0 - smoothstep(3.5, 4.0, r));
"""

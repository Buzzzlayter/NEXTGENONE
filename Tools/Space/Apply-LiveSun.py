import math
from pathlib import Path
import runpy

import unreal


ROOT = "/Game/Space"
LOOPS = (
    ((-0.31, -0.65, 0.70), (0.32, -0.93, -0.61), 0.15, 0.19, 0.020),
    ((0.845, 0.465, 0.26), (-0.22, 0.10, 0.98), 0.12, 0.15, 0.018),
    ((-0.35, -0.872, -0.284), (0.22, -0.26, 0.93), 0.105, 0.11, 0.018),
)
ACTIVE_REGIONS = (*(entry[0] for entry in LOOPS), (0.63, -0.72, -0.28), (0.70, -0.40, 0.59))

PHOTOSPHERE = """
struct FPlasmaNoise
{
    float4 Hash(int4 keys)
    {
        uint4 v = asuint(keys);
        v = (v ^ (v >> 16)) * 0x7feb352du;
        v = (v ^ (v >> 15)) * 0x846ca68bu;
        v ^= v >> 16;
        return float4(v & 0x00ffffffu) * (1.0 / 16777216.0);
    }

    float Sample(float3 position)
    {
        float3 cell = floor(position);
        float3 f = frac(position);
        f = f * f * (3.0 - 2.0 * f);
        int key = int(dot(cell, float3(1.0, 317.0, 1931.0)));
        float4 a = Hash(key + int4(0, 1, 317, 318));
        float4 b = Hash(key + int4(1931, 1932, 2248, 2249));
        float2 rows = lerp(lerp(a.xz, a.yw, f.x), lerp(b.xz, b.yw, f.x), f.z);
        return lerp(rows.x, rows.y, f.y);
    }
};

struct FActiveRegion
{
    float2 Sample(float3 direction, float3 axis, float radius, float phase, float3 cells)
    {
        axis = normalize(axis);
        float3 east = normalize(cross(float3(0, 0, 1), axis));
        float3 north = cross(axis, east);
        float2 local = float2(dot(direction, east), dot(direction, north));
        float2 shear = float2(local.x + local.y * 0.42, local.y * 1.53);
        float distance = length(shear) / radius + (cells.b - 0.5) * 0.14;
        float mask = smoothstep(0.82, 0.94, dot(direction, axis));
        float umbra = 1.0 - smoothstep(0.10, 0.29, distance);
        float penumbra = 1.0 - smoothstep(0.31, 0.58, distance);
        float spot = 0.70 * umbra + 0.30 * penumbra;
        float band = exp2(-15.0 * abs(distance - 0.72)) * (0.12 + 0.88 * cells.g);
        float ripple = 0.40 + 0.60 * smoothstep(0.15, 0.77, sin(local.x * 105.0 - local.y * 58.0 + phase) * 0.5 + 0.5);
        return float2(spot, band * ripple) * mask;
    }
};

float3 dir = normalize(LocalPosition);
float3 normal = normalize(SurfaceNormal);
float mu = saturate(dot(normal, normalize(CameraVector)));
float limb = 1.0 - LimbDarkening * (1.0 - mu);
float slow = Seconds * FlowSpeed;
float footprint = max(length(ddx(dir)), length(ddy(dir)));
float flowVisibility = 1.0 - smoothstep(0.017, 0.062, footprint);
FPlasmaNoise noise;

float3 axis = normalize(float3(0.19, 0.36, 1.0));
float latitude = dot(dir, axis);
float rotation = fmod(slow * 0.047, 6.2831853) + 0.11 * sin(4.0 * latitude + slow * 0.33);
float sine, cosine;
sincos(rotation, sine, cosine);
float3 carried = dir * cosine + cross(axis, dir) * sine + axis * latitude * (1.0 - cosine);
float3 currents = float3(
    noise.Sample(carried * 3.3 + float3(7.31, 1.7 + 0.8 * sin(slow * 0.14), 3.2)),
    noise.Sample(carried * 3.7 + float3(15.91 - 0.75 * sin(slow * 0.17), 8.6, 8.2)),
    noise.Sample(carried * 3.5 + float3(8.7, 9.3, 21.6 + 0.7 * cos(slow * 0.19)))) - 0.5;
float3 tangentFlow = currents - carried * dot(currents, carried);
float3 eddies = cross(carried, tangentFlow);
float surge = slow * 1.94 + 8.0 * dot(currents,axis) + 3.0 * latitude;
float3 convection = tangentFlow * sin(surge) + eddies * cos(surge * 0.73);
float3 flow = carried * 10.4 + tangentFlow * 2.45 + convection * 0.83;
float hotRegions = noise.Sample(flow * 0.48 + float3(2.5, 5.2, 17.3));
float stream = noise.Sample(flow * 1.1 + float3(0.3, -0.5, 0.8) * sin(slow * 0.18));
float ripples = noise.Sample(flow * 2.7 + float3(8.2, 1.8, 11.6));
float fray = noise.Sample(flow * 6.7 + float3(13.9, 4.7, 3.8));
fray = lerp(0.5, fray, flowVisibility);
float ridge = stream + (ripples - 0.5) * 0.19 + (fray - 0.5) * 0.10 - 0.56;
float veinWidth = 0.031 + fwidth(ridge) * 0.45;
float veins = exp2(-1.6 * (ridge / veinWidth) * (ridge / veinWidth));
veins *= smoothstep(0.34, 0.81, hotRegions * 0.7 + ripples * 0.3) * flowVisibility;

float3 pos = carried * 1.4 + tangentFlow * 0.12;
float3 weights = pow(abs(dir), 5.0);
weights /= max(dot(weights, float3(1, 1, 1)), 0.0001);
float3 cellsX = Texture2DSample(Granules, GranulesSampler, pos.yz + float2(0.21, 0.73)).rgb;
float3 cellsY = Texture2DSample(Granules, GranulesSampler, pos.zx + float2(0.37, 0.11)).rgb;
float3 cellsZ = Texture2DSample(Granules, GranulesSampler, pos.xy + float2(0.63, 0.39)).rgb;
float3 cells = cellsX * weights.x + cellsY * weights.y + cellsZ * weights.z;
float detail = 1.0 - smoothstep(0.40, 1.15, footprint * 160.0);
float granulation = (cells.r - 0.5) * 0.26 * detail;
float poreDetail = 1.0 - smoothstep(0.75, 1.65, footprint * 74.0);
float pores = pow(saturate(1.0 - noise.Sample(carried * 74.0 + 5.2)), 3.0);
granulation -= pores * 0.16 * poreDetail;

FActiveRegion regions;
float2 active = regions.Sample(dir, REGION_0, 0.158, slow + 1.1, cells);
active = max(active, regions.Sample(dir, REGION_1, 0.120, -slow + 3.8, cells));
active = max(active, regions.Sample(dir, REGION_2, 0.142, slow + 5.7, cells));
active = max(active, regions.Sample(dir, REGION_3, 0.158, -slow + 0.2, cells));
active = max(active, regions.Sample(dir, REGION_4, 0.105, slow + 2.4, cells));
active = max(active, regions.Sample(dir, float3(-0.15, 0.19, 0.97), 0.154, slow * 0.28 + 0.9, cells));
active = max(active, regions.Sample(dir, float3(0.32, -0.85, 0.41), 0.141, slow * 0.35 + 2.2, cells));
active = max(active, regions.Sample(dir, float3(0.45, -0.87, 0.20), 0.066, slow * 0.43 + 0.6, cells));
active = max(active, regions.Sample(dir, float3(-0.88, 0.39, -0.27), 0.143, slow * 0.22, cells));
active = max(active, regions.Sample(dir, float3(-0.90, 0.34, -0.24), 0.070, slow * 0.31, cells));
active = max(active, regions.Sample(dir, float3(-0.54, 0.84, 0.05), 0.115, slow * 0.21, cells));
float plage = smoothstep(0.48, 0.77, noise.Sample(carried * 5.4 + float3(18.9, 6.7, 12.3)));
float activeFade = 1.0 - smoothstep(0.016, 0.052, footprint);
float spot = active.x * activeFade;
float filament = active.y * activeFade;

float3 thermal = BlackBodyColor / max(max(BlackBodyColor.r, BlackBodyColor.g), max(BlackBodyColor.b, 0.0001));
float3 spectrum = thermal * WarmGrade.rgb;
float grain = (noise.Sample(carried * 38.0 + tangentFlow * 1.8 + convection * 2.4 + 8.0) - 0.5) * (1.0 - smoothstep(0.012, 0.034, footprint));
float plume = smoothstep(0.47, 0.84, stream * 0.65 + hotRegions * 0.35) * (0.5 + 0.5 * sin(surge * 1.5));
float heat = saturate(0.51 + 0.23 * (hotRegions - 0.5) + 0.44 * (stream - 0.5)
    + 0.52 * (ripples - 0.5) * flowVisibility + 0.39 * (fray - 0.5)
    + 1.04 * grain + granulation + 0.13 * veins + 0.12 * filament - 0.42 * spot + 0.06 * plage + 0.34 * plume);
float3 gold = lerp(float3(1.05, 0.205, 0.002), float3(2.36, 1.22, 0.001), heat);
gold += float3(0.25, 0.34, 0.003) * smoothstep(0.46, 0.92, heat);
gold += float3(1.7, 0.94, 0.08) * plume * (0.35 + veins);
float rim = pow(1.0 - mu, 2.0);
return (gold * lerp(float3(1,1,1), spectrum, 0.12) * limb + float3(0.52, 0.61, 0.002) * rim) * EmissiveGain;
"""

CORONA = """
struct FCoronaCloud
{
    float Noise(float2 p)
    {
        float2 i = floor(p);
        float2 f = frac(p);
        f = f*f*(3.0-2.0*f);
        float4 x = frac((i.x + float4(0,1,0,1)) * 0.1031);
        float4 y = frac((i.y + float4(0,0,1,1)) * 0.0973);
        float4 h = x*(y+33.33) + y*(x+19.19);
        h = frac((x+h)*(y+h));
        float2 rows = lerp(h.xz,h.yw,f.x);
        return lerp(rows.x,rows.y,f.y);
    }
};
float2 p = (UV*2.0-1.0) / max(DiskRadiusUV,0.001);
float r = length(p);
float h = max(0.0,r-1.0);
float px = max(fwidth(p.x),fwidth(p.y));
float2 q = float2(dot(p,float2(0.8,-0.6)), dot(p,float2(0.6,0.8)));
float t = radians(Seconds * CoronaRotationSpeed);
float fireTime = Seconds * CoronaRotationSpeed * 2.2;
float2 drift = float2(sin(t),cos(t))*0.22;
FCoronaCloud fog;
float2 uv = q*float2(0.75,1.35);
float2 warp = float2(fog.Noise(uv+drift+13.3),fog.Noise(uv-drift+28.7))-0.5;
float2 v = uv + 0.62*warp + 0.046 * sin(uv.yx * 4.7 + fireTime * float2(0.53, -0.37));
float a = fog.Noise(v*1.7 + 4.2);
float b = fog.Noise(v*float2(3.1,5.3) + a*1.6 + drift);
float c = fog.Noise(v*float2(7.7,12.4) + b*1.3);
float fine = fog.Noise(v*float2(18.5,31.0) + c*1.5);
float dust = (a-0.5)*0.45 + (b-0.5)*0.23 + (c-0.5)*0.12 + (fine-0.5)*0.053;
float band = abs(q.y + 0.18*warp.y) - 1.28 + 0.10*q.x*q.x + dust;
float edge = exp2(-abs(band)*20.0);
float channel = 1.0-smoothstep(-0.2,0.085,band);
float bias = saturate(0.53+0.43*p.x+0.06*p.y);
float cavity = length(float2(p.x-0.19,p.y-0.16)) + dust*1.25;
float split = smoothstep(1.34,1.52,cavity);
float ribbon = exp2(-abs(cavity-1.48)*26.0);
float cloud = saturate(0.54 + dust*2.7 + 0.23*warp.y);
float gas = exp2(-2.95*h) * (0.18 + channel*0.82) * (0.25 + 1.2*cloud) * (0.14 + bias);
float dustWall = p.x + 0.79 - 0.28*p.y + 0.76*dust + 0.15*warp.x;
float shade = 0.1 + 0.9*smoothstep(-0.15,0.12,dustWall);
gas *= (1.0-0.78*split) * shade;
float3 color = float3(1.0,0.069,0.008)*gas;
color += float3(1.0,0.105,0.013)*(edge*0.34+ribbon*0.65)*(0.18 + b)*exp2(-2.8*h);
color += float3(1.0,0.094,0.002)*exp2(-5.4*h)*(0.06+bias*1.15);
color += float3(1.0,0.28,0.002)*exp2(-22.0*h)*(0.18 + c*0.6);
color += float3(1.0,0.16,0.016) * exp2(-abs(dustWall)*28.0 - 2.8*h)*cloud*0.46*channel;
float strands = saturate(0.5+1.9*dust+0.12*fine);
color += float3(0.11,0.024,0.008)*strands*strands*exp2(-0.78*h)*channel;
float2 st = p*18.0;
float2 id = floor(st);
float2 rnd = frac(sin(float2(dot(id,float2(17,89)),dot(id,float2(113,29))))*4375.52);
float2 delta = frac(st)-0.25-0.5*rnd;
float width = clamp(px*9.0,0.063,0.19);
color += float3(1.0,0.55,0.24)*smoothstep(0.965,0.997,rnd.x)*exp2(-dot(delta,delta)/(width*width)-1.0*h)*0.0018/(width*width);
float fringe = 0.045*(fine + c + b - 1.4);
color += float3(1.0,0.61,0.003)*exp2(-abs(h-fringe)*72.0)*1.3;
[branch] if (h < 0.56 && r > 0.90)
{
    float2 radial = p / r;
    float2 tangent = float2(-radial.y, radial.x);
    float zone = fog.Noise(radial * 4.7 + 0.37 * float2(sin(fireTime),cos(fireTime)));
    float curl = sin(radial.x * 7.3 + radial.y * 5.1 + fireTime * 0.73);
    float twist = h * (zone - 0.5) * 0.92 + h * h * curl * 1.45
                + 0.026 * sin(fireTime * 2.1 + radial.y * 13.0 + h * 16.0);
    float2 bent = normalize(radial + tangent * twist);
    float2 travel = float2(h * 6.8 - fireTime * 1.45, h * 3.4 - fireTime * 0.67);
    float tongue = fog.Noise(bent * 15.0 + travel);
    float streak = lerp(fog.Noise(bent * 31.0 + travel * 1.84 + tongue), 0.5, smoothstep(0.018,0.055,px));
    float filament = lerp(fog.Noise(bent * 67.0 + travel * 3.1 + streak), 0.5, smoothstep(0.008,0.025,px));
    float eruption = smoothstep(0.53, 0.93, zone) * smoothstep(0.26, 0.81, tongue);
    float height = 0.026 + 0.12 * tongue * streak + 0.28 * eruption;
    float fuel = saturate(1.0 - h / height + (filament - 0.5) * 0.40);
    float heat = fuel * (0.42 + 0.85 * streak + 0.34 * filament);
    float3 plasma = lerp(float3(1.0,0.065,0.002),float3(1.0,0.68,0.008),saturate(heat * heat));
    color += plasma * (heat * 2.1 + eruption * exp2(-h*7.0) * 2.0) * (1.0 - smoothstep(0.31,0.50,h));
    color += float3(1.0,0.17,0.003) * eruption * exp2(-h * 5.0) * (1.0 - smoothstep(0.28,0.55,h));
}
return color * smoothstep(0.95,1.0,r+px*0.25) * (1.0-smoothstep(3.1,4.6,r));
"""

RIBBON = """
float across = abs(UV.y * 2.0 - 1.0);
float width = fwidth(UV.y);
float resolved = 1.0 - smoothstep(0.26, 1.06, width);
float profile = 0.71 * exp2(-17.0 * across * across) + 0.16 * exp2(-5.4 * across * across);
float feet = smoothstep(0.02, 0.15, UV.x) * (1.0 - smoothstep(0.85, 0.98, UV.x));
float current = 0.74 + 0.24 * sin(UV.x * 22.0 - Seconds * 0.61) + 0.11 * sin(UV.x * 56.0 + Seconds * 0.34);
return float3(1.0, 0.51, 0.22) * (2.4 * profile * resolved * feet * current);
"""


def unit(v):
    length = math.sqrt(sum(x * x for x in v))
    return tuple(x / length for x in v)


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def make_surface(h, granules):
    slot = unreal.MaterialProperty.MP_EMISSIVE_COLOR
    material, create = h["new_material"]("M_LivePhotosphere", slot)
    code = PHOTOSPHERE
    for index, direction in enumerate(ACTIVE_REGIONS):
        code = code.replace(f"REGION_{index}", "float3(" + ", ".join(str(x) for x in direction) + ")")
    if not create:
        custom = unreal.MaterialEditingLibrary.get_material_property_input_node(material, slot)
        if not isinstance(custom, unreal.MaterialExpressionCustom):
            raise RuntimeError("M_LivePhotosphere has no Custom expression on Emissive Color.")
        custom.set_editor_property("code", code)
        h["finish_material"](material)
        return material
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    node = h["node"]
    world = node(material, unreal.MaterialExpressionWorldPosition, -950, -240)
    coords = unreal.MaterialPositionTransformSource
    local = node(material, unreal.MaterialExpressionTransformPosition, -710, -240,
                 transform_source_type=coords.TRANSFORMPOSSOURCE_WORLD, transform_type=coords.TRANSFORMPOSSOURCE_LOCAL)
    h["connect"](world, "", local, "")
    view = node(material, unreal.MaterialExpressionCameraVectorWS, -710, -80)
    normal = node(material, unreal.MaterialExpressionPixelNormalWS, -710, 50)
    seconds = node(material, unreal.MaterialExpressionTime, -710, 180)
    masks = node(material, unreal.MaterialExpressionTextureObject, -710, 300, texture=granules,
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    temperature = node(material, unreal.MaterialExpressionScalarParameter, -940, 530,
                       parameter_name="PhotosphereKelvin", default_value=5770.0)
    blackbody = node(material, unreal.MaterialExpressionBlackBody, -710, 530)
    h["connect"](temperature, "", blackbody, "")
    warm = node(material, unreal.MaterialExpressionVectorParameter, -710, 680, parameter_name="WarmGrade",
                default_value=unreal.LinearColor(1.0, 0.86, 0.68, 1.0))
    sources = [("LocalPosition", local, ""), ("CameraVector", view, ""), ("SurfaceNormal", normal, ""),
               ("Seconds", seconds, ""), ("Granules", masks, ""), ("BlackBodyColor", blackbody, ""), ("WarmGrade", warm, "")]
    for index, (parameter, value) in enumerate((("EmissiveGain", 1.65), ("LimbDarkening", 0.50), ("FlowSpeed", 0.42))):
        scalar = node(material, unreal.MaterialExpressionScalarParameter, -710, 860 + index * 100,
                      parameter_name=parameter, default_value=value)
        sources.append((parameter, scalar, ""))
    h["output"](h["shader"](material, code, sources), "", slot)
    h["finish_material"](material)
    return material


def make_additive(h, name, code, corona=False):
    slot = unreal.MaterialProperty.MP_EMISSIVE_COLOR
    material, create = h["new_material"](name, slot)
    if not create:
        if corona:
            custom = unreal.MaterialEditingLibrary.get_material_property_input_node(material, slot)
            if not isinstance(custom, unreal.MaterialExpressionCustom):
                raise RuntimeError(f"{name} has no Custom expression on Emissive Color.")
            inputs = list(custom.get_editor_property("inputs"))
            if not any(str(entry.get_editor_property("input_name")) == "CoronaRotationSpeed" for entry in inputs):
                rotation = make_corona_rotation_parameter(h, material)
                entry = unreal.CustomInput()
                entry.set_editor_property("input_name", "CoronaRotationSpeed")
                inputs.append(entry)
                custom.set_editor_property("inputs", inputs)
                h["connect"](rotation, "", custom, "CoronaRotationSpeed")
            custom.set_editor_property("code", code)
            h["finish_material"](material)
        return material
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("two_sided", True)
    node = h["node"]
    uv = node(material, unreal.MaterialExpressionTextureCoordinate, -640, -175)
    seconds = node(material, unreal.MaterialExpressionTime, -640, 50)
    sources = [("UV", uv, ""), ("Seconds", seconds, "")]
    if corona:
        disk = node(material, unreal.MaterialExpressionScalarParameter, -640, 195,
                    parameter_name="DiskRadiusUV", default_value=50.0 / (60.0 * 4.5))
        sources.append(("DiskRadiusUV", disk, ""))
        sources.append(("CoronaRotationSpeed", make_corona_rotation_parameter(h, material), ""))
    h["output"](h["shader"](material, code, sources), "", slot)
    h["finish_material"](material)
    return material


def make_corona_rotation_parameter(h, material):
    return h["node"](material, unreal.MaterialExpressionScalarParameter, -640, 320,
                     parameter_name="CoronaRotationSpeed", default_value=8.0)


def instance(h, name, parent, scalars=None):
    folder = ROOT + "/Materials"
    assets = unreal.EditorAssetLibrary
    path = folder + "/" + name
    if assets.does_asset_exist(path):
        material = assets.load_asset(path)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        if not material:
            raise RuntimeError(f"Could not create {path}.")
        unreal.MaterialEditingLibrary.set_material_instance_parent(material, parent)
    for parameter, value in (scalars or {}).items():
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(material, parameter, value)
    h["save"](material)
    return material


def make_loop_mesh(h, material):
    assets = unreal.EditorAssetLibrary
    path = ROOT + "/Meshes/SM_SolarProminenceRibbons"
    if assets.does_asset_exist(path):
        return assets.load_asset(path)
    mesh = unreal.DynamicMesh()
    mesh.set_num_uv_sets(1)
    steps = 40

    def triangle(vertices):
        ids = unreal.IntVector(*(vertex[0] for vertex in vertices))
        _, index = mesh.add_triangle_to_mesh(ids, defer_change_notifications=True)
        if index < 0:
            raise RuntimeError("Invalid prominence triangle.")
        value = unreal.GeometryScriptUVTriangle()
        for corner, (_, uv) in enumerate(vertices):
            value.set_editor_property(f"uv{corner}", uv)
        _, valid = mesh.set_mesh_triangle_u_vs(0, index, value, True)
        if not valid:
            raise RuntimeError("Invalid prominence UVs.")

    for axis, approximate_tangent, span, height, width in LOOPS:
        axis = unit(axis)
        plane_normal = unit(cross(axis, approximate_tangent))
        tangent = cross(plane_normal, axis)
        for crossed in (False, True):
            previous = None
            for segment in range(steps + 1):
                t = segment / steps
                angle = span * (2.0 * t - 1.0)
                direction = tuple(a * math.cos(angle) + b * math.sin(angle) for a, b in zip(axis, tangent))
                arch = math.sin(math.pi * t)
                radius = 50.0 * (0.997 + height * arch**0.82 * (0.83 + 0.34 * t))
                side = direction if crossed else plane_normal
                half_width = 50.0 * width * (0.68 + 0.32 * arch)
                pair = []
                for sign, v in ((-1.0, 0.0), (1.0, 1.0)):
                    point = unreal.Vector(*(d * radius + sign * n * half_width for d, n in zip(direction, side)))
                    _, index = mesh.add_vertex_to_mesh(point, True)
                    pair.append((index, unreal.Vector2D(t, v)))
                if previous:
                    triangle((previous[0], previous[1], pair[0]))
                    triangle((previous[1], pair[1], pair[0]))
                previous = pair
    mesh.set_per_vertex_normals()
    options = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
    options.set_editor_property("enable_collision", False)
    options.set_editor_property("enable_nanite", False)
    result, outcome = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh, path, options)
    if not result:
        raise RuntimeError(f"Could not create the solar ribbons: {outcome}")
    result.set_material(0, material)
    h["save"](result)
    return result


def main(use_ribbons=False):
    h = runpy.run_path(str(Path(__file__).with_name("Apply-LunarReference.py")))
    definition = unreal.EditorAssetLibrary.load_asset(ROOT + "/DA_SolarSystem")
    if not definition:
        raise RuntimeError("The solar system definition is unavailable.")
    sun = definition.get_editor_property("sun")
    previous_ribbon = sun.get_editor_property("ring_mesh")
    if previous_ribbon and previous_ribbon.get_name() != "SM_SolarProminenceRibbons":
        raise RuntimeError("The Sun already uses this attachment slot.")
    multiplier = 4.0
    sun_mesh = sun.get_editor_property("mesh")
    if not sun_mesh:
        raise RuntimeError("The Sun needs a sphere.")
    granules = h["import_texture"]("T_PlasmaGranules_Masks.png", unreal.TextureCompressionSettings.TC_MASKS, False, True)
    disk = instance(h, "MI_LivePhotosphere", make_surface(h, granules), {"EmissiveGain": 1.08, "LimbDarkening": 0.12})
    bounds = sun_mesh.get_bounds().box_extent
    disk_radius = max(bounds.x, bounds.y, bounds.z)
    corona = instance(h, "MI_LiveSolarCorona", make_additive(h, "M_LiveSolarCorona", CORONA, corona=True),
                     {"DiskRadiusUV": disk_radius / (60.0 * multiplier), "CoronaRotationSpeed": 0.45})
    ribbon_material = make_additive(h, "M_SolarProminenceRibbon", RIBBON) if use_ribbons else None
    ribbons = make_loop_mesh(h, ribbon_material) if use_ribbons else None
    with unreal.ScopedEditorTransaction("Install the live Sun and corona"):
        definition.modify()
        sun.set_editor_property("material", disk)
        sun.set_editor_property("ring_mesh", ribbons)
        sun.set_editor_property("ring_material", ribbon_material)
        sun.set_editor_property("ring_scale", 1.0)
        sun.set_editor_property("ring_tilt", unreal.Rotator())
        definition.set_editor_property("sun", sun)
        definition.set_editor_property("sun_glare_material", corona)
        definition.set_editor_property("sun_glare_radius_multiplier", multiplier)
        h["save"](definition)
    return [asset.get_path_name() for asset in (disk, corona, ribbons) if asset]


if __name__ == "__main__":
    unreal.log(str(main()))

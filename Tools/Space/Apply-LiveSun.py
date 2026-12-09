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
        float spot = 1.0 - smoothstep(0.13, 0.62, distance);
        float band = exp2(-15.0 * abs(distance - 0.72)) * (0.12 + 0.88 * cells.g);
        float ripple = 0.40 + 0.60 * smoothstep(0.15, 0.77, sin(local.x * 105.0 - local.y * 58.0 + phase) * 0.5 + 0.5);
        return float2(spot, band * ripple) * mask;
    }
};

float3 dir = normalize(LocalPosition);
float3 normal = normalize(SurfaceNormal);
float mu = saturate(dot(normal, normalize(CameraVector)));
float limb = 1.0 - LimbDarkening * (1.0 - pow(mu, 0.68));
float slow = Seconds * FlowSpeed;
float footprint = max(length(ddx(dir)), length(ddy(dir)));
float flowVisibility = 1.0 - smoothstep(0.017, 0.062, footprint);
FPlasmaNoise noise;

float3 axis = normalize(float3(0.19, 0.36, 1.0));
float latitude = dot(dir, axis);
float rotation = fmod(slow * 0.13, 6.2831853) + 0.16 * sin(4.0 * latitude + slow * 0.21);
float sine, cosine;
sincos(rotation, sine, cosine);
float3 carried = dir * cosine + cross(axis, dir) * sine + axis * latitude * (1.0 - cosine);
float3 currents = float3(
    noise.Sample(carried * 3.3 + float3(7.31, 1.7 + 0.8 * sin(slow * 0.14), 3.2)),
    noise.Sample(carried * 3.7 + float3(15.91 - 0.75 * sin(slow * 0.17), 8.6, 8.2)),
    noise.Sample(carried * 3.5 + float3(8.7, 9.3, 21.6 + 0.7 * cos(slow * 0.19)))) - 0.5;
float3 tangentFlow = currents - carried * dot(currents, carried);
float3 flow = carried * 10.4 + tangentFlow * 4.1;
float hotRegions = noise.Sample(flow * 0.48 + float3(2.5, 5.2, 17.3));
float stream = noise.Sample(flow * 1.1 + float3(0.3, -0.5, 0.8) * sin(slow * 0.18));
float ripples = noise.Sample(flow * 2.7 + float3(8.2, 1.8, 11.6));
float fray = noise.Sample(flow * 6.7 + float3(13.9, 4.7, 3.8));
fray = lerp(0.5, fray, flowVisibility);
float heat = smoothstep(0.24, 0.78, hotRegions * 0.40 + stream * 0.32 + ripples * 0.21 + fray * 0.07);
heat = lerp(0.61, heat, 0.27 + flowVisibility * 0.73);
float ridge = stream + (ripples - 0.5) * 0.19 + (fray - 0.5) * 0.10 - 0.56;
float veinWidth = 0.031 + fwidth(ridge) * 0.45;
float veins = exp2(-1.6 * (ridge / veinWidth) * (ridge / veinWidth));
veins *= smoothstep(0.34, 0.81, hotRegions * 0.7 + ripples * 0.3) * flowVisibility;

float3 pos = flow * 0.225;
float3 weights = pow(abs(dir), 5.0);
weights /= max(dot(weights, float3(1, 1, 1)), 0.0001);
float3 cellsX = Texture2DSample(Granules, GranulesSampler, pos.yz + float2(0.21, 0.73)).rgb;
float3 cellsY = Texture2DSample(Granules, GranulesSampler, pos.zx + float2(0.37, 0.11)).rgb;
float3 cellsZ = Texture2DSample(Granules, GranulesSampler, pos.xy + float2(0.63, 0.39)).rgb;
float3 cells = cellsX * weights.x + cellsY * weights.y + cellsZ * weights.z;
float detail = 1.0 - smoothstep(0.52, 1.25, footprint * 59.0);
float granulation = (cells.r - 0.5) * 0.19 * detail;

FActiveRegion regions;
float2 active = regions.Sample(dir, REGION_0, 0.158, slow + 1.1, cells);
active = max(active, regions.Sample(dir, REGION_1, 0.120, -slow + 3.8, cells));
active = max(active, regions.Sample(dir, REGION_2, 0.142, slow + 5.7, cells));
active = max(active, regions.Sample(dir, REGION_3, 0.158, -slow + 0.2, cells));
active = max(active, regions.Sample(dir, REGION_4, 0.105, slow + 2.4, cells));
float activeFade = 1.0 - smoothstep(0.028, 0.072, footprint);
float spot = active.x * activeFade;
float filament = active.y * activeFade;

float3 thermal = BlackBodyColor / max(max(BlackBodyColor.r, BlackBodyColor.g), max(BlackBodyColor.b, 0.0001));
float3 spectrum = thermal * WarmGrade.rgb;
float3 coolPlasma = float3(0.72, 0.31, 0.115);
float3 hotPlasma = float3(1.0, 0.91, 0.66);
float3 quiet = spectrum * lerp(coolPlasma, hotPlasma, heat)
    * (0.75 + 0.74 * heat + granulation) * (1.0 - 0.36 * spot);
float3 brightFlow = float3(1.0, 0.86, 0.61) * (0.55 * veins + 0.45 * filament);
return max(0.0, quiet + brightFlow) * limb * EmissiveGain;
"""

CORONA = """
float2 p = UV * 2.0 - 1.0;
float radius = length(p) / max(DiskRadiusUV, 0.001);
float h = max(0.0, radius - 1.0);
float rotation = radians(fmod(Seconds * CoronaRotationSpeed, 360.0));
float azimuth = atan2(p.y, p.x) - rotation;
float arc = 0.53 + 0.22 * sin(azimuth * 3.0 + 1.15) + 0.19 * sin(azimuth * 7.0 - 2.25);
float edgeNoise = 0.011 * sin(azimuth * 17.0 + 0.8 * sin(azimuth * 6.0))
                + 0.006 * sin(azimuth * 39.0 + Seconds * 0.17);
float chromosphere = exp2(-93.0 * abs(radius - (1.031 + edgeNoise))) * (0.17 + 0.72 * arc * arc);
float bentAzimuth = azimuth + h * (0.53 + 0.53 * sin(azimuth * 3.0 + 0.6));
float streamers = pow(saturate(0.42 + 0.30 * sin(bentAzimuth * 2.0 + 0.8)
                               + 0.25 * sin(bentAzimuth * 5.0 - 0.62) + 0.15 * sin(bentAzimuth * 11.0 + 1.9)), 3.1);
float halo = exp2(-15.0 * h) * (0.060 + 0.13 * arc);
float tails = exp2(-7.3 * h) * streamers * (0.14 + 0.065 * sin(bentAzimuth * 13.0 + h * 2.0));
float pixelRadius = max(fwidth(p.x), fwidth(p.y)) / max(DiskRadiusUV, 0.001);
float edgeFade = 1.0 - smoothstep(0.06, 0.19, pixelRadius);
float3 inner = float3(1.0, 0.37, 0.14) * chromosphere * edgeFade;
float3 outer = float3(1.0, 0.76, 0.48) * (halo + tails);
return (inner + outer) * smoothstep(0.977, 1.018, radius) * (1.0 - smoothstep(1.5, 2.25, radius));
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


def main():
    h = runpy.run_path(str(Path(__file__).with_name("Apply-LunarReference.py")))
    definition = unreal.EditorAssetLibrary.load_asset(ROOT + "/DA_SolarSystem")
    if not definition:
        raise RuntimeError("The solar system definition is unavailable.")
    sun = definition.get_editor_property("sun")
    previous_ribbon = sun.get_editor_property("ring_mesh")
    if previous_ribbon and previous_ribbon.get_name() != "SM_SolarProminenceRibbons":
        raise RuntimeError("The Sun already uses this attachment slot.")
    multiplier = definition.get_editor_property("sun_glare_radius_multiplier")
    sun_mesh = sun.get_editor_property("mesh")
    if not sun_mesh or multiplier <= 0.0:
        raise RuntimeError("The Sun needs a sphere and a positive corona size.")
    granules = h["import_texture"]("T_PlasmaGranules_Masks.png", unreal.TextureCompressionSettings.TC_MASKS, False, True)
    disk = instance(h, "MI_LivePhotosphere", make_surface(h, granules), {"EmissiveGain": 1.65, "LimbDarkening": 0.50})
    bounds = sun_mesh.get_bounds().box_extent
    disk_radius = max(bounds.x, bounds.y, bounds.z)
    corona = instance(h, "MI_LiveSolarCorona", make_additive(h, "M_LiveSolarCorona", CORONA, corona=True),
                     {"DiskRadiusUV": disk_radius / (60.0 * multiplier)})
    ribbon_material = make_additive(h, "M_SolarProminenceRibbon", RIBBON)
    ribbons = make_loop_mesh(h, ribbon_material)
    with unreal.ScopedEditorTransaction("Install the live Sun material and prominence ribbons"):
        definition.modify()
        sun.set_editor_property("material", disk)
        sun.set_editor_property("ring_mesh", ribbons)
        sun.set_editor_property("ring_material", ribbon_material)
        sun.set_editor_property("ring_scale", 1.0)
        sun.set_editor_property("ring_tilt", unreal.Rotator())
        definition.set_editor_property("sun", sun)
        definition.set_editor_property("sun_glare_material", corona)
        h["save"](definition)
    return [disk.get_path_name(), corona.get_path_name(), ribbons.get_path_name()]


if __name__ == "__main__":
    unreal.log(str(main()))

from pathlib import Path
import runpy

import unreal


ROOT = "/Game/Space"
MATERIAL_NAME = "M_DeepSpaceCinematicLayered"
INSTANCE_NAME = "MI_DeepSpaceCinematicLayered"

LAYERS = """
struct FMilkyWayLayers
{
    float3 Tilt(float3 dir, float angle)
    {
        float s, c;
        sincos(angle, s, c);
        return float3(dir.x, c * dir.y - s * dir.z, s * dir.y + c * dir.z);
    }

    float2 PanoramaUV(float3 dir, float longitude)
    {
        return float2(frac(atan2(-dir.y, dir.x) * 0.15915494 + 0.5 + longitude),
                      acos(clamp(dir.z, -0.99999, 0.99999)) * 0.31830989);
    }

    float3 DustDirection(float3 ray, float3 offset, float radius)
    {
        float3 origin = offset / max(radius, 1.0);
        origin *= min(1.0, 0.95 * rsqrt(max(dot(origin, origin), 1e-8)));
        float along = dot(origin, ray);
        float distance = sqrt(max(1.0 - dot(origin, origin) + along * along, 0.0)) - along;
        return normalize(origin + ray * distance);
    }

    float4 HashLattice(int4 keys)
    {
        uint4 v = asuint(keys);
        v = (v ^ (v >> 16)) * 0x7feb352du;
        v = (v ^ (v >> 15)) * 0x846ca68bu;
        v ^= v >> 16;
        return float4(v & 0x00ffffffu) * (1.0 / 16777216.0);
    }

    float Noise(float3 uv)
    {
        int3 cell = int3(floor(uv));
        float3 f = frac(uv);
        f = f * f * (3.0 - 2.0 * f);
        int key = cell.x + 8191 * cell.y + 131071 * cell.z;
        float4 lower = HashLattice(key + int4(0, 1, 8191, 8192));
        float4 upper = HashLattice(key + int4(131071, 131072, 139262, 139263));
        float2 rows = lerp(lerp(lower.xz, lower.yw, f.x), lerp(upper.xz, upper.yw, f.x), f.z);
        return lerp(rows.x, rows.y, f.y);
    }

};

FMilkyWayLayers layers;
FDeepSpaceStars stars;
float3 dir = normalize(-CameraVector);
float tilt = radians(GalaxyTilt);
float longitude = GalaxyLongitude / 360.0;
float3 gal = layers.Tilt(dir, tilt);
float3 movingDirection = layers.DustDirection(dir, CameraOffset, DustRadiusKm * 100000.0);
float3 dustDir = layers.Tilt(movingDirection, tilt);
float2 uv = layers.PanoramaUV(gal, longitude);
float2 dustUV = layers.PanoramaUV(dustDir, longitude);
float2 dx = ddx(uv);
float2 dy = ddy(uv);
dx.x -= round(dx.x);
dy.x -= round(dy.x);
float3 galaxy = max(0.0, Texture2DSampleGrad(Galaxy, GalaxySampler, uv, dx, dy).rgb);
float3 fixedHaze = max(0.0, Texture2DSampleLevel(Galaxy, GalaxySampler, uv, 6.0).rgb);
float3 movingHaze = max(0.0, Texture2DSampleLevel(Galaxy, GalaxySampler, dustUV, 6.0).rgb);

float3 luminanceWeights = float3(0.2126, 0.7152, 0.0722);
float3 photographicDetail = max(float3(0, 0, 0), galaxy - fixedHaze);
float peak = dot(photographicDetail, luminanceWeights) * GalaxyIntensity;
float photoHaze = dot(fixedHaze, luminanceWeights) * GalaxyIntensity;
float bandCore = 1.0 - smoothstep(0.08, 0.30, abs(gal.z));
float imageCore = smoothstep(0.012, 0.055, max(photoHaze, peak));
float milkyWayMask = max(bandCore, imageCore) * saturate(MilkyWaySeparation);
float accentVisibility = 1.0 - milkyWayMask;

float dustVariation = layers.Noise(dustDir * 13.0 + 17.0);
float hazeWeight = saturate(HazeParallax) * lerp(0.40, 0.90, dustVariation) * lerp(0.28, 1.0, accentVisibility);
float3 haze = lerp(fixedHaze, movingHaze, hazeWeight);
haze += movingHaze * HazeIntensity * smoothstep(0.46, 0.85, dustVariation) * accentVisibility;
float3 originalSky = max(0.0, galaxy - fixedHaze + haze) * GalaxyIntensity;
float luminance = dot(originalSky, luminanceWeights);
float warmPeaks = smoothstep(0.025, 0.20, peak) * smoothstep(0.40, 0.73, dustVariation);
float3 tint = lerp(CoolDustTint.rgb, WarmDustTint.rgb, warmPeaks);
float3 gradedSky = luminance * tint / max(dot(tint, luminanceWeights), 0.001);
float3 sky = lerp(originalSky, gradedSky, saturate(ColorContrast) * accentVisibility);

float azimuth = radians(AccentLongitude);
float elevation = radians(AccentLatitude);
float3 accentDirection = float3(cos(azimuth) * cos(elevation), sin(azimuth) * cos(elevation), sin(elevation));
float3 accentRight = float3(-sin(azimuth), cos(azimuth), 0.0);
float3 accentUp = cross(accentDirection, accentRight);
float accentMask = smoothstep(0.59, 0.97, dot(movingDirection, accentDirection));
float3 accentRay = float3(dot(movingDirection, accentDirection), dot(movingDirection, accentRight), dot(movingDirection, accentUp));
float2 accentUV = layers.PanoramaUV(accentRay, 0.60);
float2 accentDx = ddx(accentUV);
float2 accentDy = ddy(accentUV);
accentDx.x -= round(accentDx.x);
accentDy.x -= round(accentDy.x);
float3 accentTexture = max(0.0, Texture2DSampleGrad(Galaxy, GalaxySampler, accentUV, accentDx * 2.0, accentDy * 2.0).rgb);
float textureLight = dot(accentTexture, luminanceWeights);
float dustFilaments = textureLight / (textureLight + 0.18);
float coarseCloud = layers.Noise(dustDir * 4.8 + float3(13.0, 57.0, 26.0));
float cloudPattern = 0.64 * coarseCloud + 0.36 * dustVariation;
float cloud = smoothstep(0.26, 0.73, cloudPattern);
float knots = smoothstep(0.57, 0.80, cloudPattern) * smoothstep(0.31, 0.72, dustFilaments);
float3 cloudTint = lerp(CoolDustTint.rgb, WarmDustTint.rgb, knots * 0.91);
float accentDensity = 0.16 * cloud + dustFilaments * lerp(0.36, 1.35, cloud);
sky += cloudTint * accentMask * accentDensity * (accentVisibility * accentVisibility) * max(0.0, AccentIntensity);

float starPatch = smoothstep(0.22, 0.82, layers.Noise(gal * 7.0 + 49.0));
float band = exp2(-14.0 * abs(gal.z));
float pixel = max(length(ddx(gal)), length(ddy(gal)));
float density = lerp(1.0, lerp(0.45, 1.15, starPatch), saturate(StarVariation));
float glow = lerp(1.0, lerp(0.68, 1.40, starPatch), saturate(StarVariation));
float3 bright = stars.Sample(gal * 94.0 + 37.2, pixel * 94.0, 0.030 * density, 0.023, 0.067, 6.4 * glow);
float3 faint = stars.Sample(gal * 235.0 + 89.1, pixel * 235.0, (0.020 + 0.16 * band) * density, 0.035, 0.075, 0.42);
return sky + (bright + faint) * StarIntensity;
"""

PARAMETERS = {
    "Galaxy Intensity": ("GalaxyIntensity", 0.35),
    "Galaxy Tilt": ("GalaxyTilt", 32.0),
    "Galaxy Longitude": ("GalaxyLongitude", 207.0),
    "Haze Parallax": ("HazeParallax", 0.74),
    "Haze Intensity": ("HazeIntensity", 0.24),
    "Dust Radius Km": ("DustRadiusKm", 41.0),
    "Star Intensity": ("StarIntensity", 1.0),
    "Star Variation": ("StarVariation", 0.68),
    "Color Contrast": ("ColorContrast", 0.78),
    "Milky Way Separation": ("MilkyWaySeparation", 0.96),
    "Accent Intensity": ("AccentIntensity", 0.084),
    "Accent Longitude": ("AccentLongitude", 133.0),
    "Accent Latitude": ("AccentLatitude", 13.0),
}

COLORS = {
    "Cool Dust Tint": ("CoolDustTint", (0.24, 0.66, 0.74)),
    "Warm Dust Tint": ("WarmDustTint", (1.0, 0.66, 0.34)),
}


def build():
    here = Path(__file__).parent
    helper = runpy.run_path(str(here / "Apply-LunarReference.py"))
    source = runpy.run_path(str(here / "Apply-DeepSpaceSky.py"))
    galaxy = source["load_galaxy"](helper)
    slot = unreal.MaterialProperty.MP_EMISSIVE_COLOR
    material, create = helper["new_material"](MATERIAL_NAME, slot)
    edit = unreal.MaterialEditingLibrary
    if not create:
        edit.delete_all_material_expressions(material)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("is_sky", True)
    material.set_editor_property("two_sided", True)

    node = helper["node"]
    ray = node(material, unreal.MaterialExpressionCameraVectorWS, -640, -450)
    camera = node(material, unreal.MaterialExpressionCameraPositionWS, -900, -380)
    center = node(material, unreal.MaterialExpressionObjectPositionWS, -900, -285)
    offset = node(material, unreal.MaterialExpressionSubtract, -640, -335)
    helper["connect"](camera, "", offset, "A")
    helper["connect"](center, "", offset, "B")
    panorama = node(material, unreal.MaterialExpressionTextureObject, -640, -195, texture=galaxy,
                    sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    inputs = [("CameraVector", ray, ""), ("CameraOffset", offset, ""), ("Galaxy", panorama, "")]
    for index, (label, (shader_name, value)) in enumerate(PARAMETERS.items()):
        scalar = node(material, unreal.MaterialExpressionScalarParameter, -640, 45 + index * 75,
                      parameter_name=unreal.Name(label), default_value=value)
        inputs.append((shader_name, scalar, ""))
    for index, (label, (shader_name, rgb)) in enumerate(COLORS.items()):
        color = node(material, unreal.MaterialExpressionVectorParameter, -350, 45 + index * 140,
                     parameter_name=unreal.Name(label), default_value=unreal.LinearColor(*rgb, 1.0))
        inputs.append((shader_name, color, ""))
    helper["output"](helper["shader"](material, source["STAR_FUNCTIONS"] + LAYERS, inputs), "", slot)
    helper["finish_material"](material)

    assets = unreal.EditorAssetLibrary
    folder = ROOT + "/Materials"
    instance_path = f"{folder}/{INSTANCE_NAME}"
    instance = assets.load_asset(instance_path) if assets.does_asset_exist(instance_path) else None
    if instance is None:
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            INSTANCE_NAME, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if instance is None:
        raise RuntimeError(f"Could not create {instance_path}.")
    edit.set_material_instance_parent(instance, material)
    helper["save"](instance)
    return instance


if __name__ == "__main__":
    unreal.log(build().get_path_name())

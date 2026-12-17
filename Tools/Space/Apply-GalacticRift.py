from pathlib import Path
import runpy

import unreal


ROOT = "/Game/Space"
MATERIAL_NAME = "M_DeepSpaceGalacticRift"
INSTANCE_NAME = "MI_DeepSpaceGalacticRift"

RIFT_SHADER = """
struct FGalacticRift
{
    float3 ShellDirection(float3 ray, float3 offset, float radius)
    {
        float3 origin = offset / max(radius, 1.0);
        origin *= min(1.0, 0.95 * rsqrt(max(dot(origin, origin), 1e-8)));
        float along = dot(origin, ray);
        float distance = sqrt(max(1.0 - dot(origin, origin) + along * along, 0.0)) - along;
        return normalize(origin + ray * distance);
    }

    float3 Tilt(float3 dir, float angle)
    {
        float s, c;
        sincos(angle, s, c);
        return float3(dir.x, c * dir.y - s * dir.z, s * dir.y + c * dir.z);
    }

    float Longitude(float3 dir)
    {
        return atan2(dir.y, dir.x);
    }

    float ArcMask(float3 dir, float longitude)
    {
        float2 heading = float2(cos(longitude), sin(longitude));
        float alignment = dot(dir.xy, heading) * rsqrt(max(dot(dir.xy, dir.xy), 1e-5));
        float arc = smoothstep(0.10, 0.89, alignment);
        float breakInArc = smoothstep(-0.75, 0.65, sin(3.0 * Longitude(dir) + 1.6));
        return arc * lerp(0.32, 1.0, breakInArc);
    }

    float RiftDistance(float3 dir)
    {
        float a = Longitude(dir);
        float axis = 0.12 + 0.11 * sin(2.0 * a + 0.6) + 0.055 * sin(5.0 * a - 0.7);
        float fractures = 0.023 * sin(11.0 * a + 3.0 * sin(3.0 * a)) + 0.012 * sin(23.0 * a + 0.7);
        return dir.z - axis - fractures;
    }

    float3 Panorama(Texture2D tex, SamplerState texSampler, float3 dir, float longitude, float blur)
    {
        float2 uv = float2(-Longitude(dir) * 0.15915494 + 0.5 + longitude,
                           acos(clamp(dir.z, -0.99999, 0.99999)) * 0.31830989);
        uv.x = frac(uv.x);
        float2 dx = ddx(uv);
        float2 dy = ddy(uv);
        dx.x -= round(dx.x);
        dy.x -= round(dy.x);
        return max(0.0, Texture2DSampleGrad(tex, texSampler, uv, dx * blur, dy * blur).rgb);
    }
};

FGalacticRift rift;
FDeepSpaceStars stars;
float3 dir = normalize(-CameraVector);
float tilt = radians(GalaxyTilt);
float arcLongitude = radians(RiftLongitude);
float3 fixedDir = rift.Tilt(dir, tilt);
float3 farDir = rift.Tilt(rift.ShellDirection(dir, CameraOffset, FarRadiusKm * 100000.0), tilt);
float3 dustDir = rift.Tilt(rift.ShellDirection(dir, CameraOffset, DustRadiusKm * 100000.0), tilt);
float width = max(RiftWidth, 0.1);
float farDistance = rift.RiftDistance(farDir) / width;
float dustDistance = rift.RiftDistance(dustDir) / width;
float farArc = rift.ArcMask(farDir, arcLongitude);
float dustArc = rift.ArcMask(dustDir, arcLongitude);
float3 farSourceDir = normalize(float3(farDir.xy, farDistance * 1.02));
float3 dustSourceDir = normalize(float3(dustDir.xy, dustDistance * 1.26));
float3 farSource = rift.Panorama(Galaxy, GalaxySampler, farSourceDir, 0.575, 12.0);
float3 dustSource = rift.Panorama(Galaxy, GalaxySampler, dustSourceDir, 0.635, 2.4);
float3 farGrade = float3(0.48, 0.62, 0.95);
float3 warmGrade = float3(1.00, 0.67, 0.44);
float3 coldGrade = float3(0.44, 0.67, 1.00);
float textureDensity = dot(dustSource, float3(0.213, 0.715, 0.072));
float a = rift.Longitude(dustDir);
float edgeWidth = 0.046 + 0.029 * (0.5 + 0.5 * sin(7.0 * a + 0.9));
float edgeOffset = 0.018 * sin(15.0 * a + 8.0 * dustDistance) + 0.007 * sin(29.0 * a - 13.0 * dustDistance);
float edgeDistance = dustDistance + edgeOffset;
float fracture = (1.0 - smoothstep(edgeWidth * 0.35, edgeWidth * 0.92, abs(edgeDistance))) * dustArc;
float warmBank = exp2(-26.0 * abs(edgeDistance - edgeWidth * 1.10));
float coldBank = exp2(-30.0 * abs(edgeDistance + edgeWidth * 1.22));
float forkOffset = 0.040 + 0.035 * (0.5 + 0.5 * sin(8.0 * a - 0.4));
float forkMask = smoothstep(-0.10, 0.78, sin(4.0 * a + 0.8));
float fork = exp2(-48.0 * abs(edgeDistance + edgeWidth + forkOffset)) * forkMask;
float filaments = lerp(0.34, 1.0, smoothstep(-0.64, 0.78, sin(17.0 * a + 25.0 * dustDistance)));
float3 banks = warmGrade * warmBank + coldGrade * (0.75 * coldBank + 0.32 * fork);
float3 farHaze = farSource * farGrade * exp2(-10.0 * abs(farDistance)) * farArc * FarIntensity;
float3 dustEdges = (dustSource + textureDensity * 0.45) * banks
                 * filaments * dustArc * (1.0 - 0.92 * fracture) * DustIntensity;

float fixedArc = rift.ArcMask(fixedDir, arcLongitude);
float band = exp2(-19.0 * abs(rift.RiftDistance(fixedDir)) / width) * fixedArc;
float pixel = max(length(ddx(fixedDir)), length(ddy(fixedDir)));
float3 bright = stars.Sample(fixedDir * 94.0 + 37.2, pixel * 94.0, 0.016, 0.019, 0.054, 5.2);
float3 faint = stars.Sample(fixedDir * 235.0 + 89.1, pixel * 235.0, 0.003 + 0.18 * band, 0.029, 0.070, 0.36);
return farHaze * (1.0 - saturate(RiftOpacity) * fracture) + dustEdges + (bright + faint) * StarIntensity;
"""

PARAMETERS = {
    "Far Intensity": ("FarIntensity", 0.64),
    "Dust Intensity": ("DustIntensity", 2.9),
    "Star Intensity": ("StarIntensity", 1.0),
    "Rift Opacity": ("RiftOpacity", 0.93),
    "Rift Width": ("RiftWidth", 2.35),
    "Rift Longitude": ("RiftLongitude", 172.0),
    "Galaxy Tilt": ("GalaxyTilt", 32.0),
    "Dust Radius Km": ("DustRadiusKm", 22.0),
    "Far Radius Km": ("FarRadiusKm", 210.0),
}


def make_material(helper, galaxy, star_functions):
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
    sources = [("CameraVector", ray, ""), ("CameraOffset", offset, ""), ("Galaxy", panorama, "")]
    for index, (label, (shader_name, value)) in enumerate(PARAMETERS.items()):
        scalar = node(material, unreal.MaterialExpressionScalarParameter, -640, 45 + index * 75,
                      parameter_name=unreal.Name(label), default_value=value)
        sources.append((shader_name, scalar, ""))
    helper["output"](helper["shader"](material, star_functions + RIFT_SHADER, sources), "", slot)
    helper["finish_material"](material)
    return material


def main():
    here = Path(__file__).parent
    helper = runpy.run_path(str(here / "Apply-LunarReference.py"))
    source = runpy.run_path(str(here / "Apply-DeepSpaceSky.py"))
    galaxy = source["load_galaxy"](helper)
    material = make_material(helper, galaxy, source["STAR_FUNCTIONS"])
    assets = unreal.EditorAssetLibrary
    folder = ROOT + "/Materials"
    instance_path = f"{folder}/{INSTANCE_NAME}"
    instance = assets.load_asset(instance_path) if assets.does_asset_exist(instance_path) else None
    if instance is None:
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            INSTANCE_NAME, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if instance is None:
        raise RuntimeError(f"Could not create {instance_path}.")
    unreal.MaterialEditingLibrary.set_material_instance_parent(instance, material)
    helper["save"](instance)
    return instance.get_path_name()


if __name__ == "__main__":
    unreal.log(main())

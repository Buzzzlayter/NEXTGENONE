from pathlib import Path
import runpy

import unreal


STAR_FUNCTIONS = """
struct FDeepSpaceStars
{
    float Seed(float3 cell)
    {
        cell = frac(cell * 0.1031);
        cell += dot(cell, cell.yzx + 33.33);
        return frac((cell.x + cell.y) * cell.z);
    }

    float3 Sample(float3 coords, float footprint, float density, float minSize, float maxSize, float gain)
    {
        float3 cell = floor(coords);
        float selection = Seed(cell);
        float3 jitter = float3(Seed(cell + 17.0), Seed(cell + 39.0), Seed(cell + 71.0));
        float3 delta = frac(coords) - (0.32 + 0.36 * jitter);
        float radius = lerp(minSize, maxSize, Seed(cell + 103.0));
        float sizeSq = radius * radius;
        float filterSq = sizeSq + footprint * footprint * 0.125;
        float distanceSq = dot(delta, delta);
        float gaussian = exp2(-0.7213475 * distanceSq / filterSq);
        float cellFade = 1.0 - smoothstep(0.055, 0.099, distanceSq);
        float magnitude = 0.12 + 0.88 * pow(Seed(cell + 211.0), 3.2);
        float3 tint = lerp(float3(0.69, 0.80, 1.0), float3(1.0, 0.83, 0.68), Seed(cell + 143.0));
        return tint * gaussian * cellFade * (sizeSq / filterSq) * magnitude * gain * step(1.0 - density, selection);
    }
};
"""

SHADER = STAR_FUNCTIONS + """
FDeepSpaceStars stars;
float3 dir = normalize(-CameraVector);
float tilt = radians(GalaxyTilt);
float sine = sin(tilt);
float cosine = cos(tilt);
float3 gal = float3(dir.x, cosine * dir.y - sine * dir.z, sine * dir.y + cosine * dir.z);
float2 uv = float2(atan2(-gal.y, gal.x) * (0.5 / 3.14159265) + 0.5 + GalaxyLongitude / 360.0,
                   acos(clamp(gal.z, -1.0, 1.0)) / 3.14159265);
uv.x = frac(uv.x);
float2 dx = ddx(uv);
float2 dy = ddy(uv);
dx.x -= round(dx.x);
dy.x -= round(dy.x);
float3 haze = max(0.0, Texture2DSampleGrad(Galaxy, GalaxySampler, uv, dx, dy).rgb) * GalaxyIntensity;
float band = exp2(-14.0 * abs(gal.z));
float pixel = max(length(ddx(gal)), length(ddy(gal)));
float3 bright = stars.Sample(gal * 94.0 + 37.2, pixel * 94.0, 0.030, 0.023, 0.067, 6.4);
float3 faint = stars.Sample(gal * 235.0 + 89.1, pixel * 235.0, 0.032 + 0.16 * band, 0.035, 0.075, 0.42);
return haze + (bright + faint) * StarIntensity;
"""

ROOT = "/Game/Space"
TEXTURE_NAME = "T_MilkyWay_HDR8K"
MATERIAL_NAME = "M_DeepSpaceCinematic"


def load_galaxy(helper):
    folder = ROOT + "/Textures"
    path = folder + "/" + TEXTURE_NAME
    assets = unreal.EditorAssetLibrary
    if assets.does_asset_exist(path):
        return assets.load_asset(path)

    source = Path(__file__).resolve().parents[2] / "Saved/Space/milkyway_2020_8k_gal.exr"
    if not source.is_file():
        raise RuntimeError(f"The NASA HDR source is missing: {source}")
    task = unreal.AssetImportTask()
    for key, value in {
        "filename": str(source), "destination_path": folder, "destination_name": TEXTURE_NAME,
        "automated": True, "save": False,
    }.items():
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths = task.get_editor_property("imported_object_paths")
    if len(paths) != 1:
        raise RuntimeError(f"Expected one NASA texture, got {paths}.")
    texture = assets.load_asset(paths[0])
    if (texture.blueprint_get_size_x(), texture.blueprint_get_size_y()) != (8192, 4096):
        raise RuntimeError("The source texture is expected to be 8192 x 4096.")
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_HDR_COMPRESSED)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_SKYBOX)
    texture.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
    texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    helper["save"](texture)
    return texture


def make_material(helper, galaxy):
    slot = unreal.MaterialProperty.MP_EMISSIVE_COLOR
    material, create = helper["new_material"](MATERIAL_NAME, slot)
    if not create:
        return material
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("is_sky", True)
    material.set_editor_property("two_sided", True)
    node = helper["node"]
    view = node(material, unreal.MaterialExpressionCameraVectorWS, -640, -200)
    panorama = node(material, unreal.MaterialExpressionTextureObject, -640, 0, texture=galaxy,
                    sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    sources = [("CameraVector", view, ""), ("Galaxy", panorama, "")]
    for index, (parameter, value) in enumerate((("GalaxyIntensity", 0.35), ("StarIntensity", 1.0),
                                               ("GalaxyTilt", 32.0), ("GalaxyLongitude", 207.0))):
        scalar = node(material, unreal.MaterialExpressionScalarParameter, -640, 250 + index * 90,
                      parameter_name=unreal.Name(parameter), default_value=value)
        sources.append((parameter, scalar, ""))
    helper["output"](helper["shader"](material, SHADER, sources), "", slot)
    helper["finish_material"](material)
    return material


def main():
    helper = runpy.run_path(str(Path(__file__).with_name("Apply-LunarReference.py")))
    definition = unreal.EditorAssetLibrary.load_asset(ROOT + "/DA_SolarSystem")
    if not definition:
        raise RuntimeError("DA_SolarSystem is unavailable.")
    galaxy = load_galaxy(helper)
    material = make_material(helper, galaxy)
    with unreal.ScopedEditorTransaction("Assign cinematic deep space material"):
        definition.modify()
        definition.set_editor_property("sky_material", material)
        helper["save"](definition)
    return material.get_path_name()


if __name__ == "__main__":
    unreal.log(main())

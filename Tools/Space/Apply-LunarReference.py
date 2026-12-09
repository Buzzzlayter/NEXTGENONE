from pathlib import Path

import unreal


SKY_SHADER = """
float3 dir = normalize(-CameraVector);
float2 uv = float2(atan2(dir.y, dir.x) * (0.5 / 3.14159265) + 0.5,
                   acos(clamp(dir.z, -1.0, 1.0)) / 3.14159265);
uv.x = frac(uv.x + 0.40);
float2 dx = ddx(uv);
float2 dy = ddy(uv);
dx.x -= round(dx.x);
dy.x -= round(dy.x);
float3 plate = Texture2DSampleGrad(SkyColor, SkyColorSampler, uv, dx, dy).rgb;
float3 masks = Texture2DSampleGrad(SkyMasks, SkyMasksSampler, uv, dx, dy).rgb;
return plate * (1.3 + masks.r * 2.2 + masks.g * 0.58) * (1.0 - masks.b * 0.55);
"""

GLARE_SHADER = """
float2 p = UV * 2.0 - 1.0;
float radius = length(p);
float halo = 0.10 * exp2(-12.0 * radius) + 0.38 * exp2(-29.0 * radius);
return float3(1.0, 0.94, 0.86) * halo * (1.0 - smoothstep(0.44, 0.69, radius));
"""

SUN_DISK_SHADER = """
struct FPhotosphere
{
    float Hash(float3 p)
    {
        p = frac(p * 0.1031);
        p += dot(p, p.yzx + 33.33);
        return frac((p.x + p.y) * p.z);
    }

    float Noise(float3 p)
    {
        float3 i = floor(p);
        float3 t = frac(p);
        t = t * t * (3.0 - 2.0 * t);
        float a = lerp(Hash(i), Hash(i + float3(1, 0, 0)), t.x);
        float b = lerp(Hash(i + float3(0, 1, 0)), Hash(i + float3(1, 1, 0)), t.x);
        float c = lerp(Hash(i + float3(0, 0, 1)), Hash(i + float3(1, 0, 1)), t.x);
        float d = lerp(Hash(i + float3(0, 1, 1)), Hash(i + float3(1, 1, 1)), t.x);
        return lerp(lerp(a, b, t.y), lerp(c, d, t.y), t.z);
    }
};

FPhotosphere optics;
float3 normal = normalize(SurfaceNormal);
float mu = saturate(dot(normal, normalize(CameraVector)));
float limb = 0.44 + 0.42 * mu + 0.14 * mu * mu;
float footprint = max(length(ddx(normal)), length(ddy(normal)));
float granulationWeight = 1.0 - smoothstep(0.52, 1.07, footprint * 37.0);
float grainWeight = 1.0 - smoothstep(0.40, 0.87, footprint * 64.0);
float detail = 0.0;
[branch] if (granulationWeight > 0.0)
{
    detail = (optics.Noise(normal * 37.0 + 29.0) - 0.5) * (0.44 * granulationWeight);
    [branch] if (grainWeight > 0.0)
    {
        detail += (optics.Noise(normal * 64.0 + 53.0) - 0.5) * (0.12 * grainWeight);
    }
}
float3 center = float3(1.0, 0.969, 0.920);
float3 edge = float3(1.0, 0.917, 0.821);
return lerp(edge, center, sqrt(mu)) * (2.9 * limb) * (1.0 + detail);
"""

PLANET_SHADER = """
struct FLunarFields
{
    float Hash(float3 p)
    {
        p = frac(p * 0.1031);
        p += dot(p, p.yzx + 33.33);
        return frac((p.x + p.y) * p.z);
    }

    float Noise(float3 p)
    {
        float3 i = floor(p);
        float3 t = frac(p);
        t = t * t * (3.0 - 2.0 * t);
        float a = lerp(Hash(i), Hash(i + float3(1, 0, 0)), t.x);
        float b = lerp(Hash(i + float3(0, 1, 0)), Hash(i + float3(1, 1, 0)), t.x);
        float c = lerp(Hash(i + float3(0, 0, 1)), Hash(i + float3(1, 0, 1)), t.x);
        float d = lerp(Hash(i + float3(0, 1, 1)), Hash(i + float3(1, 1, 1)), t.x);
        return lerp(lerp(a, b, t.y), lerp(c, d, t.y), t.z);
    }
};

FLunarFields fields;
float3 radial = normalize(Position - Center);
float3 warp = float3(fields.Noise(radial * 9.0 + 13.0), fields.Noise(radial * 13.0 + 37.0),
                     fields.Noise(radial * 19.0 + 59.0));
float province = fields.Noise(radial * 4.2 + warp * 1.3 + 22.0);
float mottling = fields.Noise(radial * 20.0 + warp * 1.8 + 81.0);
float ash = smoothstep(0.34, 0.68, province * 0.78 + mottling * 0.22);
float reliefShade = 1.0 - saturate(dot(normalize(GeometryNormal), radial));
float bareRock = smoothstep(0.045, 0.26, reliefShade);
float gray = lerp(0.055, 0.19, ash) * lerp(1.06, 0.77, bareRock);

float2 uvA = UV * float2(30.0, 15.0) + (warp.xy - 0.5) * 0.43;
float2 uvB = float2(dot(UV, float2(21.0, 9.0)), dot(UV, float2(-12.0, 26.0)))
    + 0.37 + (warp.yz - 0.5) * 0.49;
float2 dxA = ddx(uvA), dyA = ddy(uvA);
float2 dxB = ddx(uvB), dyB = ddy(uvB);
float tilingFootprint = max(length(dxA), length(dyA));
float detail = (1.0 - smoothstep(0.009, 0.036, tilingFootprint)) * smoothstep(0.055, 0.22, abs(sin(UV.y * 3.14159265)));
float blend = smoothstep(0.25, 0.73, mottling + (warp.z - 0.5) * 0.24);

RockNormal = float3(0.0, 0.0, 1.0);
RockRoughness = lerp(0.88, 0.76, ash);
[branch] if (detail > 0.002)
{
    float3 cA = Texture2DSampleGrad(RockColor, RockColorSampler, uvA, dxA, dyA).rgb;
    float3 cB = Texture2DSampleGrad(RockColor, RockColorSampler, uvB, dxB, dyB).rgb;
    float albedo = dot(lerp(cA, cB, blend), float3(0.2126, 0.7152, 0.0722));
    gray *= lerp(1.0, clamp(0.59 + albedo * 1.65, 0.59, 1.40), detail);

    float2 nA = Texture2DSampleGrad(RockDetailNormal, RockDetailNormalSampler, uvA, dxA, dyA).rg * 2.0 - 1.0;
    float2 nB = Texture2DSampleGrad(RockDetailNormal, RockDetailNormalSampler, uvB, dxB, dyB).rg * 2.0 - 1.0;
    nB = float2(dot(nB, float2(0.8682, -0.4961)), dot(nB, float2(0.4961, 0.8682)));
    float2 xy = lerp(nA, nB, blend) * (0.62 * detail);
    RockNormal = float3(xy, sqrt(saturate(1.0 - dot(xy, xy))));
    float microRoughness = Texture2DSampleGrad(RockMicroRoughness, RockMicroRoughnessSampler, uvA, dxA, dyA).r;
    RockRoughness = lerp(RockRoughness, max(0.56, microRoughness), detail * 0.55);
}
return float3(1.0, 0.976, 0.943) * gray;
"""

ROOT = "/Game/Space"
SOURCE = Path(__file__).resolve().parents[2] / "Content/Space/SourceTextures/LunarReference"
MATERIALS = ROOT + "/Materials"
EDIT = unreal.MaterialEditingLibrary
ASSETS = unreal.EditorAssetLibrary
ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def import_texture(filename, compression, srgb, wrap_latitude):
    path = SOURCE / filename
    name = path.stem
    folder = ROOT + "/Textures/LunarReference"
    asset_path = folder + "/" + name
    if ASSETS.does_asset_exist(asset_path):
        return ASSETS.load_asset(asset_path)
    task = unreal.AssetImportTask()
    for key, value in {
        "filename": str(path.resolve()), "destination_path": folder, "destination_name": name,
        "automated": True, "save": False,
    }.items():
        task.set_editor_property(key, value)
    ASSET_TOOLS.import_asset_tasks([task])
    paths = task.get_editor_property("imported_object_paths")
    if len(paths) != 1:
        raise RuntimeError(f"Expected one texture imported from {path}, got {paths}.")
    texture = ASSETS.load_asset(paths[0])
    texture.set_editor_property("compression_settings", compression)
    texture.set_editor_property("srgb", srgb)
    texture.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
    texture.set_editor_property("address_y", unreal.TextureAddress.TA_WRAP if wrap_latitude else unreal.TextureAddress.TA_CLAMP)
    save(texture)
    return texture


def save(asset):
    if not ASSETS.save_loaded_asset(asset):
        raise RuntimeError(f"Could not save {asset.get_path_name()}.")


def node(material, expression_type, x, y, **properties):
    expression = EDIT.create_material_expression(material, expression_type, x, y)
    for name, value in properties.items():
        expression.set_editor_property(name, value)
    return expression


def connect(source, output, target, input_name):
    if not EDIT.connect_material_expressions(source, output, target, input_name):
        raise RuntimeError(f"Could not connect {source.get_name()} to {input_name}.")


def output(expression, output_name, material_property):
    if not EDIT.connect_material_property(expression, output_name, material_property):
        raise RuntimeError(f"Could not connect {material_property}.")


def shader(material, code, sources, additional_outputs=()):
    custom = node(material, unreal.MaterialExpressionCustom, -110, 0,
                  code=code, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for key, _, _ in sources:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", key)
        inputs.append(entry)
    custom.set_editor_property("inputs", inputs)
    outputs = []
    for key, output_type in additional_outputs:
        entry = unreal.CustomOutput()
        entry.set_editor_property("output_name", key)
        entry.set_editor_property("output_type", output_type)
        outputs.append(entry)
    if outputs:
        custom.set_editor_property("additional_outputs", outputs)
    for key, expression, socket in sources:
        connect(expression, socket, custom, key)
    return custom


def new_material(name, first_output):
    path = MATERIALS + "/" + name
    if ASSETS.does_asset_exist(path):
        material = ASSETS.load_asset(path)
        if EDIT.get_material_property_input_node(material, first_output):
            return material, False
        EDIT.delete_all_material_expressions(material)
        return material, True
    material = ASSET_TOOLS.create_asset(name, MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    if not material:
        raise RuntimeError(f"Could not create {path}.")
    return material, True


def finish_material(material):
    errors = EDIT.recompile_material(material)
    if errors:
        raise RuntimeError(f"{material.get_name()}: {errors}")
    save(material)


def make_sky(color, masks):
    slot = unreal.MaterialProperty.MP_EMISSIVE_COLOR
    material, create = new_material("M_ReferenceDeepSpace", slot)
    if not create:
        return material
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    material.set_editor_property("is_sky", True)
    direction = node(material, unreal.MaterialExpressionCameraVectorWS, -640, -200)
    plate = node(material, unreal.MaterialExpressionTextureObject, -640, 0, texture=color,
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    masks = node(material, unreal.MaterialExpressionTextureObject, -640, 240, texture=masks,
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    output(shader(material, SKY_SHADER, [("CameraVector", direction, ""), ("SkyColor", plate, ""),
                                         ("SkyMasks", masks, "")]), "", slot)
    finish_material(material)
    return material


def make_glare():
    slot = unreal.MaterialProperty.MP_EMISSIVE_COLOR
    material, create = new_material("M_ReferenceSunGlare", slot)
    if not create:
        return material
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("two_sided", True)
    uv = node(material, unreal.MaterialExpressionTextureCoordinate, -640, 0)
    output(shader(material, GLARE_SHADER, [("UV", uv, "")]), "", slot)
    finish_material(material)
    return material


def make_sun_disk():
    slot = unreal.MaterialProperty.MP_EMISSIVE_COLOR
    material, create = new_material("M_ReferenceSolarPhotosphere", slot)
    if not create:
        return material
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    view = node(material, unreal.MaterialExpressionCameraVectorWS, -640, -140)
    normal = node(material, unreal.MaterialExpressionPixelNormalWS, -640, 100)
    output(shader(material, SUN_DISK_SHADER, [("CameraVector", view, ""), ("SurfaceNormal", normal, "")]), "", slot)
    finish_material(material)
    return material


def make_planets(color, normal, roughness):
    slot = unreal.MaterialProperty.MP_BASE_COLOR
    material, create = new_material("M_LunarRockTerrain", slot)
    if not create:
        return material
    uv = node(material, unreal.MaterialExpressionTextureCoordinate, -670, -180)
    textures = []
    for index, (name, texture, sampler) in enumerate((("RockColor", color, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR),
            ("RockDetailNormal", normal, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL),
            ("RockMicroRoughness", roughness, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS))):
        texture_object = node(material, unreal.MaterialExpressionTextureObject, -670, index * 220,
                              texture=texture, sampler_type=sampler)
        textures.append((name, texture_object, ""))
    world = node(material, unreal.MaterialExpressionWorldPosition, -670, -330)
    center = node(material, unreal.MaterialExpressionActorPositionWS, -670, -480)
    vertex_normal = node(material, unreal.MaterialExpressionVertexNormalWS, -910, -640)
    geometry_normal = node(material, unreal.MaterialExpressionVertexInterpolator, -670, -640)
    connect(vertex_normal, "", geometry_normal, "")
    sources = [("UV", uv, ""), ("Position", world, ""), ("Center", center, ""),
               ("GeometryNormal", geometry_normal, ""), *textures]
    outputs = [("RockNormal", unreal.CustomMaterialOutputType.CMOT_FLOAT3),
               ("RockRoughness", unreal.CustomMaterialOutputType.CMOT_FLOAT1)]
    terrain = shader(material, PLANET_SHADER, sources, outputs)
    output(terrain, "", slot)
    output(terrain, "RockNormal", unreal.MaterialProperty.MP_NORMAL)
    output(terrain, "RockRoughness", unreal.MaterialProperty.MP_ROUGHNESS)
    finish_material(material)
    return material


def apply_to_system(definition, sky, glare, sun_disk, rock):
    with unreal.ScopedEditorTransaction("Apply lunar reference to the solar system"):
        definition.modify()
        definition.set_editor_property("sky_material", sky)
        definition.set_editor_property("sun_glare_material", glare)
        sun = definition.get_editor_property("sun")
        sun.set_editor_property("material", sun_disk)
        sun.set_editor_property("mesh_scale", min(42.0, sun.get_editor_property("mesh_scale")))
        definition.set_editor_property("sun", sun)
        planets = list(definition.get_editor_property("planets"))
        for planet in planets:
            body = planet.get_editor_property("body")
            body.set_editor_property("material", rock)
            body.set_editor_property("atmosphere_material", None)
            body.set_editor_property("cloud_material", None)
            planet.set_editor_property("body", body)
            terrain = planet.get_editor_property("terrain")
            terrain.set_editor_property("relief", max(0.073, terrain.get_editor_property("relief")))
            planet.set_editor_property("terrain", terrain)
            moons = list(planet.get_editor_property("moons"))
            for moon in moons:
                moon.set_editor_property("material", rock)
            planet.set_editor_property("moons", moons)
        definition.set_editor_property("planets", planets)
        procedural = definition.get_editor_property("procedural_planets")
        for zone in ("inner_zone_materials", "habitable_zone_materials", "outer_zone_materials", "moon_materials"):
            procedural.set_editor_property(zone, [rock])
        for field in ("atmosphere_material", "cloud_material"):
            procedural.set_editor_property(field, None)
        terrain = procedural.get_editor_property("terrain")
        terrain.set_editor_property("relief", max(0.073, terrain.get_editor_property("relief")))
        procedural.set_editor_property("terrain", terrain)
        definition.set_editor_property("procedural_planets", procedural)
        save(definition)


def main():
    definition = ASSETS.load_asset(ROOT + "/DA_SolarSystem")
    if not definition:
        raise RuntimeError("DA_SolarSystem is unavailable.")
    try:
        definition.get_editor_property("sun_glare_material")
        definition.get_editor_property("procedural_planets").get_editor_property("terrain")
    except Exception as error:
        raise RuntimeError("Rebuild NEXTGENONE before applying the lunar reference.") from error

    compression = unreal.TextureCompressionSettings
    sky = make_sky(import_texture("T_DeepSpace.png", compression.TC_DEFAULT, True, False),
                   import_texture("T_DeepSpace_Masks.png", compression.TC_MASKS, False, False))
    glare = make_glare()
    sun_disk = make_sun_disk()
    color = import_texture("T_LunarRock_Color.jpg", compression.TC_DEFAULT, True, True)
    normal = import_texture("T_LunarRock_Normal.jpg", compression.TC_NORMALMAP, False, True)
    rough = import_texture("T_LunarRock_Roughness.jpg", compression.TC_MASKS, False, True)
    rock = make_planets(color, normal, rough)
    apply_to_system(definition, sky, glare, sun_disk, rock)
    return "Lunar reference applied to DA_SolarSystem. Regenerate the solar system to preview it."


if __name__ == "__main__":
    unreal.log(main())

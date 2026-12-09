import math
import random

import unreal


ROOT = "/Game/Space"
MAP = ROOT + "/L_SolarSystemPrototype"
PREVIEW_TAG = unreal.Name("NGSolarSystemPreview")
SEED = 72819
START = unreal.Vector(117000, 0, 0)
START_ROTATION = unreal.Rotator(yaw=180)
SUN_ROTATION = unreal.Rotator(pitch=-13, yaw=25)
SUN_COLOR = unreal.LinearColor(1.0, 0.83, 0.65, 1.0)
ASTEROID_SCALE_MIN = 8.0
ASTEROID_SCALE_MAX = 135.0
SUN = ("Sun", 96000, 210, -24, 155)
PLANETS = (
    (("Ocean", 35500, 53, 12, 234), (("Moon", 17500, 90, 14, 43),)),
    (("Dunes", 69500, 130, 9, 116), ()),
    (("Ice", 60500, 278, -19, 84), ()),
)

SKY_SHADER = """
struct SkyLayers
{
    float Hash(float3 cell)
    {
        cell = frac(cell * 0.1031);
        cell += dot(cell, cell.yzx + 33.33);
        return frac((cell.x + cell.y) * cell.z);
    }

    float Noise(float3 p)
    {
        float3 cell = floor(p);
        float3 blend = frac(p);
        blend = blend * blend * (3.0 - 2.0 * blend);
        float a = lerp(Hash(cell), Hash(cell + float3(1, 0, 0)), blend.x);
        float b = lerp(Hash(cell + float3(0, 1, 0)), Hash(cell + float3(1, 1, 0)), blend.x);
        float c = lerp(Hash(cell + float3(0, 0, 1)), Hash(cell + float3(1, 0, 1)), blend.x);
        float d = lerp(Hash(cell + float3(0, 1, 1)), Hash(cell + float3(1, 1, 1)), blend.x);
        return lerp(lerp(a, b, blend.y), lerp(c, d, blend.y), blend.z);
    }

    float3 Stars(float3 p, float density, float minRadius, float maxRadius, float brightness)
    {
        float3 cell = floor(p);
        float seed = Hash(cell);
        float3 offset = 0.30 + 0.40 * frac(float3(17.23, 31.72, 53.81) * seed);
        float radius = lerp(minRadius, maxRadius, Hash(cell + 17.0));
        float pixel = max(length(ddx(p)), length(ddy(p))) * 0.55;
        float smoothing = clamp(pixel, 0.01, 0.12);
        float distanceToStar = length(frac(p) - offset);
        float star = 1.0 - smoothstep(max(0.0, radius - smoothing), radius + smoothing, distanceToStar);
        float coverage = saturate(radius / max(radius, pixel));
        float3 color = lerp(float3(0.43, 0.65, 1.0), float3(1.0, 0.74, 0.46), Hash(cell + 7.0));
        return color * star * coverage * coverage * step(1.0 - density, seed) * brightness;
    }
};

SkyLayers sky;
float3 dir = normalize(-CameraVector);
float latitude = dot(dir, normalize(float3(0.12, -0.46, 0.93)));
latitude += (sky.Noise(dir * 5.0 + 29.0) - 0.5) * 0.26;
float band = exp(-6.5 * abs(latitude));
float broad = sky.Noise(dir * 4.0 + 7.0);
float brokenBand = smoothstep(0.30, 0.67, broad);
float detail = sky.Noise(dir * 19.0 + 41.0) * 0.72 + sky.Noise(dir * 45.0 + 13.0) * 0.28;
float core = pow(saturate(dot(dir, normalize(float3(-0.92, -0.38, -0.07)))), 18.0);
float cloud = band * brokenBand * (0.25 + 0.75 * detail);
float dustLane = exp(-17.0 * abs(latitude + 0.035 + (detail - 0.5) * 0.15));
float dust = dustLane * smoothstep(0.40, 0.74, 1.0 - detail) * brokenBand;
float3 cold = float3(0.015, 0.029, 0.082);
float3 warm = float3(0.16, 0.074, 0.052);
float3 clouds = cloud * lerp(cold, warm, core) * (1.0 + 0.8 * core) * (1.0 - 0.93 * dust);

float3 fineStars = sky.Stars(dir * 335.0, 0.07 + 0.42 * cloud, 0.035, 0.095, 0.9);
float3 brightStars = sky.Stars(dir * 100.0 + 57.0, 0.065, 0.06, 0.15, 3.8);
return float3(0.0007, 0.0011, 0.0027) + clouds + fineStars * (1.0 - 0.82 * dust) + brightStars;
"""

BODY_SHADER = """
float3 n = normalize(SurfaceNormal);
float latitude = n.z;
float swirl = sin(7.0 * n.x + cos(9.0 * n.y)) * sin(8.0 * n.z + sin(6.0 * n.y));
float broad = sin((latitude + 0.12 * swirl) * 38.0) * 0.18 + swirl * 0.62;
float fine = sin(38.0 * n.x + cos(29.0 * n.y)) * cos(37.0 * n.z + sin(36.0 * n.y));
float mask = smoothstep(-0.15, 0.43, broad + 0.18 * fine);
float caps = smoothstep(0.77, 0.99, abs(latitude + 0.05 * swirl));
return lerp(lerp(DarkColor, LightColor, mask), LightColor * 1.4, caps * 0.72);
"""


def get_or_create_asset(path, asset_class, factory):
    existing = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if existing:
        return existing, False
    folder, name = path.rsplit("/", 1)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, asset_class, factory)
    if not asset:
        raise RuntimeError(f"Could not create {path}")
    return asset, True


def save_asset(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset):
        raise RuntimeError(f"Could not save {asset.get_path_name()}")


def make_struct(struct_type, **properties):
    value = struct_type()
    for name, argument in properties.items():
        value.set_editor_property(name, argument)
    return value


def make_material(name, colors, shader=None, sky=False):
    material, created = get_or_create_asset(ROOT + "/Materials/M_" + name, unreal.Material, unreal.MaterialFactoryNew())
    edit = unreal.MaterialEditingLibrary
    unlit = name in ("Sun", "Stars", "Dust")
    slot = unreal.MaterialProperty.MP_EMISSIVE_COLOR if unlit else unreal.MaterialProperty.MP_BASE_COLOR
    if not created:
        if edit.get_material_property_input_node(material, slot):
            return material
        edit.delete_all_material_expressions(material)
    if unlit:
        material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    if sky:
        material.set_editor_property("two_sided", True)
        material.set_editor_property("is_sky", True)
    if name == "Dust":
        material.set_editor_property("used_with_instanced_static_meshes", True)

    color_nodes = []
    for index, rgb in enumerate(colors):
        node = edit.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -480, index * 120)
        node.set_editor_property("constant", unreal.LinearColor(*rgb, 1.0))
        color_nodes.append(node)

    if shader:
        custom = edit.create_material_expression(material, unreal.MaterialExpressionCustom, -100, 0)
        custom.set_editor_property("code", shader)
        custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        vector_type = unreal.MaterialExpressionCameraVectorWS if sky else unreal.MaterialExpressionPixelNormalWS
        vector_node = edit.create_material_expression(material, vector_type, -500, -140)
        vector_name = "CameraVector" if sky else "SurfaceNormal"
        sources = list(zip((vector_name, "DarkColor", "LightColor"), [vector_node, *color_nodes]))
        custom.set_editor_property("inputs", [make_struct(unreal.CustomInput, input_name=entry[0]) for entry in sources])
        for input_name, source in sources:
            if not edit.connect_material_expressions(source, "", custom, input_name):
                raise RuntimeError(f"Could not connect {input_name} in {name}")
        output = custom
    else:
        output = color_nodes[0]

    if not edit.connect_material_property(output, "", slot):
        raise RuntimeError(f"Could not connect the output of {name}")
    errors = edit.recompile_material(material)
    if errors:
        unreal.log_warning(f"Solar system material {name}: {errors}")
    save_asset(material)
    return material


def load_level(levels):
    current_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if current_world and current_world.get_path_name().split(".")[0] == MAP:
        return
    if unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages():
        raise RuntimeError("Save the current level before opening the solar system prototype.")
    opened = levels.load_level(MAP) if unreal.EditorAssetLibrary.does_asset_exist(MAP) else levels.new_level(MAP)
    if not opened:
        raise RuntimeError(f"Could not open {MAP}")


def orbit_position(body):
    _, radius, angle, inclination, _ = body
    phase = math.radians(angle)
    tilt = math.radians(inclination)
    y = radius * math.sin(phase)
    return unreal.Vector(radius * math.cos(phase), y * math.cos(tilt), y * math.sin(tilt))


def fill_native_definition(definition_class, sphere, rock, materials):
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", definition_class)
    definition, created = get_or_create_asset(ROOT + "/DA_SolarSystem", definition_class, factory)
    if not created:
        return definition

    def body_settings(body):
        name, radius, angle, inclination, scale = body
        return make_struct(unreal.NGSolarBody, mesh=sphere, material=materials[name], mesh_scale=scale,
                           orbit_radius=radius, orbit_angle=angle, inclination=inclination)

    definition.set_editor_property("sun", body_settings(SUN))
    definition.set_editor_property("sun_light_rotation", SUN_ROTATION)
    definition.set_editor_property("planets", [make_struct(unreal.NGSolarPlanet, body=body_settings(body),
                                    moons=[body_settings(moon) for moon in moons]) for body, moons in PLANETS])
    belt = definition.get_editor_property("asteroid_belt")
    belt.set_editor_property("meshes", [make_struct(unreal.NGAsteroidMesh, mesh=rock, weight=1)])
    definition.set_editor_property("asteroid_belt", belt)
    definition.set_editor_property("sky_mesh", sphere)
    definition.set_editor_property("sky_material", materials["Stars"])
    definition.set_editor_property("dust_mesh", sphere)
    definition.set_editor_property("dust_material", materials["Dust"])
    save_asset(definition)
    return definition


def assign_prototype_planet_ids(definition):
    planets = list(definition.get_editor_property("planets"))
    ids_by_material = {"M_Ocean": "Ocean", "M_OceanPlanet": "Ocean", "M_Dunes": "Dunes", "M_Ice": "Ice"}
    changed = False
    used_ids = {str(planet.get_editor_property("planet_id")).lower() for planet in planets}
    for planet in planets:
        if str(planet.get_editor_property("planet_id")) != "None":
            continue
        material = planet.get_editor_property("body").get_editor_property("material")
        planet_id = ids_by_material.get(material.get_name()) if material else None
        if planet_id and planet_id.lower() not in used_ids:
            planet.set_editor_property("planet_id", unreal.Name(planet_id))
            used_ids.add(planet_id.lower())
            changed = True
    if changed:
        definition.set_editor_property("planets", planets)
        save_asset(definition)


def add_point_branch(graph, transforms, mesh, material=None):
    point_node, point_settings = graph.add_node_of_type(unreal.PCGCreatePointsSettings)
    spawner_node, spawner_settings = graph.add_node_of_type(unreal.PCGStaticMeshSpawnerSettings)
    if not point_node or not spawner_node:
        raise RuntimeError("Could not create preview PCG nodes.")

    points = [make_struct(unreal.PCGPoint, transform=transform, density=1.0, seed=index + 1)
              for index, transform in enumerate(transforms)]
    point_settings.set_editor_property("points_to_create", points)
    descriptor = unreal.PCGSoftISMComponentDescriptor()
    descriptor.set_editor_property("static_mesh", mesh)
    if material:
        descriptor.set_editor_property("override_materials", [material])
        descriptor.set_editor_property("cast_shadow", False)
    spawner_settings.set_mesh_selector_type(unreal.PCGMeshSelectorWeighted)
    selector = spawner_settings.get_editor_property("mesh_selector_parameters")
    selector.set_editor_property("mesh_entries", [make_struct(unreal.PCGMeshSelectorWeightedEntry, descriptor=descriptor, weight=1)])
    if not graph.add_edge(point_node, "Out", spawner_node, "In") or not graph.add_edge(spawner_node, "Out", graph.get_output_node(), "Out"):
        raise RuntimeError("Could not connect the preview PCG graph.")


def make_preview_graph(rock, sphere, dust_material):
    graph, created = get_or_create_asset(ROOT + "/PCG_SolarSystemPreview", unreal.PCGGraph, unreal.PCGGraphFactory())
    if not created:
        return graph
    rng = random.Random(SEED)
    asteroids = []
    for _ in range(2600):
        phase = rng.uniform(0, math.tau)
        if rng.random() < 0.55:
            phase = rng.randrange(7) * math.tau / 7 + rng.uniform(-0.15, 0.15)
        radius = math.sqrt(rng.uniform(81000 ** 2, 109000 ** 2))
        position = unreal.Vector(radius * math.cos(phase), radius * math.sin(phase), (rng.random() - rng.random()) * 8500)
        scale = ASTEROID_SCALE_MIN + (ASTEROID_SCALE_MAX - ASTEROID_SCALE_MIN) * rng.random() ** 2
        rotation = unreal.Rotator(roll=rng.uniform(0, 360), pitch=rng.uniform(0, 360), yaw=rng.uniform(0, 360))
        asteroids.append(make_struct(unreal.Transform, translation=position, rotation=rotation.quaternion(), scale3d=unreal.Vector(scale, scale, scale)))
    dust = []
    for _ in range(2200):
        position = START + unreal.Vector(rng.uniform(-26000, 26000), rng.uniform(-11000, 11000), rng.uniform(-7000, 7000))
        scale = rng.uniform(0.02, 0.08)
        dust.append(make_struct(unreal.Transform, translation=position, scale3d=unreal.Vector(scale, scale, scale)))
    add_point_branch(graph, asteroids, rock)
    add_point_branch(graph, dust, sphere, dust_material)
    save_asset(graph)
    return graph


def populate_preview(actors, sphere, rock, materials):
    def mesh_actor(name, position, scale):
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, position)
        actor.set_actor_label(name)
        actor.set_editor_property("tags", [PREVIEW_TAG])
        actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
        component = actor.get_editor_property("static_mesh_component")
        component.set_static_mesh(sphere)
        component.set_material(0, materials[name])
        component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        if name == "Stars":
            component.set_editor_property("cast_shadow", False)

    mesh_actor("Stars", unreal.Vector(), 9000)
    mesh_actor(SUN[0], orbit_position(SUN), SUN[4])
    for planet, moons in PLANETS:
        position = orbit_position(planet)
        mesh_actor(planet[0], position, planet[4])
        for moon in moons:
            mesh_actor(moon[0], position + orbit_position(moon), moon[4])

    light = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(), SUN_ROTATION)
    light.set_actor_label("Sun Light")
    light.set_editor_property("tags", [PREVIEW_TAG])
    light_component = light.get_editor_property("light_component")
    light_component.set_light_color(SUN_COLOR)
    light_component.set_intensity(3.5)
    light_component.set_editor_property("atmosphere_sun_light", False)
    light_component.set_forward_shading_priority(1)

    graph = make_preview_graph(rock, sphere, materials["Dust"])
    pcg = unreal.get_editor_subsystem(unreal.PCGEditorSubsystem)
    instance = pcg.spawn_graph_instance(graph, "Preview Asteroid Belt and Dust", unreal.Transform())
    volume = instance.get_editor_property("actor")
    volume.set_editor_property("tags", [PREVIEW_TAG])
    component = volume.get_component_by_class(unreal.PCGComponent)
    component.set_editor_property("generation_trigger", unreal.PCGComponentGenerationTrigger.GENERATE_ON_LOAD)
    pcg.execute_graph_instance(component)
    return volume


def configure_view(actors, level_actors):
    if not any(actor.get_actor_label() == "Space Exposure" for actor in level_actors):
        exposure = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector())
        exposure.set_actor_label("Space Exposure")
        exposure.set_editor_property("unbound", True)
        settings = exposure.get_editor_property("settings")
        settings.set_editor_property("override_auto_exposure_min_brightness", True)
        settings.set_editor_property("override_auto_exposure_max_brightness", True)
        settings.set_editor_property("auto_exposure_min_brightness", 0.0)
        settings.set_editor_property("auto_exposure_max_brightness", 0.0)
        exposure.set_editor_property("settings", settings)

    if not any(actor.get_actor_label() == "Starlight Fill" for actor in level_actors):
        fill = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(), unreal.Rotator(pitch=-12, yaw=160))
        fill.set_actor_label("Starlight Fill")
        component = fill.get_editor_property("light_component")
        component.set_light_color(unreal.LinearColor(0.58, 0.70, 1.0, 1.0))
        component.set_intensity(0.3)
        component.set_editor_property("cast_shadows", False)
        component.set_editor_property("atmosphere_sun_light", False)


def main():
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    load_level(levels)
    sphere = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Sphere.Sphere")
    rock = unreal.EditorAssetLibrary.load_asset("/Game/Effects/Meshes/Rocks/ultkedqjw_LOD7.ultkedqjw_LOD7")
    if not sphere or not rock:
        raise RuntimeError("The sphere and asteroid prototype meshes must be available.")

    materials = {
        "Sun": make_material("Sun", [(18.0, 8.0, 2.3)]),
        "Stars": make_material("Stars", [], SKY_SHADER, sky=True),
        "Ocean": make_material("Ocean", [(0.007, 0.035, 0.085), (0.055, 0.36, 0.39)], BODY_SHADER),
        "Dunes": make_material("Dunes", [(0.13, 0.029, 0.011), (0.57, 0.24, 0.07)], BODY_SHADER),
        "Ice": make_material("Ice", [(0.025, 0.06, 0.18), (0.35, 0.58, 0.95)], BODY_SHADER),
        "Moon": make_material("Moon", [(0.035, 0.031, 0.028), (0.25, 0.22, 0.2)], BODY_SHADER),
        "Dust": make_material("Dust", [(0.28, 0.44, 0.7)]),
    }

    level_actors = actors.get_all_level_actors()
    if not any(isinstance(actor, unreal.PlayerStart) for actor in level_actors):
        actors.spawn_actor_from_class(unreal.PlayerStart, START, START_ROTATION)

    preview = [actor for actor in level_actors if actor.actor_has_tag(PREVIEW_TAG)]
    generator_class = getattr(unreal, "NGSolarSystemGenerator", None)
    definition_class = getattr(unreal, "NGSolarSystemDefinition", None)
    if not (generator_class and definition_class):
        configure_view(actors, level_actors)
    if generator_class and definition_class:
        definition = fill_native_definition(definition_class, sphere, rock, materials)
        assign_prototype_planet_ids(definition)
        generator = next((actor for actor in level_actors if isinstance(actor, generator_class)), None)
        if not generator:
            generator = actors.spawn_actor_from_class(generator_class, unreal.Vector())
            generator.set_actor_label("Solar System Generator")
            generator.set_editor_property("system_definition", definition)
        for actor in preview:
            if not actors.destroy_actor(actor):
                raise RuntimeError(f"Could not replace the prototype actor {actor.get_actor_label()}")
        result = "Native generator assigned to DA_SolarSystem. Start Play to generate the solar system."
    elif preview:
        volume = next((actor for actor in preview if isinstance(actor, unreal.PCGVolume)), None)
        if volume:
            component = volume.get_component_by_class(unreal.PCGComponent)
            component.set_editor_property("generation_trigger", unreal.PCGComponentGenerationTrigger.GENERATE_ON_LOAD)
            if not component.get_editor_property("generated"):
                pcg = unreal.get_editor_subsystem(unreal.PCGEditorSubsystem)
                pcg.execute_graph_instance(component)
        result = "Prototype preview already exists. Rebuild NEXTGENONE to wire the native generator."
    else:
        populate_preview(actors, sphere, rock, materials)
        result = "Prototype preview created. Rebuild NEXTGENONE to wire the native generator."

    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {MAP}")
    unreal.log(result)
    return result


if __name__ == "__main__":
    main()

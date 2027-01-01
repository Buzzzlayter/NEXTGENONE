import unreal as ue


ROOT = "/Game/Gameplay/Building/Sets/"
KIT = "/Game/Gameplay/Building/ID_ConstructionKit"
SETS = {
    "WallBay": "Wall Bay",
    "CornerBay": "Corner Bay",
    "BridgeBay": "Bridge Bay",
    "DoorCorner": "Door Corner",
    "Habitat": "Habitat",
    "Station": "Main Station",
    "Hangar": "Hangar",
    "Outpost": "Outpost",
}


def read_parts(key):
    actors = ue.get_editor_subsystem(ue.EditorActorSubsystem)
    blueprint = ue.EditorAssetLibrary.load_asset(ROOT + "BP_Set_" + key)
    instance = actors.spawn_actor_from_class(blueprint.generated_class(), ue.Vector(), transient=True)
    try:
        parts = []
        for component in instance.get_components_by_class(ue.StaticMeshComponent):
            mesh = component.static_mesh
            transform = component.get_world_transform()
            if not mesh or min(transform.scale3d.to_tuple()) <= 0 or min(mesh.get_bounds().box_extent.to_tuple()) <= 0:
                raise ValueError(component.get_path_name())
            part = ue.NGBuildPart()
            part.set_editor_property("mesh", mesh)
            part.set_editor_property("transform", transform)
            parts.append(part)
        if not 1 <= len(parts) <= 128:
            raise ValueError(key)
        return parts
    finally:
        actors.destroy_actor(instance)


def bake_sets():
    if ue.EditorLevelLibrary.get_pie_worlds(False):
        raise RuntimeError("PIE active")
    library = ue.EditorAssetLibrary
    dirty = {p.get_path_name() for p in ue.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    targets = {ROOT + prefix + key for key in SETS for prefix in ("DA_Set_", "BP_Set_")}
    if dirty.intersection(targets | {KIT}):
        raise RuntimeError("Unsaved building assets")
    kit = library.load_asset(KIT)
    defaults = ue.get_default_object(kit.generated_class())
    access = next(f for f in defaults.get_editor_property("fragments")
                  if f.get_class().get_name() == "NGInventoryFragment_Construction")
    previous = list(access.get_editor_property("blueprints"))
    parts = {key: read_parts(key) for key in SETS}
    definitions = []
    for key, label in SETS.items():
        name = "DA_Set_" + key
        if library.does_asset_exist(ROOT + name):
            definition = library.load_asset(ROOT + name)
        else:
            factory = ue.DataAssetFactory()
            factory.set_editor_property("data_asset_class", ue.NGBuildDefinition)
            definition = ue.AssetToolsHelpers.get_asset_tools().create_asset(
                name, ROOT.rstrip("/"), ue.NGBuildDefinition, factory)
        definition.set_editor_property("display_name", label)
        definition.set_editor_property("category", "Sets")
        definition.set_editor_property("parts", parts[key])
        if not library.save_loaded_asset(definition, False):
            raise RuntimeError(name)
        definitions.append(definition)
    kit.modify()
    defaults.modify()
    access.modify()
    access.set_editor_property("blueprints", definitions + [item for item in previous if item not in definitions])
    if not library.save_loaded_asset(kit, False):
        raise RuntimeError(KIT)
    return {key: len(value) for key, value in parts.items()}


if __name__ == "__main__":
    print(bake_sets())

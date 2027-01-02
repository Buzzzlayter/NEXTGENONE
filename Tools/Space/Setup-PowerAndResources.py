import unreal


RESOURCES_DIR = "/Game/Gameplay/Inventory/Resources"
INVENTORY_DIR = "/Game/Gameplay/Inventory"
BUILD_CATALOG_DIR = "/Game/Gameplay/Building/Catalog"

ELEMENT_SPECS = [
    ("ID_Elem_Aluminum", "Aluminum (Al)", "Light aerospace alloy element for solar frames.", "/Game/Space/Meshes/Geology/SM_Mineral_1", 14, 1, 3, 0.45),
    ("ID_Elem_Zinc", "Zinc (Zn)", "Battery anode metal for robot power cells.", "/Game/Space/Meshes/Geology/SM_Mineral_2", 14, 1, 3, 0.45),
    ("ID_Elem_Copper", "Copper (Cu)", "High-conductivity wiring element.", "/Game/Space/Meshes/Geology/SM_Mineral_3", 14, 1, 3, 0.45),
    ("ID_Elem_Silicon", "Silicon (Si)", "Photovoltaic semiconductor crystal for solar panels.", "/Game/Space/Meshes/Geology/SM_Rock_2", 14, 1, 3, 0.42),
    ("ID_Elem_Iron", "Iron (Fe)", "Structural alloy base metal.", "/Game/Space/Meshes/Geology/SM_Rock_5", 14, 1, 4, 0.45),
    ("ID_Elem_Lithium", "Lithium (Li)", "High-density energy storage element.", "/Game/Space/Meshes/Geology/SM_Mineral_1", 10, 1, 2, 0.40),
]


def ensure_bp_item_def(package_dir, asset_name, display_name, max_stack=50, pickup_mesh_path=None):
    full_path = f"{package_dir}/{asset_name}"
    bp = unreal.load_asset(full_path)
    if not bp:
        asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.NGInventoryItemDefinition)
        bp = asset_tools.create_asset(asset_name, package_dir, unreal.Blueprint, factory)
    gen_class = bp.generated_class()
    cdo = unreal.get_default_object(gen_class)
    cdo.set_editor_property("display_name", unreal.Text(display_name))
    cdo.set_editor_property("max_stack_size", max_stack)
    if pickup_mesh_path:
        pm = unreal.load_asset(pickup_mesh_path)
        if pm:
            cdo.set_editor_property("pickup_mesh", pm)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_loaded_asset(bp)
    return bp


def setup_battery_consumable():
    bp = ensure_bp_item_def(INVENTORY_DIR, "ID_Battery_ZnLi", "Battery Cell (Zn-Li)", 10)
    gen_class = bp.generated_class()
    cdo = unreal.get_default_object(gen_class)
    bat_cls = unreal.load_class(None, "/Script/NEXTGENONE.NGInventoryFragment_Battery")
    act_cls = unreal.load_class(None, "/Script/GameplayFoundation.NGInventoryFragment_ItemActions")
    ability_cls = unreal.load_class(None, "/Script/NEXTGENONE.NGActivateBatteryAbility")
    fragments = list(cdo.get_editor_property("fragments"))
    has_battery = any(f.get_class() == bat_cls for f in fragments)
    has_actions = any(f.get_class() == act_cls for f in fragments)
    if not has_battery:
        bat_frag = unreal.new_object(bat_cls, outer=cdo)
        fragments.append(bat_frag)
    if not has_actions:
        act_frag = unreal.new_object(act_cls, outer=cdo)
        try:
            act_frag.set_editor_property("activation_ability", ability_cls)
        except Exception as exc:
            unreal.log_warning(f"[Setup-PowerAndResources] Note: set ActivationAbility on ID_Battery_ZnLi manually if needed ({exc})")
        fragments.append(act_frag)
    cdo.set_editor_property("fragments", fragments)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_loaded_asset(bp)
    return bp


def setup_solar_panel_build(al_bp, si_bp, cu_bp):
    full_path = f"{BUILD_CATALOG_DIR}/DA_Build_SolarPanel"
    da = unreal.load_asset(full_path)
    if not da:
        asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.NGBuildDefinition)
        da = asset_tools.create_asset("DA_Build_SolarPanel", BUILD_CATALOG_DIR, unreal.NGBuildDefinition, factory)

    da.set_editor_property("display_name", unreal.Text("Solar Panel"))
    da.set_editor_property("category", unreal.Text("Power"))
    da.set_editor_property("placement_mode", unreal.NGBuildPlacementMode.SURFACE_PROP)
    da.set_editor_property("power_charge_radius", 800.0)
    da.set_editor_property("power_charge_rate_per_second", 12.0)

    panel_mesh = unreal.load_asset("/Game/ModularSciFi/StaticMeshes/HardSurfaceEnvironment/Panel_1/SM_Panel_1_Merged")
    if panel_mesh:
        part = unreal.NGBuildPart()
        part.set_editor_property("mesh", panel_mesh)
        part.set_editor_property("transform", unreal.Transform(unreal.Vector(0, 0, 80), unreal.Rotator(25, 0, 0), unreal.Vector(1.0, 1.0, 1.0)))
        da.set_editor_property("parts", [part])

    costs = []
    for item_bp, count in ((al_bp, 2), (si_bp, 2), (cu_bp, 1)):
        entry = unreal.NGBuildCostEntry()
        entry.set_editor_property("item_class", item_bp.generated_class())
        entry.set_editor_property("count", count)
        costs.append(entry)
    da.set_editor_property("build_cost", costs)
    unreal.EditorAssetLibrary.save_loaded_asset(da)

    # Register in ID_ConstructionKit if present
    kit_bp = unreal.load_asset("/Game/Gameplay/Building/ID_ConstructionKit")
    const_cls = unreal.load_class(None, "/Script/NEXTGENONE.NGInventoryFragment_Construction")
    if kit_bp and const_cls:
        kit_cdo = unreal.get_default_object(kit_bp.generated_class())
        for frag in kit_cdo.get_editor_property("fragments"):
            if frag.get_class() == const_cls:
                bps = list(frag.get_editor_property("blueprints"))
                if da not in bps:
                    bps.append(da)
                    frag.set_editor_property("blueprints", bps)
                    unreal.BlueprintEditorLibrary.compile_blueprint(kit_bp)
                    unreal.EditorAssetLibrary.save_loaded_asset(kit_bp)
                break
    return da


def setup_asteroid_deposits(item_bps, battery_bp):
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    asteroids = [a for a in actor_sub.get_all_level_actors() if isinstance(a, unreal.NGPlayableAsteroid)]
    loaded_map = False
    if not asteroids:
        if level_sub.load_level("/Game/Space/L_SolarSystemPrototype"):
            loaded_map = True
            asteroids = [a for a in actor_sub.get_all_level_actors() if isinstance(a, unreal.NGPlayableAsteroid)]
    if not asteroids:
        return []

    deposits = []
    for (asset_name, display_name, _desc, mesh_path, node_count, min_amt, max_amt, scale), bp in zip(ELEMENT_SPECS, item_bps):
        dep = unreal.NGPlayableAsteroidResourceDeposit()
        dep.set_editor_property("deposit_title", unreal.Text(f"Deposit: {display_name}"))
        dep.set_editor_property("item_class", bp.generated_class())
        mesh = unreal.load_asset(mesh_path)
        if mesh:
            dep.set_editor_property("mesh", mesh)
        dep.set_editor_property("node_count", node_count)
        dep.set_editor_property("min_amount", min_amt)
        dep.set_editor_property("max_amount", max_amt)
        dep.set_editor_property("mesh_scale", scale)
        deposits.append(dep)

    bat_dep = unreal.NGPlayableAsteroidResourceDeposit()
    bat_dep.set_editor_property("deposit_title", unreal.Text("Power Cache: Zn-Li Battery"))
    bat_dep.set_editor_property("item_class", battery_bp.generated_class())
    crate_mesh = unreal.load_asset("/Game/ModularSciFi/StaticMeshes/HardSurfaceEnvironment/CargoContainer_1/SM_CargoContainer_1_Merged")
    if crate_mesh:
        bat_dep.set_editor_property("mesh", crate_mesh)
    bat_dep.set_editor_property("node_count", 10)
    bat_dep.set_editor_property("min_amount", 1)
    bat_dep.set_editor_property("max_amount", 2)
    bat_dep.set_editor_property("mesh_scale", 0.35)
    deposits.append(bat_dep)

    updated = []
    for ast in asteroids:
        ast.set_editor_property("resource_deposits", deposits)
        updated.append(ast.get_actor_label())
    if loaded_map and updated:
        level_sub.save_current_level()
    return updated


def main():
    item_bps = []
    for asset_name, display_name, _desc, mesh_path, _cnt, _min, _max, _scale in ELEMENT_SPECS:
        item_bps.append(ensure_bp_item_def(RESOURCES_DIR, asset_name, display_name, 99, mesh_path))
    battery_bp = setup_battery_consumable()
    solar_da = setup_solar_panel_build(item_bps[0], item_bps[3], item_bps[2])
    asteroids = setup_asteroid_deposits(item_bps, battery_bp)
    return {
        "elements": [bp.get_path_name() for bp in item_bps],
        "battery": battery_bp.get_path_name(),
        "solar_panel": solar_da.get_path_name(),
        "asteroids_configured": asteroids,
    }


if __name__ == "__main__":
    print(main())

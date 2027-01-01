import unreal as u
from pathlib import Path

A = u.EditorAssetLibrary
E = u.MaterialEditingLibrary
root = '/Game/Space/Materials/'
source = u.load_asset(root+'M_AccretionSky')
instance = u.load_asset(root+'MI_AccretionSky')
folder = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Tools/Space'
assert not u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()

def variant(original):
    path = root+original.get_name()+'_VioletVolume'
    if A.does_asset_exist(path):
        result = u.load_asset(path)
        assert result.get_outermost() not in u.EditorLoadingAndSavingUtils.get_dirty_content_packages()
        return result
    return A.duplicate_loaded_asset(original,path)

def sky_node(material):
    return next(x for x in E.get_material_expressions(material)
                if isinstance(x,u.MaterialExpressionCustom) and 'FMilkyWayLayers' in x.get_editor_property('code'))

code = sky_node(source).get_editor_property('code')
start = code.index('    float3 VioletShell')
end = code.index('    float3 Nursery',start)
code = code[:start]+(folder/'VioletVolume.hlsl').read_text()+code[end:]
call = 'float3 filamentsColor = layers.VioletShell(uv,seedOffset,pixel*3.14);'
assert code.count(call)==1
code = code.replace(call,'''float3 delta = dustDir - drift;
        float2 depthShift = float2(dot(delta,right),dot(delta,up))*0.84;
        float3 filamentsColor = layers.VioletShell(uv,seedOffset,pixel*3.14,depthShift);''')
material = variant(source)
node = sky_node(material)
material.modify()
node.modify()
node.set_editor_property('code',code)
errors = E.recompile_material(material)
assert not errors,errors
assert A.save_loaded_asset(material,False)
preview = variant(instance)
E.set_material_instance_parent(preview,material)
E.update_material_instance(preview)
assert A.save_loaded_asset(preview,False)

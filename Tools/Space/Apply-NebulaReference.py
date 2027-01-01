import unreal as u
from pathlib import Path

assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary
root = '/Game/Space/Materials/'
preview_root = root + 'NebulaReference/'
project = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
source = u.load_asset(root + 'M_AccretionSky')
original = u.load_asset(root + 'MI_AccretionSky')
assert source and original

def duplicate(asset, name):
    path = preview_root + name
    return u.load_asset(path) if assets.does_asset_exist(path) else assets.duplicate_loaded_asset(asset, path)

def import_plate(name):
    task = u.AssetImportTask()
    task.set_editor_properties({
        'filename': str(project / 'Saved/NebulaReference' / (name + '.png')),
        'destination_path': preview_root.rstrip('/'),
        'automated': True,
        'replace_existing': False,
        'save': False,
    })
    path = preview_root + name
    if not assets.does_asset_exist(path):
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = u.load_asset(path)
    assert texture, path
    texture.set_editor_properties({
        'compression_settings': u.TextureCompressionSettings.TC_BC7,
        'srgb': True,
        'address_x': u.TextureAddress.TA_CLAMP,
        'address_y': u.TextureAddress.TA_CLAMP,
        'mip_gen_settings': u.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE,
        'compression_no_alpha': True,
        'lod_group': u.TextureGroup.TEXTUREGROUP_SKYBOX,
    })
    assert assets.save_loaded_asset(texture, False)
    return texture

def sky_expression(material):
    return next(node for node in edit.get_material_expressions(material)
                if isinstance(node, u.MaterialExpressionCustom)
                and 'FMilkyWayLayers' in node.get_editor_property('code'))

def connect_plate(material, node, name, texture, y):
    expressions = edit.get_material_expressions(material)
    sampled = next((e for e in expressions if isinstance(e, u.MaterialExpressionTextureObject)
                    and e.get_editor_property('texture') == texture), None)
    if sampled is None:
        sampled = edit.create_material_expression(material, u.MaterialExpressionTextureObject, -830, y)
        sampled.set_editor_property('texture', texture)
    assert edit.connect_material_expressions(sampled, '', node, name)

material = duplicate(source, 'M_AccretionSky_NebulaReference')
node = sky_expression(material)
clear_sky = u.load_asset(root + 'M_AccretionSky_Clear')
assert clear_sky
code = sky_expression(clear_sky).get_editor_property('code')
projection = (project / 'Tools/Space/NebulaReference.hlsl').read_text()
assert code.count('float starPatch =') == 1
assert code.count('return (luminous + bright + faint)') == 1
code = code.replace('float starPatch =', projection + '\nfloat starPatch =')
code = code.replace('return (luminous + bright + faint)', 'return nebula + (luminous + bright + faint)')
node.set_editor_property('code', code)
inputs = list(node.get_editor_property('inputs'))
names = ('NebulaFilaments', 'NebulaClouds')
for name in names:
    if name not in {str(pin.get_editor_property('input_name')) for pin in inputs}:
        pin = u.CustomInput()
        pin.set_editor_property('input_name', name)
        inputs.append(pin)
node.set_editor_property('inputs', inputs)
for index, name in enumerate(names):
    connect_plate(material, node, name, import_plate('T_' + name), 1120 + index * 190)
assert all(edit.get_inputs_for_material_expression(material, node))
errors = edit.recompile_material(material)
assert not errors, errors
assert assets.save_loaded_asset(material, False)
instance = duplicate(original, 'MI_AccretionSky_NebulaReference')
edit.set_material_instance_parent(instance, material)
edit.set_material_instance_scalar_parameter_value(instance, 'Star Intensity', 0.015)
edit.update_material_instance(instance)
assert assets.save_loaded_asset(instance, False)

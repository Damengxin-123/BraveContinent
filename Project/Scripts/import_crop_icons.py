"""在虚幻编辑器导入四种庭院物品图标，保留已有物品表行。"""
from pathlib import Path
import json
import unreal as u

project = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
source = project.parent / '美术资源' / '物品图标' / '原图'
destination = '/Game/项目内容/玩家住宅/农田/图标'
library = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
textures = {}
for name in ['小麦种子', '胡萝卜种子', '小麦', '胡萝卜']:
    path = destination + '/' + name
    if library.does_asset_exist(path):
        icon = library.load_asset(path)
    else:
        task = u.AssetImportTask()
        task.filename = str(source / (name + '.png'))
        task.destination_path = destination
        task.destination_name = name
        task.automated = True
        task.factory = u.TextureFactory()
        tools.import_asset_tasks([task])
        icon = task.get_objects()[0]
        icon.set_editor_property('compression_settings', u.TextureCompressionSettings.TC_EDITOR_ICON)
        icon.set_editor_property('lod_group', u.TextureGroup.TEXTUREGROUP_UI)
        icon.set_editor_property('mip_gen_settings', u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        icon.set_editor_property('max_texture_size', 256)
        assert library.save_loaded_asset(icon, False)
    textures['材料_' + name] = icon.get_path_name()

# 只追加缺少的图标绑定，旧表逐项核对通过后才保存。
table = library.load_asset('/Game/项目内容/功能资产/玩法配置/物品资产表')
dt = u.DataTableFunctionLibrary
old = json.loads(dt.export_data_table_to_json_string(table))
present = {row['Name'] for row in old}
extra = [{'Name': key, 'Icon': path, 'SkillFlow': 'None'}
         for key, path in textures.items() if key not in present]
if extra:
    assert dt.fill_data_table_from_json_string(table, json.dumps(old + extra, ensure_ascii=False))
rows = {row['Name']: row for row in json.loads(dt.export_data_table_to_json_string(table))}
assert all(rows[row['Name']] == row for row in old)
assert all(path in rows[key]['Icon'] for key, path in textures.items())
if extra:
    assert library.save_loaded_asset(table, False)

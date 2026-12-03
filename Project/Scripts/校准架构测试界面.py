"""修正测试图标引用和小地图范围，保留迁入的前端布局。"""
import unreal,json
from pathlib import Path
root=Path(unreal.Paths.project_dir())
table=unreal.load_asset('/Game/项目内容/测试资产/架构测试/数据表/测试装备')
rows=(root/'迁移/测试数据/m_pEquipmentItemTable.json').read_text(encoding='utf-8')
assert unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table,rows)
assert unreal.EditorAssetLibrary.save_loaded_asset(table)
records=json.loads((root/'迁移/LxARPG界面依赖清单.json').read_text(encoding='utf-8'))['assets']
map_path=next(a['path'] for a in records if a['class']=='LxMinimapMapData')
map_data=unreal.load_asset(map_path)
map_data.set_editor_property('map_name','架构试验场')
# 新场景尚未烘焙底图，保留真实坐标标记，不展示原地图的地形。
map_data.set_editor_property('map_texture',None)
map_data.set_editor_property('world_center_meters',unreal.Vector2D(0.00,0.00))
map_data.set_editor_property('world_size_meters',unreal.Vector2D(60.00,40.00))
markers=[]
for name,location in [('服务台',(1.00,1.80,0.55)),('训练木桩',(4.50,0.00,1.00))]:
    marker=unreal.LxMinimapMarker()
    marker.set_editor_properties({'marker_id':name,'label':name,'location_meters':unreal.Vector(*location),'type':unreal.LxMinimapMarkerType.PLACE,'visible':True})
    markers.append(marker)
map_data.set_editor_property('fixed_markers',markers)
assert unreal.EditorAssetLibrary.save_loaded_asset(map_data)
blueprint=unreal.load_asset('/Game/项目内容/测试资产/架构测试/交互/测试服务台')
defaults=unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class('/Game/项目内容/测试资产/架构测试/交互/测试服务台'))
defaults.get_editor_property('label').set_text('服务台 [F]')
assert unreal.EditorAssetLibrary.save_loaded_asset(blueprint)
for actor in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if isinstance(actor,unreal.LxMigrationServiceActor): actor.get_editor_property('label').set_text('服务台 [F]')
assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()

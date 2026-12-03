"""按已核对计划使用官方资产接口移动资产、修正引用并补齐空目录。"""
import unreal,json
from pathlib import Path

root=Path(unreal.Paths.project_dir()).resolve()
plan=json.loads((root/'迁移/内容目录整理计划.json').read_text(encoding='utf-8'))
assert not unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages(), '存在人工未保存资产，请先处理'
assert not unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages(), '存在人工未保存关卡，请先处理'
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
assert world.get_path_name().startswith('/Engine/Maps/Entry.'), '请在空入口关卡执行，避免移动当前编辑关卡'
tools=unreal.AssetToolsHelpers.get_asset_tools()
operations=[]
for row in plan['moves']:
    assert unreal.EditorAssetLibrary.does_asset_exist(row['old']),row['old']
    assert not unreal.EditorAssetLibrary.does_asset_exist(row['new']),row['new']
    obj=unreal.load_asset(row['old'])
    assert obj,row['old']
    operations.append(unreal.AssetRenameData(asset=obj,new_package_path=row['new'].rsplit('/',1)[0],new_name=row['new'].rsplit('/',1)[1]))
for folder in plan['folders']:
    if not unreal.EditorAssetLibrary.does_directory_exist(folder):
        assert unreal.EditorAssetLibrary.make_directory(folder),folder
assert tools.rename_assets(operations), '部分移动失败，需检查结果后继续'
for row in plan['moves']:
    assert unreal.EditorAssetLibrary.does_asset_exist(row['new']),row['new']
# 按此次移动产生的具体路径修正，避免清理其他来源的重定向对象。
for row in plan['moves']:
    if unreal.EditorAssetLibrary.does_asset_exist(row['old']):
        await call_tool('EditorToolset.AssetToolset.FixUpRedirectors',path=row['old'],bDeleteRedirectors=True)
assert unreal.EditorAssetLibrary.save_directory('/Game',True,True)
registry=unreal.AssetRegistryHelpers.get_asset_registry()
visible=set(registry.get_sub_paths('/Game',True))
missing=[folder for folder in plan['folders'] if folder not in visible]
assert not missing,missing
report={'moved_assets':len(operations),'expected_folders':len(plan['folders']),'registered_folders':len(visible),'missing_folders':missing,'new_asset_paths':[r['new'] for r in plan['moves']]}
(root/'Saved/ContentOrganization/move_result.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')

"""重启编辑器后核对空目录持久性、资源数量、引用和旧包名兼容。"""
import unreal,json
from pathlib import Path
root=Path(unreal.Paths.project_dir()).resolve()
plan=json.loads((root/'迁移/内容目录整理计划.json').read_text(encoding='utf-8'))
registry=unreal.AssetRegistryHelpers.get_asset_registry()
paths=set(registry.get_sub_paths('/Game',True))
missing_folders=[p for p in plan['folders'] if p not in paths]
assert not missing_folders,missing_folders
assets=[a for a in registry.get_all_assets(True) if str(a.package_name).startswith('/Game/')]
known={str(a.package_name) for a in assets}
options=unreal.AssetRegistryDependencyOptions()
options.set_editor_properties({'include_hard_package_references':True,'include_soft_package_references':True,'include_game_package_references':True,'include_editor_only_package_references':True})
missing=[]
for asset in assets:
    for dep in registry.get_dependencies(asset.package_name,options) or []:
        if str(dep).startswith('/Game/') and str(dep) not in known:missing.append((str(asset.package_name),str(dep)))
assert not missing,missing
assert len(assets)==310,len(assets)
for row in plan['moves']:
    assert row['new'] in known,row['new']
    assert row['old'] not in known, '旧重定向资产尚未清理：'+row['old']
    assert unreal.load_object(None,row['old']+'.'+row['old'].rsplit('/',1)[1]),'旧包名兼容失败：'+row['old']
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
assert world.get_path_name()=='/Game/项目内容/关卡/测试/架构试验场.架构试验场'
old_roots=[p for p in paths if p in ['/Game/架构测试','/Game/基础框架','/Game/角色系统']]
report={'asset_count':len(assets),'moved_assets':len(plan['moves']),'folder_skeleton':len(plan['folders']),'missing_folders':missing_folders,'missing_dependencies':missing,'old_asset_redirectors':0,'old_package_names_loadable':True,'empty_folders_registered_after_restart':True,'old_root_folders':old_roots,'startup_map':world.get_path_name()}
(root/'Saved/ContentOrganization/validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')

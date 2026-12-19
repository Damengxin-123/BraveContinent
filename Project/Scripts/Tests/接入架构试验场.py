"""保留旧试炼场，创建使用原 LxARPG 架构的新测试入口并校验原 UI 蓝图。"""
import unreal
import json
from pathlib import Path

root = Path(unreal.Paths.project_dir())
records = json.loads((root/'迁移/LxARPG界面依赖清单.json').read_text(encoding='utf-8'))['assets']
report = {'ui_blueprints': [], 'failed': []}
for record in records:
    if record['class'].endswith('_C'):
        asset = unreal.load_asset(record['path'])
        ok = bool(asset) and unreal.BlueprintEditorLibrary.compile_blueprint(asset)
        report['ui_blueprints'].append(record['path'])
        if not ok: report['failed'].append(record['path'])
assert not report['failed'], str(report['failed'])

path = '/Game/项目内容/关卡/测试/架构试验场'
new_map = not unreal.EditorAssetLibrary.does_asset_exist(path)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
assert not new_map and world.get_path_name().startswith(path+'.'), '请先打开已保存的架构试验场；关卡复制需在独立编辑器会话完成'
world.get_world_settings().set_editor_property('default_game_mode', unreal.EditorAssetLibrary.load_blueprint_class('/Game/项目内容/测试资产/架构测试/系统/测试游戏模式'))
if not any(isinstance(a,unreal.LxMigrationServiceActor) for a in actors.get_all_level_actors()):
    for actor in actors.get_all_level_actors():
        if isinstance(actor, (unreal.BCMonsterCharacter, unreal.BCInteractionActor, unreal.BCCharacter)):
            assert actors.destroy_actor(actor)
    dummy = actors.spawn_actor_from_class(unreal.LxTrainingDummyCharacter, unreal.Vector(450.00, 0.00, 100.00))
    dummy.set_actor_label('伤害测试木桩')
    service = actors.spawn_actor_from_class(unreal.EditorAssetLibrary.load_blueprint_class('/Game/项目内容/测试资产/架构测试/交互/测试服务台'), unreal.Vector(100.00, 180.00, 55.00))
    service.set_actor_label('测试服务台')
    identity = unreal.GameplayTag()
    assert identity.import_text('(TagName="交互.架构测试.服务台")')
    service.get_editor_property('interaction').set_editor_property('interaction_id_tag', identity)
assert levels.save_current_level()
report['map'] = path
(root/'Saved/MigrationFull/UI编译与场景检查.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')

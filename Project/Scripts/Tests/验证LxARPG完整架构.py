"""在架构试验场进入游戏后执行，只读检查迁移类型、子系统与真实 UI 绑定。"""
import unreal
import json
import re
from pathlib import Path

root=Path(unreal.Paths.project_dir()).resolve()
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
assert world, '请先在架构试验场启动 PIE 并进入游戏'
instance=unreal.GameplayStatics.get_game_instance(world)
player=unreal.GameplayStatics.get_player_character(world,0)
assert isinstance(player,unreal.LxMigrationSampleCharacter)
assert isinstance(unreal.GameplayStatics.get_player_controller(world,0),unreal.LxPlayerController)
settings=unreal.get_default_object(unreal.load_class(None,'/Script/LxARPG.LxMigrationSettings'))
assert settings.get_editor_property('bEnableRuntimeSystems')
subsystems=['LxGameInstanceSubsystem','LxMainMenuSubsystem','LxLANSubsystem','LxPlayerSettingsSubsystem']
assert all(unreal.get_game_instance_subsystem(instance,getattr(unreal,name)) for name in subsystems)
ui=unreal.WidgetLibrary.get_all_widgets_of_class(world,unreal.LxUIManager,False)
assert len(ui)==1 and ui[0].get_class().get_path_name().startswith('/Game/项目内容/UI/')
classes=set()
for header in (root/'Source/LxARPG/LxSource/UI').rglob('*.h'):
    text=header.read_text(encoding='utf-8-sig')
    classes.update(name[1:] for name in re.findall(r'UCLASS\([\s\S]*?\)\s*class\s+(?:\w+_API\s+)?([UA]\w+)\s*:',text))
assert all(unreal.load_class(None,'/Script/LxARPG.'+name) for name in classes)
for name in ['LxSunActor','LxLampScheduleComponent','LxBuoyancyComponent','LxFloatingBodyActor','LxWaterSurfaceProvider']:
    assert unreal.load_class(None,'/Script/LxARPG.'+name),name
project=json.loads((root/'BraveContinent.uproject').read_text(encoding='utf-8-sig'))
assert not any(m['Name']=='LxMeshAssemblyRuntime' for m in project['Modules'])
assert not (root/'Source/LxARPG/LxSource/World/Ocean/LxOceanActor.h').exists()
data=player.get_component_by_class(unreal.LxCharacterDataTransactionComponent)
report={'passed':True,'loaded_ui_classes':len(classes),'active_subsystems':subsystems,'ui':ui[0].get_class().get_path_name(),'player':player.get_class().get_path_name(),'backpack_items':sum(1 for slot in data.get_all_backpack_items() if slot.get_item()),'skill_slots':len(data.get_all_skill_item_slots()),'professions':len(data.get_learned_professions()),'procedural_module_active':False}
folder=root/'Saved/MigrationFull';folder.mkdir(parents=True,exist_ok=True)
(folder/'完整架构检查.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')

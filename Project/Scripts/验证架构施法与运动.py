"""通过真实技能格子、伤害记录与增强输入验证施法和移动。"""
import unreal,asyncio,json
from pathlib import Path
Path(unreal.Paths.project_saved_dir()+"/MigrationFull").mkdir(parents=True,exist_ok=True)
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
player=unreal.GameplayStatics.get_player_character(world,0)
controller=unreal.GameplayStatics.get_player_controller(world,0)
ui=unreal.WidgetLibrary.get_all_widgets_of_class(world,unreal.LxUIManager,False)[0]
bag=unreal.WidgetLibrary.get_all_widgets_of_class(world,unreal.LxBackpackWidget,False)[0]
skill_panel=unreal.WidgetLibrary.get_all_widgets_of_class(world,unreal.LxSkillBackpackWidget,False)[0]
ui.set_child_ui_visible(bag,False);ui.set_child_ui_visible(skill_panel,True)
await asyncio.sleep(0.40)
grids=[w for w in unreal.WidgetLibrary.get_all_widgets_of_class(world,unreal.LxItemGridWidget,False) if w.item_is_vaild() and str(w.get_item_display_name())=='冲击术（测试）']
assert grids,'技能背包未显示真实技能'
dummy=unreal.GameplayStatics.get_all_actors_of_class(world,unreal.LxTrainingDummyCharacter)[0]
dummy.clear_damage_history()
player.set_actor_location(unreal.Vector(250.00,0.00,100.00),False,True)
await asyncio.sleep(0.15)
assert grids[0].start_use_item()
await asyncio.sleep(0.08)
grids[0].end_use_item()
await asyncio.sleep(0.90)
history=dummy.get_recent_damage_history()
assert history,'技能未通过原动画通知链造成实际伤害'
ui.set_child_ui_visible(skill_panel,False)
start=player.get_actor_location()
unreal.SystemLibrary.execute_console_command(world,'Input.+key W',controller)
await asyncio.sleep(0.50)
unreal.SystemLibrary.execute_console_command(world,'Input.-key W',controller)
end=player.get_actor_location()
distance=((end.x-start.x)**2+(end.y-start.y)**2)**0.5/100.00
assert distance>0.20,'增强输入未驱动角色运动'
report={'skill_damage_records':str(history),'walk_distance_m':round(distance,2),'skill_grid':grids[0].get_class().get_path_name()}
Path(unreal.Paths.project_saved_dir()+'/MigrationFull/施法运动检查.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')

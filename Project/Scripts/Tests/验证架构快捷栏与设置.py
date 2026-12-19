"""核对快捷栏引用、暂停取消施法以及设置捕获取消不会改写按键。"""
import unreal,asyncio,json
from pathlib import Path
Path(unreal.Paths.project_saved_dir()+"/MigrationReview").mkdir(parents=True,exist_ok=True)
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
player=unreal.GameplayStatics.get_player_character(world,0)
controller=unreal.GameplayStatics.get_player_controller(world,0)
controller.resume_from_pause_menu()
def widgets(kind):
    """读取本局的已构建界面。"""
    return unreal.WidgetLibrary.get_all_widgets_of_class(world,kind,False)
widgets(unreal.LxUIManager)[0].cancel_held_widget_actions()
assert unreal.LxMigrationAssetLibrary.check_skill_shortcut_reference(player,0,1)
await asyncio.sleep(0.25)
grids=[g for g in widgets(unreal.LxItemGridWidget) if g.item_is_vaild() and g.get_slot_type()==unreal.LxItemSlotType.SHORTCUT]
assert grids,'快捷栏没有绑定技能'
bar=widgets(unreal.LxShortcutBarWidget)[0]
assert bar.select_shortcut_grid(grids[0]) and bar.begin_use_selected_shortcut()
await asyncio.sleep(0.20)
cast=player.get_component_by_class(unreal.LxCharacterDataTransactionComponent)
assert cast.is_holding_skill_cast(),'快捷栏没有进入按住施法'
assert controller.toggle_pause_menu()
assert not cast.is_holding_skill_cast(),'暂停后仍在按住施法'
pause=controller.get_pause_menu_widget();pause.open_settings()
await asyncio.sleep(0.15)
settings=pause.get_editor_property('settings_widget')
assert settings and settings.is_editing()
subsystem=unreal.get_game_instance_subsystem(unreal.GameplayStatics.get_game_instance(world),unreal.LxPlayerSettingsSubsystem)
before=subsystem.get_effective_key(unreal.LxInputActionID.BACKPACK).export_text()
settings.open_input_settings_page();settings.begin_input_key_capture(unreal.LxInputActionID.BACKPACK)
assert settings.is_capturing_input_key()
assert pause.cancel_input_key_capture_if_active()
assert not settings.is_capturing_input_key()
settings.cancel_settings()
assert subsystem.get_effective_key(unreal.LxInputActionID.BACKPACK).export_text()==before
controller.resume_from_pause_menu();await asyncio.sleep(0.25)
assert not cast.is_holding_skill_cast()
Path(unreal.Paths.project_saved_dir()+'/MigrationReview/shortcuts_settings.json').write_text(json.dumps({'shortcut_reference':True,'pause_cancels_held_skill':True,'input_capture_cancel':True,'original_binding_preserved':True},ensure_ascii=False,indent=2),encoding='utf-8')

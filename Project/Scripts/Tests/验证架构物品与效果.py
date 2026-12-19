"""通过原 UI 格子的操作接口验证穿脱和消耗品链路。"""
import unreal,asyncio,json
from pathlib import Path
Path(unreal.Paths.project_saved_dir()+"/MigrationFull").mkdir(parents=True,exist_ok=True)
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
player=unreal.GameplayStatics.get_player_character(world,0)
data=player.get_component_by_class(unreal.LxCharacterDataTransactionComponent)
ui=unreal.WidgetLibrary.get_all_widgets_of_class(world,unreal.LxUIManager,False)[0]
ui.set_child_ui_visible(unreal.WidgetLibrary.get_all_widgets_of_class(world,unreal.LxBackpackWidget,False)[0],True)
await asyncio.sleep(0.25)
def tag(name):
    """读取已登记标签。"""
    value=unreal.GameplayTag(); assert value.import_text('(TagName="'+name+'")'); return value
def strength():
    """读取原属性模块的最终力量。"""
    return data.query_character_attribute_value(tag('属性.能力值.力量'))
def grid(name,slot_type):
    """找到绑定真实背包或装备槽的可见格子。"""
    found=[w for w in unreal.WidgetLibrary.get_all_widgets_of_class(world,unreal.LxItemGridWidget,False) if w.item_is_vaild() and str(w.get_item_display_name())==name and w.get_slot_type()==slot_type]
    assert found,name
    return found[0]
report={}
report['base_strength']=strength()
sword=grid('村里最好的剑',unreal.LxItemSlotType.BACKPACK)
controller=unreal.GameplayStatics.get_player_controller(world,0)
source_index=next(i for i,s in enumerate(data.get_all_backpack_items()) if s.get_item()==sword.get_current_item())
unreal.LxMigrationAssetLibrary.check_equipment_slot_transfer(controller,False,source_index,0)
await asyncio.sleep(0.30)
report['equipped_strength']=strength()
assert report['equipped_strength']==report['base_strength']+5.00,report
assert grid('村里最好的剑',unreal.LxItemSlotType.EQUIPMENT)
unreal.LxMigrationAssetLibrary.check_equipment_slot_transfer(controller,True,0,source_index)
await asyncio.sleep(0.30)
report['unequipped_strength']=strength()
assert report['unequipped_strength']==report['base_strength'],report
pot=grid('力量药剂（测试）',unreal.LxItemSlotType.BACKPACK)
report['potion_count_before']=str(pot.get_item_count())
assert pot.use_item()
await asyncio.sleep(0.30)
report['potion_count_after']=str(grid('力量药剂（测试）',unreal.LxItemSlotType.BACKPACK).get_item_count())
assert int(report['potion_count_after'])==int(report['potion_count_before'])-1
report['buff_count']=len(data.get_active_buffs())
report['buff_strength']=strength()
assert report['buff_count']==1 and report['buff_strength']==report['base_strength']+1.00,report
Path(unreal.Paths.project_saved_dir()+'/MigrationFull/界面物品操作检查.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')

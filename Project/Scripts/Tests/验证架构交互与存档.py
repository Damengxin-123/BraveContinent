"""使用原对话按钮接口打开真实业务窗口，并检查存档重载不重复发放。"""
import unreal,asyncio,json
from pathlib import Path
Path(unreal.Paths.project_saved_dir()+"/MigrationFull").mkdir(parents=True,exist_ok=True)
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
controller=unreal.GameplayStatics.get_player_controller(world,0)
player=unreal.GameplayStatics.get_player_character(world,0)
interaction=player.get_component_by_class(unreal.LxCharacterDataTransactionComponent)
player.set_actor_location(unreal.Vector(100.00,30.00,100.00),False,True)
await asyncio.sleep(0.30)
assert interaction.get_interactable_queue(), '服务台范围未注册'

def widget(kind):
    """取得当前玩家创建的原生布局控件。"""
    return unreal.WidgetLibrary.get_all_widgets_of_class(world,kind,False)[0]
async def open_dialogue():
    """通过输入配置中的 F 键打开服务台。"""
    interaction.cancel_interaction()
    unreal.SystemLibrary.execute_console_command(world,'Input.+key F',controller)
    await asyncio.sleep(0.08)
    unreal.SystemLibrary.execute_console_command(world,'Input.-key F',controller)
    await asyncio.sleep(0.20)
    dialogue=widget(unreal.LxDialogueInteractionWidget)
    return dialogue
async def select(text):
    """由原对话列表公开接口执行指定选项。"""
    dialogue=await open_dialogue()
    prompts=[str(dialogue.get_dialogue_option_prompt_text(i)) for i in range(dialogue.get_dialogue_option_count())]
    index=next((i for i,p in enumerate(prompts) if text in p),None)
    assert index is not None, (text,prompts)
    dialogue.submit_dialogue_option_index(index)
    await asyncio.sleep(0.30)

report={}
await select('仓库')
warehouse=widget(unreal.LxWarehouseWidget)
assert warehouse.is_visible() and warehouse.get_warehouse_capacity()==20
report['warehouse_slots']=warehouse.get_warehouse_capacity()
await select('交易')
trade=widget(unreal.LxTradeContainerWidget)
assert trade.is_visible() and len(trade.get_trade_item_ui_data_list())>=7,(trade.is_visible(),len(trade.get_trade_item_ui_data_list()))
report['trade_items']=len(trade.get_trade_item_ui_data_list())
await select('宝箱')
chest=widget(unreal.LxTreasureChestWidget)
assert chest.is_visible() and len(chest.get_treasure_chest_item_ui_data_list())==7
report['treasure_items']=len(chest.get_treasure_chest_item_ui_data_list())
await select('功能界面')
craft=widget(unreal.LxEquipmentCraftingWidget)
assert craft.is_visible() and craft.get_manufacturing_component()
report['crafting_class']=craft.get_class().get_path_name()
await select('认识服务台')
await select('认识服务台')
report['quests']=str(player.get_component_by_class(unreal.LxCharacterDataTransactionComponent).get_all_quest_records())
assert 'Completed' in report['quests'],report['quests']
interaction.cancel_interaction()

async def snapshot():
    """读取显示中的真实背包内容，排除空槽和其他容器。"""
    ui=widget(unreal.LxUIManager);ui.set_child_ui_visible(widget(unreal.LxBackpackWidget),True)
    await asyncio.sleep(0.25)
    return sorted((str(g.get_item_display_name()),str(g.get_item_count())) for g in unreal.WidgetLibrary.get_all_widgets_of_class(world,unreal.LxItemGridWidget,False) if g.item_is_vaild() and g.get_slot_type()==unreal.LxItemSlotType.BACKPACK)
before=await snapshot()
instance=unreal.GameplayStatics.get_game_instance(world)
global_system=unreal.get_game_instance_subsystem(instance,unreal.LxGameInstanceSubsystem)
assert global_system.request_save_game()
menu=unreal.get_game_instance_subsystem(instance,unreal.LxMainMenuSubsystem)
assert menu.return_to_menu()
await asyncio.sleep(0.40)
menu.enter_game()
await asyncio.sleep(1.50)
after=await snapshot()
assert before==after,('重载内容不一致',before,after)
report['save_reload_inventory_equal']=True
report['inventory']=after
Path(unreal.Paths.project_saved_dir()+'/MigrationFull/服务与存档检查.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')

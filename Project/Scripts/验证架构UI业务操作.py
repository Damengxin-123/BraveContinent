"""在独立测试档中检查原布局的真实交易、仓库、拆分、打造和职业操作。"""
import unreal,asyncio,json,re
from pathlib import Path
Path(unreal.Paths.project_saved_dir()+"/MigrationReview").mkdir(parents=True,exist_ok=True)
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
controller=unreal.GameplayStatics.get_player_controller(world,0)
player=unreal.GameplayStatics.get_player_character(world,0)
data=player.get_character_data_transfer_component()
interaction=player.get_player_interaction_component()
folder=Path(unreal.Paths.project_saved_dir())/'MigrationReview'
report={}
def widgets(kind):
    """查找当前玩家实例中的原布局控件。"""
    return unreal.WidgetLibrary.get_all_widgets_of_class(world,kind,False)
def grid(name,slot=unreal.LxItemSlotType.BACKPACK):
    """按实际显示和槽类型定位当前格子。"""
    return next(g for g in widgets(unreal.LxItemGridWidget) if g.item_is_vaild() and str(g.get_item_display_name())==name and g.get_slot_type()==slot)
async def tap(key):
    """通过增强输入配置触发一次按键。"""
    unreal.SystemLibrary.execute_console_command(world,'Input.+key '+key,controller);await asyncio.sleep(0.06)
    unreal.SystemLibrary.execute_console_command(world,'Input.-key '+key,controller);await asyncio.sleep(0.20)
async def service(text):
    """用原对话选项打开服务，保留业务距离校验。"""
    interaction.cancel_interaction()
    await tap('F')
    dialogue=widgets(unreal.LxDialogueInteractionWidget)[0]
    names=[str(dialogue.get_dialogue_option_prompt_text(i)) for i in range(dialogue.get_dialogue_option_count())]
    assert any(text in name for name in names),(text,names)
    dialogue.submit_dialogue_option_index(next(i for i,name in enumerate(names) if text in name))
    await asyncio.sleep(0.20)

try:
    player.set_actor_location(unreal.Vector(100,30,100),False,True);await asyncio.sleep(0.30)
    ui=widgets(unreal.LxUIManager)[0];bag=widgets(unreal.LxBackpackWidget)[0]
    ui.set_child_ui_visible(bag,True);await asyncio.sleep(0.20)
    # 在真实商店购买首件装备，核对金币与背包容量变化。
    await service('交易')
    trade=widgets(unreal.LxTradeContainerWidget)[0]
    offer=next(row.get_editor_property('m_p_slot_data') for row in trade.get_trade_item_ui_data_list() if row.get_editor_property('m_p_slot_data').get_item())
    trade.select_trade_slot(offer)
    gold=data.get_backpack_gold_count();used=data.get_backpack_used_slot_count()
    price=int(re.findall(r'\d+',str(trade.get_editor_property('trade_unit_price').get_text()))[0])
    trade.buy_one_selected_trade_item();await asyncio.sleep(0.25)
    assert data.get_backpack_gold_count()==gold-price,(gold,price,data.get_backpack_gold_count())
    assert data.get_backpack_used_slot_count()>=used,(used,data.get_backpack_used_slot_count())
    report['purchase']={'price':price,'gold_after':data.get_backpack_gold_count()}
    # Ctrl快速存取使用同一个窗口路由，不直接改容器。
    await service('仓库');warehouse=widgets(unreal.LxWarehouseWidget)[0]
    before=warehouse.get_warehouse_used_slot_count()
    assert grid('赤铁矿').request_quick_item_action(False)
    await asyncio.sleep(0.30)
    assert warehouse.get_warehouse_used_slot_count()==before+1
    assert grid('赤铁矿',unreal.LxItemSlotType.WAREHOUSE).request_quick_item_action(False)
    await asyncio.sleep(0.30)
    assert warehouse.get_warehouse_used_slot_count()==before
    report['warehouse_round_trip']=True
    interaction.cancel_interaction();ui.set_child_ui_visible(bag,True);await asyncio.sleep(0.20)
    count=int(str(grid('村里最好的生命药剂').get_item_count()));used=data.get_backpack_used_slot_count()
    assert grid('村里最好的生命药剂').request_quick_item_action(True)
    await asyncio.sleep(0.15)
    split=next(w for w in widgets(unreal.LxItemSplitWidget) if w.is_visible())
    split.set_split_count(2);split.confirm_split();await asyncio.sleep(0.25)
    stacks=[int(str(g.get_item_count())) for g in widgets(unreal.LxItemGridWidget) if g.item_is_vaild() and g.get_slot_type()==unreal.LxItemSlotType.BACKPACK and str(g.get_item_display_name())=='村里最好的生命药剂']
    assert sum(stacks)==count and 2 in stacks and data.get_backpack_used_slot_count()==used+1,stacks
    report['split_counts']=stacks
    await service('功能界面');craft=widgets(unreal.LxEquipmentCraftingWidget)[0];manufacturing=craft.get_manufacturing_component()
    sword=grid('村里最好的剑').get_current_item()
    slot=next(s for s in data.get_all_backpack_items() if s.get_item()==sword)
    assert manufacturing.select_equipment(slot)
    quote=manufacturing.get_quote(unreal.LxEquipmentCraftOperation.ENHANCE)
    assert quote.available,str(quote.reason)
    gold=data.get_backpack_gold_count();manufacturing.request_craft(unreal.LxEquipmentCraftOperation.ENHANCE);await asyncio.sleep(0.25)
    result=manufacturing.get_last_result()
    assert result.executed and data.get_backpack_gold_count()==gold-result.gold_spent,str(result)
    report['crafting']=str(result)
    interaction.cancel_interaction();ui.set_child_ui_visible(bag,False)
    await service('学习 法师')
    profession=widgets(unreal.LxProfessionWidget)[0];ui.set_child_ui_visible(profession,True)
    value=unreal.GameplayTag();assert value.import_text('(TagName="职业.战斗.测试法师")')
    profession.select_profession(value);await asyncio.sleep(0.20)
    assert data.get_profession_runtime_data(value).level==1
    report['profession_learning']=True
    assert controller.toggle_pause_menu();await asyncio.sleep(0.15)
    assert widgets(unreal.LxPauseMenuWidget)
    controller.resume_from_pause_menu();await asyncio.sleep(0.15)
    report['pause_resume']=True
    report['passed']=True
finally:
    (folder/'ui_operations.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')

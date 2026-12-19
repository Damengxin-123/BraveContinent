"""通过官方 MCP 在已启动的单人 PIE 中验证六页 UI。

按钮检查广播实际 UButton.OnClicked，验证蓝图控件到原生回调再到业务组件的完整链路。
仅测试准备阶段通过效果接口制造受伤状态；不直接改库存、属性或界面显示文本。
"""
import unreal
import asyncio
import json
from pathlib import Path

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
controller = unreal.GameplayStatics.get_player_controller(world, 0)
character = unreal.GameplayStatics.get_player_character(world, 0)
content = character.get_content()
monster = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.BCMonsterCharacter)[0]
monster.set_editor_property("enable_practice_ai", False)
monster.get_attack().cancel_cast()
potion = unreal.load_asset("/Game/开发测试/早期原型/角色系统/定义/恢复药剂")
sword = unreal.load_asset("/Game/开发测试/早期原型/角色系统/定义/练习剑")
rally = unreal.load_asset("/Game/开发测试/早期原型/角色系统/定义/振奋")
spark = unreal.load_asset("/Game/开发测试/早期原型/角色系统/定义/火花")
profession = unreal.load_asset("/Game/开发测试/早期原型/角色系统/定义/冒险者")
report = {}
controller.set_data_panel_open(True)
await asyncio.sleep(0.20)
panels = unreal.WidgetLibrary.get_all_widgets_of_class(world, unreal.BCCharacterPanelWidget, False)
assert len(panels) == 1
panel = panels[0]


def button(owner, name):
    """在实际运行控件实例中查找按钮，不访问模板按钮。"""
    cls = unreal.BCCharacterPanelWidget if isinstance(owner, unreal.BCCharacterPanelWidget) else unreal.BCCharacterDataRowWidget
    found = [obj for obj in unreal.ObjectIterator(unreal.Button) if obj.get_name() == name and obj.get_typed_outer(cls) == owner]
    assert len(found) == 1, "运行按钮不存在或重复：" + name
    return found[0]


def rows():
    """读取当前 UI 的纯展示行副本。"""
    return list(panel.get_editor_property("current_rows"))


def row_widget(data):
    """用稳定行身份匹配当前挂载的控件。"""
    candidates = unreal.WidgetLibrary.get_all_widgets_of_class(world, unreal.BCCharacterDataRowWidget, False)
    found = [obj for obj in candidates if obj.get_parent() and obj.get_editor_property("row_data").key == data.key]
    assert len(found) == 1, "数据行控件不存在或重复"
    return found[0]


async def click(control):
    """触发真实按钮已绑定的委托，并等待 UI 统一刷新。"""
    assert control.get_is_enabled() and control.on_clicked.is_bound(), "按钮不可用或未绑定"
    control.on_clicked.broadcast()
    await asyncio.sleep(0.20)


async def page(name):
    """通过页签按钮切换页面。"""
    await click(button(panel, name))


async def screenshot(name):
    """记录实际运行面板画面供视觉核对。"""
    path = (Path(unreal.Paths.project_saved_dir()) / "FrameworkTools" / name).resolve()
    unreal.SystemLibrary.execute_console_command(world, 'Shot showui filename="' + str(path).replace('\\', '/') + '"', controller)
    await asyncio.sleep(0.15)


def potion_count():
    """统计真实库存中的药剂数量。"""
    return sum(stack.count for stack in content.get_items() if stack.definition == potion)


try:
    assert len(rows()) == 2
    # 使用操作必须同时更新资源和库存；制造受伤状态也经过统一效果入口。
    hurt = unreal.BCGameplayEntry(type=unreal.BCEntryType.RESOURCE, resource=unreal.BCResource.HEALTH, magnitude=-40.00)
    source = unreal.BCCharacterEffectComponent.make_source(unreal.BCSourceKind.OTHER, "界面联调", character)
    assert character.get_effects().apply_entry(hurt, source, unreal.BCApplyPolicy.INSTANT).success
    await asyncio.sleep(0.15)
    potion_row = next(data for data in rows() if data.item == potion)
    initial_count = potion_count()
    await click(button(row_widget(potion_row), "PrimaryButton"))
    report["used_item"] = {"health": content.get_resource(unreal.BCResource.HEALTH), "count": potion_count()}
    assert report["used_item"]["health"] == 85.00 and potion_count() == initial_count - 1
    assert panel.get_editor_property("last_result").success
    await screenshot("面板_背包.png")

    sword_row = next(data for data in rows() if data.item == sword)
    base_attack = content.get_attribute(unreal.BCAttribute.ATTACK_POWER)
    await click(button(row_widget(sword_row), "PrimaryButton"))
    assert content.get_attribute(unreal.BCAttribute.ATTACK_POWER) == base_attack + 12.00
    await page("EquipmentTab")
    equipped_row = next(data for data in rows() if data.item == sword)
    assert len(rows()) == 3 and equipped_row.primary_action == unreal.BCPanelAction.UNEQUIP
    await screenshot("面板_装备.png")
    await page("AttributesTab")
    attribute_rows = rows()
    attack_row = next(data for data in attribute_rows if str(data.key) == "Attribute.4")
    assert "23.00" in str(attack_row.details) and "练习剑" in str(attack_row.details)
    assert any("85.00" in str(data.details) for data in attribute_rows)
    report["attribute_rows"] = len(attribute_rows)
    await screenshot("面板_属性.png")
    await page("EquipmentTab")
    await click(button(row_widget(next(data for data in rows() if data.item == sword)), "PrimaryButton"))
    assert content.get_attribute(unreal.BCAttribute.ATTACK_POWER) == base_attack
    await page("SkillsTab")
    assert len(rows()) == 3, "卸装后 UI 仍保留装备授予技能"
    report["equipment_changed_skills"] = True

    rally_row = next(data for data in rows() if data.skill == rally)
    rally_widget = row_widget(rally_row)
    rally_widget_path = rally_widget.get_path_name()
    mana_before = content.get_resource(unreal.BCResource.MANA)
    await click(button(rally_widget, "PrimaryButton"))
    await asyncio.sleep(0.25)
    assert len(content.get_buffs()) == 1
    assert content.get_resource(unreal.BCResource.MANA) < mana_before - 7.00
    rally_row = next(data for data in rows() if data.skill == rally)
    assert not rally_row.primary_enabled and "冷却" in str(rally_row.primary_label)
    assert row_widget(rally_row).get_path_name() == rally_widget_path, "冷却刷新不应重建整行"
    await screenshot("面板_技能.png")
    await page("BuffsTab")
    assert len(rows()) == 1 and "迅捷" in str(rows()[0].title)
    buff_text = str(rows()[0].details)
    buff_widget_path = row_widget(rows()[0]).get_path_name()
    await asyncio.sleep(0.30)
    assert str(rows()[0].details) != buff_text and row_widget(rows()[0]).get_path_name() == buff_widget_path
    report["buff_countdown_reuses_row"] = True
    await screenshot("面板_Buff.png")
    await asyncio.sleep(5.10)
    assert not content.get_buffs() and not rows(), "增益到期没有更新 UI"

    # 关闭窗口领取真实交互奖励，再打开职业页核对等级和经验。
    await click(button(panel, "CloseButton"))
    assert not controller.is_data_panel_open()
    assert character.get_interaction().interact_nearest().success
    controller.set_data_panel_open(True)
    await asyncio.sleep(0.15)
    await page("ProfessionsTab")
    assert content.get_profession_level(profession) == 2
    assert len(rows()) == 1 and "有效等级 2" in str(rows()[0].details) and "100.00" in str(rows()[0].details)
    report["profession_detail"] = str(rows()[0].details)
    await screenshot("面板_职业.png")

    # 在窗口中释放对敌技能，然后立即关闭，准备阶段仍应继续到真正命中。
    controller.set_data_panel_open(False)
    character.set_actor_location(unreal.Vector(1000.00, 0.00, 100.00), False, True)
    controller.set_data_panel_open(True)
    await page("SkillsTab")
    spark_row = next(data for data in rows() if data.skill == spark)
    assert spark_row.primary_enabled
    health_before = monster.get_content().get_resource(unreal.BCResource.HEALTH)
    button(row_widget(spark_row), "PrimaryButton").on_clicked.broadcast()
    button(panel, "CloseButton").on_clicked.broadcast()
    await asyncio.sleep(0.60)
    report["damage_after_closing_panel"] = health_before - monster.get_content().get_resource(unreal.BCResource.HEALTH)
    assert report["damage_after_closing_panel"] > 0.00

    # 面板打开时的场景攻击键不能穿透，随后复核换角色的旧请求保护。
    controller.set_data_panel_open(True)
    await asyncio.sleep(0.15)
    target_health = monster.get_content().get_resource(unreal.BCResource.HEALTH)
    unreal.SystemLibrary.execute_console_command(world, "Input.+key LeftMouseButton", controller)
    await asyncio.sleep(0.08)
    unreal.SystemLibrary.execute_console_command(world, "Input.-key LeftMouseButton", controller)
    await asyncio.sleep(0.35)
    assert monster.get_content().get_resource(unreal.BCResource.HEALTH) == target_health
    await page("BackpackTab")
    old_row = next(data for data in rows() if data.item == potion)
    before_swap = potion_count()
    controller.possess(monster)
    await asyncio.sleep(0.20)
    rejected = panel.execute_row_action(old_row.key, old_row.primary_action, old_row.binding_version)
    assert not rejected.success and potion_count() == before_swap
    assert not rows(), "换角色后背包没有切换到新角色"
    controller.possess(character)
    await asyncio.sleep(0.20)
    assert len(unreal.WidgetLibrary.get_all_widgets_of_class(world, unreal.BCCharacterPanelWidget, False)) == 1
    current_row = next(data for data in rows() if data.item == potion)
    await click(button(row_widget(current_row), "PrimaryButton"))
    assert potion_count() == before_swap - 1, "重新绑定出现重复操作"
    report["stale_binding_rejected"] = True
    for _ in range(2):
        await click(button(panel, "CloseButton"))
        controller.set_data_panel_open(True)
        await asyncio.sleep(0.12)
    assert len(unreal.WidgetLibrary.get_all_widgets_of_class(world, unreal.BCCharacterPanelWidget, False)) == 1
    report["passed"] = True
finally:
    unreal.SystemLibrary.execute_console_command(world, "Input.-key LeftMouseButton", controller)
    if unreal.GameplayStatics.get_player_character(world, 0) != character:
        controller.possess(character)
    controller.release_held_input()
    (Path(unreal.Paths.project_saved_dir()) / "Logs" / "角色面板验证.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")

report

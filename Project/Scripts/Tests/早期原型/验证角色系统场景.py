"""在示例关卡的单人 PIE 中，通过真实增强输入验证五组件的可玩闭环。"""
import unreal
import asyncio
import json
from pathlib import Path

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
controller = unreal.GameplayStatics.get_player_controller(world, 0)
character = unreal.GameplayStatics.get_player_character(world, 0)
content = character.get_content()
monsters = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.BCMonsterCharacter)
assert len(monsters) == 1, "缺少唯一示例怪物"
monster = monsters[0]
profession = unreal.load_asset("/Game/开发测试/早期原型/角色系统/定义/冒险者")
potion = unreal.load_asset("/Game/开发测试/早期原型/角色系统/定义/恢复药剂")
report = {}


def key(name, pressed):
    """经引擎增强输入命令注入按键，不直接调用装备或伤害内部实现。"""
    unreal.SystemLibrary.execute_console_command(world, "Input." + ("+key " if pressed else "-key ") + name, controller)


async def tap(name):
    """发出按下和松开，并等待一次运行状态提交。"""
    key(name, True)
    await asyncio.sleep(0.08)
    key(name, False)
    await asyncio.sleep(0.12)


def potion_count():
    """读取所有来源的真实药剂数量。"""
    return sum(stack.count for stack in content.get_items() if stack.definition == potion)


try:
    report["initial_attack"] = content.get_attribute(unreal.BCAttribute.ATTACK_POWER)
    report["initial_skills"] = len(content.get_skills())
    assert report["initial_skills"] == 3
    assert potion_count() == 3
    assert character.get_interaction().get_options(), "出生点没有收到补给箱的真实重叠候选"
    await tap("E")
    report["profession_after_interaction"] = content.get_profession_level(profession)
    report["potions_after_interaction"] = potion_count()
    assert report["profession_after_interaction"] == 2 and potion_count() == 5
    await tap("E")
    assert potion_count() == 5, "补给箱重复发放"

    base_attack = content.get_attribute(unreal.BCAttribute.ATTACK_POWER)
    await tap("F")
    report["equipped_attack"] = content.get_attribute(unreal.BCAttribute.ATTACK_POWER)
    assert report["equipped_attack"] == base_attack + 12.00 and len(content.get_skills()) == 4
    await tap("F")
    assert content.get_attribute(unreal.BCAttribute.ATTACK_POWER) == base_attack and len(content.get_skills()) == 3
    await tap("F")

    await tap("Two")
    await asyncio.sleep(0.35)
    report["buff_attack"] = content.get_attribute(unreal.BCAttribute.ATTACK_POWER)
    assert len(content.get_buffs()) == 1 and report["buff_attack"] == base_attack + 16.00
    assert content.get_attribute(unreal.BCAttribute.MOVE_SPEED_MULTIPLIER) == 1.25

    # 将角色放到练习怪附近，观察真实 AI 请求和统一伤害链。
    character.set_actor_location(unreal.Vector(950.00, 0.00, 100.00), False, True)
    health_before = content.get_resource(unreal.BCResource.HEALTH)
    await asyncio.sleep(1.80)
    report["health_after_monster_attack"] = content.get_resource(unreal.BCResource.HEALTH)
    assert report["health_after_monster_attack"] < health_before, "怪物未通过共同攻击组件造成伤害"
    monster.set_editor_property("enable_practice_ai", False)
    monster.get_attack().cancel_cast()
    monster_health = monster.get_content().get_resource(unreal.BCResource.HEALTH)
    await tap("LeftMouseButton")
    await asyncio.sleep(0.35)
    report["monster_health_after_player_attack"] = monster.get_content().get_resource(unreal.BCResource.HEALTH)
    assert report["monster_health_after_player_attack"] < monster_health, "普通攻击没有造成真实伤害"
    before_use = potion_count()
    await tap("Q")
    report["health_after_potion"] = content.get_resource(unreal.BCResource.HEALTH)
    assert potion_count() == before_use - 1 and report["health_after_potion"] > report["health_after_monster_attack"]

    for _ in range(24):
        if not content.get_buffs(): break
        await asyncio.sleep(0.25)
    assert not content.get_buffs(), "Buff 没有到期回收"
    assert content.get_attribute(unreal.BCAttribute.ATTACK_POWER) == report["equipped_attack"], "Buff 到期误删装备或职业来源"
    assert content.get_attribute(unreal.BCAttribute.MOVE_SPEED_MULTIPLIER) == 1.00
    report["attack_after_buff_expired"] = content.get_attribute(unreal.BCAttribute.ATTACK_POWER)
    await tap("Tab")
    assert controller.is_data_panel_open()
    await asyncio.sleep(0.20)
    widgets = unreal.WidgetLibrary.get_all_widgets_of_class(world, unreal.BCStatusWidget, False)
    assert len(widgets) == 1
    snapshot = widgets[0].get_editor_property("current_snapshot")
    report["ui_summary"] = str(snapshot.content_text)
    assert "练习剑" in report["ui_summary"] and "冒险者" in report["ui_summary"]
    screenshot = Path(unreal.Paths.project_saved_dir()) / "FrameworkTools" / "角色系统联调.png"
    unreal.SystemLibrary.execute_console_command(world, 'Shot showui filename="' + str(screenshot.resolve()).replace('\\', '/') + '"', controller)
    await asyncio.sleep(0.30)
    report["passed"] = True
finally:
    for name in ("E", "F", "Q", "Two", "LeftMouseButton", "Tab"):
        key(name, False)
    controller.release_held_input()
    (Path(unreal.Paths.project_saved_dir()) / "Logs" / "角色系统场景验证.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")

report

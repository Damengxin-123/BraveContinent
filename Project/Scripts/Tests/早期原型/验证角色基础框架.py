"""通过官方 MCP execute_python 在已启动的单人 PIE 中进行一次最小集成验证。

使用 Enhanced Input 自带 Input.+key / Input.-key 命令，覆盖真实按键映射、
角色运动和 UI 快照；不直接伪造角色速度或修改界面数值。完成或失败均释放按键。
"""
import unreal
import asyncio
import json
from pathlib import Path

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
controller = unreal.GameplayStatics.get_player_controller(world, 0)
character = unreal.GameplayStatics.get_player_character(world, 0)
widgets = unreal.WidgetLibrary.get_all_widgets_of_class(world, unreal.BCStatusWidget, False)
assert character and isinstance(character, unreal.BCCharacter), "玩家没有占有基础角色"
assert len(widgets) == 1, "本地玩家应只有一份数据界面"
widget = widgets[0]
report = {}


def key(name, pressed):
    """通过引擎增强输入测试命令模拟按键。"""
    unreal.SystemLibrary.execute_console_command(world, "Input." + ("+key " if pressed else "-key ") + name, controller)


def sample():
    """把真实业务快照转换为可持久化的检查记录。"""
    data = character.get_snapshot()
    return {"speed": round(data.speed_meters_per_second, 2), "stamina": round(data.stamina, 2),
        "position": [round(data.position_meters.x, 2), round(data.position_meters.y, 2), round(data.position_meters.z, 2)],
        "state": str(data.motion), "exhausted": data.exhausted}


try:
    if controller.is_data_panel_open(): controller.toggle_data_panel()
    controller.release_held_input()
    character.return_to_start()
    await asyncio.sleep(0.40)
    report["initial"] = sample()
    assert report["initial"]["stamina"] == 100.00

    key("W", True)
    await asyncio.sleep(1.00)
    report["run"] = sample()
    assert 3.70 <= report["run"]["speed"] <= 4.10, "W 没有达到默认跑速"
    assert report["run"]["position"][0] > report["initial"]["position"][0] + 2.00, "没有真实位移"

    key("D", True)
    await asyncio.sleep(0.30)
    report["diagonal"] = sample()
    assert report["diagonal"]["speed"] <= 4.10, "斜向移动出现额外加速"
    key("D", False)

    key("LeftShift", True)
    await asyncio.sleep(0.80)
    report["sprint"] = sample()
    assert report["sprint"]["speed"] >= 6.70, "冲刺未生效"
    assert report["sprint"]["stamina"] < report["run"]["stamina"] - 5.00, "冲刺没有消耗体力"
    key("LeftShift", False)
    key("W", False)
    await asyncio.sleep(0.30)

    key("SpaceBar", True)
    await asyncio.sleep(0.25)
    report["jump"] = sample()
    assert "FALLING" in report["jump"]["state"], "跳跃未进入腾空状态"
    assert report["jump"]["position"][2] > report["initial"]["position"][2] + 0.40
    key("SpaceBar", False)
    await asyncio.sleep(1.30)
    report["landed"] = sample()
    assert "FALLING" not in report["landed"]["state"], "未落回碰撞地面"

    key("C", True)
    await asyncio.sleep(0.05)
    key("C", False)
    key("W", True)
    await asyncio.sleep(0.60)
    report["walk"] = sample()
    assert 1.80 <= report["walk"]["speed"] <= 2.10, "步行切换未生效"
    key("LeftShift", True)
    await asyncio.sleep(0.20)
    controller.toggle_data_panel()
    await asyncio.sleep(0.30)
    report["panel_open"] = sample()
    assert controller.is_data_panel_open() and report["panel_open"]["speed"] < 0.05, "面板没有阻断移动"
    key("LeftShift", False)
    key("W", False)
    controller.toggle_data_panel()
    await asyncio.sleep(0.30)
    report["panel_closed"] = sample()
    assert report["panel_closed"]["speed"] < 0.05, "关闭面板后出现残留移动"

    # 重复绑定必须立即显示，且仍只有一份常驻界面。
    widget.bind_character(None)
    assert widget.get_editor_property("current_snapshot").max_health == 0.00
    widget.bind_character(character)
    widget.bind_character(character)
    await asyncio.sleep(0.20)
    displayed = widget.get_editor_property("current_snapshot")
    actual = character.get_snapshot()
    assert abs(displayed.stamina - actual.stamina) <= 2.00, "UI 没有读取最新业务快照"
    assert len(unreal.WidgetLibrary.get_all_widgets_of_class(world, unreal.BCStatusWidget, False)) == 1
    report["ui_resources"] = {"health": displayed.health, "mana": displayed.mana, "stamina": round(displayed.stamina, 2)}
    assert displayed.health == actual.health and displayed.mana == actual.mana, "UI 资源数据不一致"
    report["animation"] = character.get_component_by_class(unreal.SkeletalMeshComponent).get_anim_instance().get_path_name()
    assert "ABP_Unarmed" in report["animation"], "运动动画没有加载"
    character.return_to_start()
    await asyncio.sleep(0.30)
    report["reset"] = sample()
    assert report["reset"]["stamina"] == 100.00
    report["passed"] = True
finally:
    for name in ("W", "D", "LeftShift", "SpaceBar", "C", "Tab"):
        key(name, False)
    controller.release_held_input()
    if controller.is_data_panel_open(): controller.toggle_data_panel()
    (Path(unreal.Paths.project_saved_dir()) / "Logs" / "角色框架验证.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")

report

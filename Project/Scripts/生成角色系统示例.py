"""通过 UE 官方 MCP execute_python 执行，建立五组件联调内容。

已有同名示例定义保留其参数；只为基础角色补充缺失的示例初始内容。
只在基础试炼场中创建不存在的标记对象，不删除或重建已有场景。
"""
import unreal

ROOT = "/Game/开发测试/早期原型/角色系统"
assets = unreal.AssetToolsHelpers.get_asset_tools()


def definition(name, cls, **properties):
    """创建共享定义，并保留已经存在的资产参数。"""
    path = ROOT + "/定义/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", cls)
    obj = assets.create_asset(name, ROOT + "/定义", cls, factory)
    for key, value in properties.items():
        obj.set_editor_property(key, value)
    assert unreal.EditorAssetLibrary.save_loaded_asset(obj)
    return obj


def entry(kind, **properties):
    """构造通过统一效果入口提交的词条。"""
    value = unreal.BCGameplayEntry()
    value.set_editor_property("type", kind)
    for key, item in properties.items():
        value.set_editor_property(key, item)
    return value


primary = definition("普攻", unreal.BCSkillDefinition, id="Skill.Strike", display_name="普攻",
    cast_seconds=0.20, cooldown_seconds=0.60, range_meters=2.50, attack_multiplier=1.00)
heavy = definition("重斩", unreal.BCSkillDefinition, id="Skill.Heavy", display_name="重斩",
    cast_seconds=0.50, cooldown_seconds=1.50, range_meters=3.00, attack_multiplier=1.80, stamina_cost=12.00)
fire = definition("火花", unreal.BCSkillDefinition, id="Skill.Spark", display_name="火花",
    cast_seconds=0.35, cooldown_seconds=1.00, range_meters=10.00, attack_multiplier=0.50, base_damage=18.00, mana_cost=8.00)
buff = definition("迅捷", unreal.BCBuffDefinition, id="Buff.Haste", display_name="迅捷", duration_seconds=5.00, period_seconds=1.00,
    entries=[entry(unreal.BCEntryType.ATTRIBUTE, attribute=unreal.BCAttribute.MOVE_SPEED_MULTIPLIER, magnitude=0.25),
             entry(unreal.BCEntryType.ATTRIBUTE, attribute=unreal.BCAttribute.ATTACK_POWER, magnitude=4.00)],
    periodic_entries=[entry(unreal.BCEntryType.RESOURCE, resource=unreal.BCResource.MANA, magnitude=1.00)])
self_skill = definition("振奋", unreal.BCSkillDefinition, id="Skill.Rally", display_name="振奋", self_target=True,
    cast_seconds=0.25, cooldown_seconds=8.00, mana_cost=10.00, attack_multiplier=0.00,
    hit_entries=[entry(unreal.BCEntryType.BUFF, buff=buff)])
claw = definition("抓击", unreal.BCSkillDefinition, id="Skill.Claw", display_name="抓击",
    cast_seconds=0.45, cooldown_seconds=1.20, range_meters=2.20, attack_multiplier=1.00)
sword = definition("练习剑", unreal.BCItemDefinition, id="Item.TrainingSword", display_name="练习剑", max_stack=1,
    equipment_slot=unreal.BCEquipmentSlot.MAIN_HAND,
    equipped_entries=[entry(unreal.BCEntryType.ATTRIBUTE, attribute=unreal.BCAttribute.ATTACK_POWER, magnitude=12.00),
                      entry(unreal.BCEntryType.SKILL, skill=heavy)])
potion = definition("恢复药剂", unreal.BCItemDefinition, id="Item.RecoveryPotion", display_name="恢复药剂", max_stack=20,
    use_entries=[entry(unreal.BCEntryType.RESOURCE, resource=unreal.BCResource.HEALTH, magnitude=25.00),
                 entry(unreal.BCEntryType.RESOURCE, resource=unreal.BCResource.MANA, magnitude=10.00)])
profession = definition("冒险者", unreal.BCProfessionDefinition, id="Profession.Adventurer", display_name="冒险者",
    experience_per_level=100.00, max_level=10,
    level_entries=[entry(unreal.BCEntryType.ATTRIBUTE, attribute=unreal.BCAttribute.ATTACK_POWER, magnitude=1.00)])

player = unreal.load_asset("/Game/开发测试/早期原型/基础框架/配置/默认角色")
assert player, "先生成基础框架资产"
initial = list(player.get_editor_property("initial_entries"))
for new_entry in [entry(unreal.BCEntryType.SKILL, skill=primary), entry(unreal.BCEntryType.SKILL, skill=fire),
                  entry(unreal.BCEntryType.SKILL, skill=self_skill), entry(unreal.BCEntryType.ITEM, item=sword, count=1),
                  entry(unreal.BCEntryType.ITEM, item=potion, count=3), entry(unreal.BCEntryType.PROFESSION, profession=profession)]:
    if not any(existing.type == new_entry.type and existing.skill == new_entry.skill
               and existing.item == new_entry.item and existing.profession == new_entry.profession for existing in initial):
        initial.append(new_entry)
player.set_editor_property("initial_entries", initial)
defaults = list(player.get_editor_property("default_entries"))
if not any(value.type == unreal.BCEntryType.ATTRIBUTE and value.attribute == unreal.BCAttribute.ARMOR for value in defaults):
    defaults.append(entry(unreal.BCEntryType.ATTRIBUTE, attribute=unreal.BCAttribute.ARMOR, magnitude=2.00))
player.set_editor_property("default_entries", defaults)
assert unreal.EditorAssetLibrary.save_loaded_asset(player)

monster_path = ROOT + "/配置/练习怪"
if not unreal.EditorAssetLibrary.does_asset_exist(monster_path):
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.BCCharacterDefinition)
    monster = assets.create_asset("练习怪", ROOT + "/配置", unreal.BCCharacterDefinition, factory)
    monster.set_editor_property("character_name", "练习怪")
    monster.set_editor_property("max_health", 160.00)
    monster.set_editor_property("attack_power", 8.00)
    monster.set_editor_property("armor", 4.00)
    monster.set_editor_property("run_speed", 2.50)
    monster.set_editor_property("character_mesh", player.get_editor_property("character_mesh"))
    monster.set_editor_property("animation_class", player.get_editor_property("animation_class"))
    monster.set_editor_property("initial_entries", [entry(unreal.BCEntryType.SKILL, skill=claw)])
    assert unreal.EditorAssetLibrary.save_loaded_asset(monster)

current_level = await call_tool("EditorToolset.LevelToolset.GetCurrentLevel")
assert current_level == "/Game/开发测试/早期原型/基础框架/关卡/基础试炼场", "请先打开基础试炼场，避免编辑其他关卡"
actor_system = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
actors = actor_system.get_all_level_actors()
tags = {str(tag) for actor in actors for tag in actor.get_editor_property("tags")}
if "BC.Sample.Monster" not in tags:
    monster_actor = actor_system.spawn_actor_from_class(unreal.BCMonsterCharacter, unreal.Vector(1200.00, 0.00, 120.00))
    monster_actor.set_actor_label("练习怪")
    monster_actor.set_editor_property("tags", ["BC.Sample.Monster"])
if "BC.Sample.Supply" not in tags:
    provider = actor_system.spawn_actor_from_class(unreal.BCInteractionActor, unreal.Vector(-1000.00, 200.00, 50.00))
    provider.set_actor_label("补给箱")
    provider.set_editor_property("tags", ["BC.Sample.Supply"])
    provider.set_editor_property("prompt", "领取补给与职业经验")
    provider.set_editor_property("reward_entries", [entry(unreal.BCEntryType.ITEM, item=potion, count=2),
        entry(unreal.BCEntryType.EXPERIENCE, profession=profession, magnitude=100.00)])
    mesh = provider.get_component_by_class(unreal.StaticMeshComponent)
    mesh.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
    mesh.set_material(0, unreal.load_asset("/Game/开发测试/早期原型/基础框架/材质/起点金"))
assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()

# 继续使用原有蓝图布局，只扩展数据面板空间；业务逻辑仍全部在 C++。
widget = unreal.load_asset("/Game/开发测试/早期原型/基础框架/界面/角色数据")
tree = await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.GetWidgets", widgetBlueprint=widget)
for info in tree["widgets"]:
    name = str(info["widgetName"])
    if not info["slot"]:
        continue
    slot = unreal.load_object(None, info["slot"]["refPath"])
    child = unreal.load_object(None, info["widget"]["refPath"])
    if name == "状态底板": slot.set_size(unreal.Vector2D(420.00, 380.00))
    if name == "HelpText": slot.set_size(unreal.Vector2D(390.00, 100.00))
    if name == "MotionText": slot.set_size(unreal.Vector2D(390.00, 56.00))
    if name == "DetailBackground":
        slot.set_position(unreal.Vector2D(24.00, 418.00))
        slot.set_size(unreal.Vector2D(420.00, 565.00))
    if name == "DetailText":
        slot.set_position(unreal.Vector2D(42.00, 432.00))
        slot.set_size(unreal.Vector2D(390.00, 540.00))
        font = child.get_editor_property("font")
        font.set_editor_property("size", 16.00)
        child.set_font(font)
assert await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.CompileWidgetBlueprint", widgetBlueprint=widget)
assert unreal.EditorAssetLibrary.save_loaded_asset(widget)
{"result": "角色系统示例已保存", "definitions": ROOT + "/定义", "map": current_level}

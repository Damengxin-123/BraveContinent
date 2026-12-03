"""通过 UE 官方 MCP 的 execute_python 执行；依赖已编译的 BraveContinent 模块。

只新建缺失资产，保留已有场景和布局。角色资源来自 UE 5.9 的 CharactersHigh 模板包，
放在 /Game/Characters 下以保留原始引用。空间参数均为米，进入引擎时才转换厘米。
架构依据：文档 MCP 当前项目的架构 00/01/02/03/09 与接口附录 02/09；
源码依据：LxPlayerMoveInputModule、LxCharacterBehaviorControlComponent、
LxCharacterStatusWidget 的输入释放、相机相对运动及先解绑再刷新协议。
"""
import unreal
import asyncio

# 新生成资产集中放在中文用途目录，外部模板保留原始路径。
ROOT = "/Game/开发测试/早期原型/基础框架"
assets = unreal.AssetToolsHelpers.get_asset_tools()


def resolve(reference):
    """将官方工具返回的软引用解析为编辑器对象。"""
    return unreal.load_object(None, reference["refPath"])


def make_material(name, color):
    """创建共享纯色材质；场景实例仅复用材质和现有网格。"""
    path = ROOT + "/材质/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    material = assets.create_asset(name, ROOT + "/材质", unreal.Material, unreal.MaterialFactoryNew())
    expression = unreal.MaterialEditingLibrary.create_material_expression(material, unreal.MaterialExpressionConstant3Vector)
    expression.set_editor_property("constant", unreal.LinearColor(*color, 1.00))
    unreal.MaterialEditingLibrary.connect_material_property(expression, "", unreal.MaterialProperty.MP_BASE_COLOR)
    unreal.MaterialEditingLibrary.recompile_material(material)
    assert unreal.EditorAssetLibrary.save_loaded_asset(material)
    return material


# 静态配置资产不保存玩家的当前资源。
definition_path = ROOT + "/配置/默认角色"
if not unreal.EditorAssetLibrary.does_asset_exist(definition_path):
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.BCCharacterDefinition)
    definition = assets.create_asset("默认角色", ROOT + "/配置", unreal.BCCharacterDefinition, factory)
    definition.set_editor_property("character_mesh", unreal.load_asset("/Game/外部资产/模型/骨骼网格体/SKM_Manny_Simple"))
    definition.set_editor_property("animation_class", unreal.load_class(None, "/Game/外部资产/动画/动画蓝图/ABP_Unarmed.ABP_Unarmed_C"))
    assert unreal.EditorAssetLibrary.save_loaded_asset(definition)

# 界面布局为可编辑 Widget 蓝图，不在原生类里硬编码控件树。
widget_path = ROOT + "/界面/角色数据"
if not unreal.EditorAssetLibrary.does_asset_exist(widget_path):
    result = await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.CreateWidgetBlueprint",
        folderPath=ROOT + "/界面", assetName="角色数据", parentClass=unreal.BCStatusWidget)
    blueprint = resolve(result)
    root_info = await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.CreateAndAddWidget",
        widgetBlueprint=blueprint, widgetClass=unreal.CanvasPanel, widgetDisplayName="数据画布")
    canvas = resolve(root_info["widget"])

    async def add_widget(widget_class, name, position, size):
        """添加蓝图控件并设置固定左上角布局。"""
        info = await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.CreateAndAddWidget",
            widgetBlueprint=blueprint, widgetClass=widget_class, widgetDisplayName=name, parentWidget=canvas)
        widget = resolve(info["widget"])
        slot = resolve(info["slot"])
        slot.set_position(unreal.Vector2D(*position))
        slot.set_size(unreal.Vector2D(*size))
        return widget

    background = await add_widget(unreal.Border, "状态底板", (24.00, 24.00), (360.00, 334.00))
    background.set_brush_color(unreal.LinearColor(0.025, 0.045, 0.065, 0.88))
    detail_background = await add_widget(unreal.Border, "DetailBackground", (24.00, 370.00), (360.00, 235.00))
    detail_background.set_brush_color(unreal.LinearColor(0.025, 0.045, 0.065, 0.92))
    for name, text, position, size, font_size in [
        ("NameText", "冒险者", (42.00, 38.00), (310.00, 34.00), 24),
        ("ResourceText", "生命  100.00 / 100.00\n法力  80.00 / 80.00\n体力  100.00 / 100.00", (42.00, 84.00), (310.00, 94.00), 17),
        ("MotionText", "站立  ·  0.00 米/秒", (42.00, 220.00), (315.00, 56.00), 17),
        ("HelpText", "WASD 移动 · Shift 冲刺 · 空格跳跃", (42.00, 278.00), (330.00, 80.00), 14),
        ("DetailText", "角色数据", (42.00, 384.00), (340.00, 225.00), 18),
    ]:
        widget = await add_widget(unreal.TextBlock, name, position, size)
        font = widget.get_editor_property("font")
        font.set_editor_property("size", float(font_size))
        widget.set_font(font)
        widget.set_text(text)
        widget.set_color_and_opacity(unreal.SlateColor(specified_color=unreal.LinearColor(0.90, 0.96, 1.00, 1.00)))
    for index, (name, color) in enumerate([
        ("HealthBar", (0.25, 0.80, 0.48)), ("ManaBar", (0.22, 0.55, 0.95)), ("StaminaBar", (0.95, 0.70, 0.25))]):
        bar = await add_widget(unreal.ProgressBar, name, (42.00, 178.00 + index * 12.00), (310.00, 7.00))
        bar.set_fill_color_and_opacity(unreal.LinearColor(*color, 1.00))
    assert await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.CompileWidgetBlueprint", widgetBlueprint=blueprint)
    assert unreal.EditorAssetLibrary.save_loaded_asset(blueprint)

# 独立测试关卡：沿中央直道运动，左右分别检查坡道和台阶。
level_path = ROOT + "/关卡/基础试炼场"
if not unreal.EditorAssetLibrary.does_asset_exist(level_path):
    await call_tool("EditorToolset.LevelToolset.CreateLevel", levelPath=level_path, bWorldPartition=False)
    actor_system = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    cube = unreal.load_asset("/Engine/BasicShapes/Cube")
    stone = make_material("浅灰石", (0.48, 0.53, 0.56))
    blue = make_material("海蓝", (0.05, 0.32, 0.53))
    light_stone = make_material("白石", (0.74, 0.76, 0.70))
    gold = make_material("起点金", (0.76, 0.47, 0.13))

    def block(name, position, dimensions, material, pitch=0.00):
        """使用共享一米立方体设置米制尺度，保存静态碰撞供真实移动验证。"""
        actor = actor_system.spawn_actor_from_class(unreal.StaticMeshActor,
            unreal.Vector(*(v * 100.00 for v in position)), unreal.Rotator(pitch, 0.00, 0.00))
        actor.set_actor_label(name)
        actor.set_actor_scale3d(unreal.Vector(*dimensions))
        component = actor.get_editor_property("static_mesh_component")
        component.set_static_mesh(cube)
        component.set_material(0, material)
        return actor

    block("试炼石台", (0.00, 0.00, -0.25), (40.00, 30.00, 0.50), stone)
    for index in range(-3, 4):
        block("纵向刻度" + str(index + 4), (index * 5.00, 0.00, 0.01), (0.04, 30.00, 0.02), light_stone)
    for index in range(-2, 3):
        block("横向刻度" + str(index + 3), (0.00, index * 5.00, 0.01), (40.00, 0.04, 0.02), light_stone)
    block("起点标记", (-12.00, 0.00, 0.025), (2.00, 3.00, 0.03), gold)
    block("跑道左线", (0.00, -2.00, 0.025), (35.00, 0.12, 0.03), blue)
    block("跑道右线", (0.00, 2.00, 0.025), (35.00, 0.12, 0.03), blue)
    block("缓坡", (3.00, -7.00, 0.70), (6.00, 4.00, 0.30), light_stone, 12.00)
    for index in range(4):
        height = (index + 1) * 0.25
        block("台阶" + str(index + 1), (index * 1.00, 7.00, height / 2.00), (1.00, 4.00, height), light_stone)
    block("跳跃台", (8.00, 7.00, 0.60), (3.00, 4.00, 1.20), blue)
    for index, y in enumerate((-14.70, 14.70)):
        block("侧边围栏" + str(index + 1), (0.00, y, 0.50), (40.00, 0.30, 1.00), light_stone)
    for index, x in enumerate((-19.70, 19.70)):
        block("端部围栏" + str(index + 1), (x, 0.00, 0.50), (0.30, 30.00, 1.00), light_stone)
    start = actor_system.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-1200.00, 0.00, 120.00))
    start.set_actor_label("玩家出生点")
    sun = actor_system.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0.00, 0.00, 1000.00), unreal.Rotator(-45.00, -35.00, 0.00))
    sun.set_actor_label("日光")
    sun_component = sun.get_component_by_class(unreal.DirectionalLightComponent)
    sun_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sun_component.set_intensity(5.00)
    sun_component.set_editor_property("atmosphere_sun_light", True)
    sky = actor_system.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector())
    sky.set_actor_label("天空")
    skylight = actor_system.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0.00, 0.00, 800.00))
    skylight.set_actor_label("环境光")
    sky_component = skylight.get_component_by_class(unreal.SkyLightComponent)
    sky_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky_component.set_intensity(1.00)
    sky_component.set_editor_property("real_time_capture", True)
    unreal.EditorLevelLibrary.set_level_viewport_camera_info(unreal.Vector(-2100.00, -2100.00, 1800.00), unreal.Rotator(-30.00, 45.00, 0.00))
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()

{"configuration": definition_path, "widget": widget_path, "level": level_path}

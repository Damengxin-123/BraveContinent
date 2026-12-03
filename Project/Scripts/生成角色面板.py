"""通过 UE 官方 MCP execute_python 创建角色面板和可复用数据行蓝图。

C++ 实现数据绑定和操作，蓝图仅提供布局。脚本按名称复用已有控件，
不删除同目录其他资产；新建资产使用简短中文名称。界面尺寸为 Slate 逻辑像素。
"""
import unreal

ROOT = "/Game/开发测试/早期原型/角色系统/界面"
trees = {}


def resolve(reference):
    """解析官方工具返回的对象引用。"""
    return unreal.load_object(None, reference["refPath"])


async def blueprint(name, parent_class):
    """创建或读取蓝图，并记录现有控件以支持中断后继续。"""
    path = ROOT + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        result = unreal.load_asset(path)
    else:
        result = resolve(await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.CreateWidgetBlueprint",
            folderPath=ROOT, assetName=name, parentClass=parent_class))
    tree = await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.GetWidgets", widgetBlueprint=result)
    result.modify()
    trees[result.get_path_name()] = {str(info["widgetName"]): info for info in tree["widgets"]}
    return result


async def add(bp, cls, name, parent=None):
    """复用或创建指定名称的控件，并返回控件与布局插槽。"""
    seen = trees[bp.get_path_name()]
    if name not in seen:
        seen[name] = await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.CreateAndAddWidget",
            widgetBlueprint=bp, widgetClass=cls, widgetDisplayName=name, parentWidget=parent)
    info = seen[name]
    widget = resolve(info["widget"])
    slot = resolve(info["slot"]) if info["slot"] else None
    widget.modify()
    if slot:
        slot.modify()
    return widget, slot


async def finalize(bp):
    """通知蓝图编译器刷新控件模板，并强制保存已更新的布局。"""
    tree = await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.GetWidgets", widgetBlueprint=bp)
    root_info = tree["widgets"][0]
    await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.ToggleWidgetAsVariable",
        widgetBlueprint=bp, widget=resolve(root_info["widget"]), bIsVariable=root_info["bIsVariable"], bMarkBlueprintModified=True)
    assert await call_tool("UMGEditor.WidgetBlueprintEditorSubsystem.CompileWidgetBlueprint", widgetBlueprint=bp)
    assert unreal.EditorAssetLibrary.save_loaded_asset(bp, False)


def fill(slot, weight=1.00):
    """让横向或纵向容器插槽使用剩余空间。"""
    slot.set_size(unreal.SlateChildSize(value=weight, size_rule=unreal.SlateSizeRule.FILL))


async def text(bp, name, parent, content, size=20.00, muted=False):
    """添加使用引擎字体回退的可换行中文文本。"""
    widget, slot = await add(bp, unreal.TextBlock, name, parent)
    font = widget.get_editor_property("font")
    font.set_editor_property("size", size)
    widget.set_font(font)
    widget.set_text(content)
    widget.set_auto_wrap_text(True)
    color = unreal.LinearColor(0.68, 0.79, 0.86, 1.00) if muted else unreal.LinearColor(0.94, 0.97, 1.00, 1.00)
    widget.set_color_and_opacity(unreal.SlateColor(specified_color=color))
    return widget, slot


async def gap(bp, name, parent, x=0.00, y=10.00):
    """提供固定排版间距，不参与业务数据。"""
    widget, slot = await add(bp, unreal.Spacer, name, parent)
    widget.set_size(unreal.Vector2D(x, y))
    return widget, slot


async def button(bp, name, label_name, parent, label, width=180.00, height=44.00):
    """创建标准按钮及中文文字；事件由原生父类绑定。"""
    box, box_slot = await add(bp, unreal.SizeBox, name + "尺寸", parent)
    box.set_width_override(width)
    box.set_height_override(height)
    control, _ = await add(bp, unreal.Button, name, box)
    control.set_background_color(unreal.LinearColor(0.04, 0.16, 0.22, 1.00))
    label_widget, _ = await text(bp, label_name, control, label, 18.00)
    label_widget.set_auto_wrap_text(False)
    return control, box_slot


row = await blueprint("数据行", unreal.BCCharacterDataRowWidget)
row_border, _ = await add(row, unreal.Border, "行底板")
row_border.set_brush_color(unreal.LinearColor(0.065, 0.10, 0.135, 1.00))
row_border.set_padding(unreal.Margin(18.00, 12.00, 18.00, 12.00))
row_size, _ = await add(row, unreal.SizeBox, "行最小尺寸", row_border)
row_size.set_min_desired_height(72.00)
row_hbox, _ = await add(row, unreal.HorizontalBox, "行横向布局", row_size)
row_texts, row_text_slot = await add(row, unreal.VerticalBox, "行文本布局", row_hbox)
fill(row_text_slot)
await text(row, "TitleText", row_texts, "数据名称", 22.00)
await gap(row, "标题间距", row_texts, y=4.00)
await text(row, "BodyText", row_texts, "当前真实数据", 18.00, True)
await gap(row, "进度间距", row_texts, y=5.00)
progress_size, _ = await add(row, unreal.SizeBox, "进度条尺寸", row_texts)
progress_size.set_height_override(5.00)
progress, _ = await add(row, unreal.ProgressBar, "ValueProgress", progress_size)
progress.set_fill_color_and_opacity(unreal.LinearColor(0.24, 0.66, 0.78, 1.00))
await gap(row, "操作间距", row_hbox, x=20.00, y=0.00)
row_actions, _ = await add(row, unreal.VerticalBox, "行操作布局", row_hbox)
await button(row, "PrimaryButton", "PrimaryText", row_actions, "主要操作")
await gap(row, "按钮间距", row_actions, y=6.00)
await button(row, "SecondaryButton", "SecondaryText", row_actions, "次要操作")
await finalize(row)

panel = await blueprint("角色面板", unreal.BCCharacterPanelWidget)
canvas, _ = await add(panel, unreal.CanvasPanel, "面板画布")
backdrop, backdrop_slot = await add(panel, unreal.Border, "背景遮罩", canvas)
backdrop.set_brush_color(unreal.LinearColor(0.00, 0.01, 0.02, 0.56))
backdrop_slot.set_anchors(unreal.Anchors(minimum=unreal.Vector2D(0.00, 0.00), maximum=unreal.Vector2D(1.00, 1.00)))
backdrop_slot.set_position(unreal.Vector2D(0.00, 0.00))
backdrop_slot.set_size(unreal.Vector2D(0.00, 0.00))
frame, frame_slot = await add(panel, unreal.Border, "窗口底板", canvas)
frame.set_brush_color(unreal.LinearColor(0.025, 0.045, 0.065, 1.00))
frame.set_padding(unreal.Margin(24.00, 22.00, 24.00, 18.00))
frame_slot.set_anchors(unreal.Anchors(minimum=unreal.Vector2D(0.50, 0.50), maximum=unreal.Vector2D(0.50, 0.50)))
frame_slot.set_alignment(unreal.Vector2D(0.50, 0.50))
frame_slot.set_position(unreal.Vector2D(0.00, 0.00))
frame_slot.set_size(unreal.Vector2D(1180.00, 840.00))
main, _ = await add(panel, unreal.VerticalBox, "窗口纵向布局", frame)
header, _ = await add(panel, unreal.HorizontalBox, "标题栏", main)
title, title_slot = await text(panel, "PageTitle", header, "角色 · 背包", 30.00)
fill(title_slot)
await button(panel, "CloseButton", "关闭文字", header, "关闭", width=92.00, height=42.00)
await gap(panel, "标题下间距", main, y=16.00)
tabs, _ = await add(panel, unreal.HorizontalBox, "页面导航", main)
for index, (name, label) in enumerate([
    ("BackpackTab", "背包"), ("EquipmentTab", "装备"), ("AttributesTab", "属性"),
    ("BuffsTab", "Buff"), ("SkillsTab", "技能"), ("ProfessionsTab", "职业")]):
    tab_size, tab_slot = await add(panel, unreal.SizeBox, label + "页签尺寸", tabs)
    tab_size.set_height_override(46.00)
    fill(tab_slot)
    tab_slot.set_padding(unreal.Margin(0.00 if index == 0 else 4.00, 0.00, 4.00, 0.00))
    tab, _ = await add(panel, unreal.Button, name, tab_size)
    await text(panel, label + "页签文字", tab, label, 20.00)
await gap(panel, "导航下间距", main, y=16.00)
await text(panel, "SummaryText", main, "角色资源与页面摘要", 18.00, True)
await gap(panel, "摘要下间距", main, y=12.00)
body, body_slot = await add(panel, unreal.Overlay, "列表区域", main)
fill(body_slot)
scroll, scroll_slot = await add(panel, unreal.ScrollBox, "RowsBox", body)
scroll_slot.set_horizontal_alignment(unreal.HorizontalAlignment.H_ALIGN_FILL)
scroll_slot.set_vertical_alignment(unreal.VerticalAlignment.V_ALIGN_FILL)
await text(panel, "EmptyText", body, "当前没有可显示的内容。", 22.00, True)
await gap(panel, "列表下间距", main, y=12.00)
result_size, _ = await add(panel, unreal.SizeBox, "结果区域尺寸", main)
result_size.set_height_override(42.00)
await text(panel, "ResultText", result_size, "", 18.00)
await text(panel, "窗口操作说明", main, "Tab / Esc 关闭窗口  ·  所有操作以角色实际状态为准", 16.00, True)
await finalize(panel)
{"panel": ROOT + "/角色面板", "row": ROOT + "/数据行", "pages": ["背包", "装备", "属性", "Buff", "技能", "职业"]}

"""通过虚幻官方 MCP 为设置蓝图增加帧率显示行，复用现有字体和按钮样式。"""
import unreal
bp=unreal.load_asset('/Game/项目内容/UI/主菜单界面/设置')
s=unreal.get_editor_subsystem(unreal.WidgetBlueprintEditorSubsystem)
w={str(i.widget_name):i.widget for i in s.get_widgets(bp).widgets}
def create(kind, name, parent, index=-1):
    """复用已创建的布局节点，允许中断后继续执行。"""
    return w[name] if name in w else s.create_and_add_widget(bp,kind,name,parent,index).widget

if '帧率状态' not in w:
    row_size=create(unreal.SizeBox,'帧率设置行高',w['常规设置内容'],3)
    row_size.set_height_override(44.00)
    row=create(unreal.HorizontalBox,'帧率设置行',row_size)
    label_size=create(unreal.SizeBox,'帧率标签宽度',row)
    label_size.set_width_override(w['同步设置行标签宽度'].get_editor_property('width_override'))
    label=create(unreal.TextBlock,'帧率标题',label_size)
    label.set_text('显示帧率')
    for prop in ['font','color_and_opacity','justification']:
        label.set_editor_property(prop,w['同步标题'].get_editor_property(prop))
    label.slot.set_editor_property('vertical_alignment',w['同步标题'].slot.get_editor_property('vertical_alignment'))
    button_size=create(unreal.SizeBox,'帧率开关尺寸',row)
    button_size.set_width_override(96.00)
    button_size.set_height_override(32.00)
    button_size.slot.set_editor_property('vertical_alignment',w['垂直同步控件与状态'].slot.get_editor_property('vertical_alignment'))
    button=create(unreal.Button,'帧率开关',button_size)
    button.set_style(w['取消设置'].get_editor_property('widget_style'))
    button.set_editor_property('tool_tip_text','关闭后暂停帧率采样、峰值统计和曲线更新；应用后生效。')
    text=create(unreal.TextBlock,'帧率状态',button)
    text.set_text('开启')
    for prop in ['font','color_and_opacity','justification']:
        text.set_editor_property(prop,w['取消设置文字'].get_editor_property(prop))
assert s.compile_widget_blueprint(bp),'设置蓝图编译失败'
assert unreal.EditorAssetLibrary.save_loaded_asset(bp),'设置蓝图保存失败'
'帧率设置行已保存'

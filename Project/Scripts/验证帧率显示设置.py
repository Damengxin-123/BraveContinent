"""在独立 PIE 会话验证帧率设置的应用、取消、停采和恢复，并还原偏好。"""
import unreal, asyncio, json
from pathlib import Path
world=unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
menu=unreal.WidgetLibrary.get_all_widgets_of_class(world,unreal.LxMainMenuWidget,False)[0]
menu.open_settings_panel()
s=menu.get_editor_property('settings_widget')
f=unreal.WidgetLibrary.get_all_widgets_of_class(world,unreal.LxFrameRateWidget,False)[0]
original=s.get_show_frame_rate()
# 主菜单隐藏游戏 HUD，测试期间将已有帧率实例暂时挂到视口；结束 PIE 后自动丢弃。
f.remove_from_parent()
f.add_to_viewport(100)
f.set_desired_size_in_viewport(unreal.Vector2D(420.00,240.00))
try:
    s.begin_editing();s.set_show_frame_rate(True);assert s.apply_settings()
    await asyncio.sleep(0.50)
    assert f.get_current_frame_rate()>0.00,'开启时没有采样'
    s.begin_editing();s.set_show_frame_rate(False)
    assert s.has_pending_changes()
    assert f.get_visibility()!=unreal.SlateVisibility.COLLAPSED,'草稿提前生效'
    s.cancel_settings()
    s.begin_editing();assert s.get_show_frame_rate(),'取消未保留原值'
    s.set_show_frame_rate(False);assert s.apply_settings()
    assert f.get_visibility()==unreal.SlateVisibility.COLLAPSED,'关闭未隐藏'
    frozen=(f.get_current_frame_rate(),f.get_peak_frame_rate())
    await asyncio.sleep(0.60)
    assert (f.get_current_frame_rate(),f.get_peak_frame_rate())==frozen,'关闭后仍在统计'
    s.begin_editing();assert not s.get_show_frame_rate(),'重新打开设置未读取关闭值'
    s.set_show_frame_rate(True);assert s.apply_settings()
    assert f.get_current_frame_rate()==0.00 and f.get_peak_frame_rate()==0.00,'重新开启没有清空历史'
    await asyncio.sleep(0.50)
    assert f.get_current_frame_rate()>0.00,'重新开启未恢复采样'
    result={'draft_cancel':True,'hidden_and_sampling_paused':True,'reopen_preference':True,'history_reset_and_sampling_resumed':True}
finally:
    s.begin_editing();s.set_show_frame_rate(original);s.apply_settings()
    f.remove_from_parent()
Path('I:/PROJECT/Games/BraveContinent/Project/Saved/帧率设置验证.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
result

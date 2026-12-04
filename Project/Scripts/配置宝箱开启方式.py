"""配置并验证箱式翻盖与罐式抬升平移，保留已有掉落配置。"""
import unreal,json
from pathlib import Path
ROOT='/Game/项目内容/功能资产/交互对象/宝箱'
names=['木桶','破木箱子','商旅货箱','守备补给箱','藤编储物篓','陶制储粮罐','石砌藏物匣','符文封存箱']
editor=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
report=[]
for name in names:
    jar=name in ['木桶','藤编储物篓','陶制储粮罐']
    bp=unreal.load_asset(ROOT+'/'+name);cls=unreal.load_class(None,ROOT+'/'+name+'.'+name+'_C')
    fn=unreal.get_default_object(cls).get_editor_property('InteractionFunctions')
    # 使用原生默认树，避免引用另一个蓝图私有的默认子对象。
    native=unreal.get_default_object(unreal.load_class(None,'/Script/LxARPG.LxInteractiveUnitComponent'))
    fn.set_editor_property('interaction_tree_asset',native.get_editor_property('interaction_tree_asset'))
    bp.modify();fn.modify();fn.set_editor_property('bUseJarOpening',jar)
    # UE Python Rotator 的位置参数顺序不能按 C++ 构造函数推断。
    fn.set_editor_property('OpenRotation',unreal.Rotator(pitch=0.0,yaw=0.0,roll=0.0 if jar else -105.0))
    assert unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert unreal.EditorAssetLibrary.save_loaded_asset(bp,False)
    actor=editor.spawn_actor_from_class(cls,unreal.Vector(0,0,-100000),transient=True)
    try:
        comp=actor.get_editor_property('InteractionFunctions');lid=actor.get_editor_property('Lid')
        assert comp.get_editor_property('bUseJarOpening')==jar
        comp.call_method('RefreshAppearance')
        start=comp.get_editor_property('ClosedPositionMeters');end=comp.get_editor_property('OpenPositionMeters')
        if jar:
            comp.call_method('OpenJar',(.25,))
            loc=lid.get_editor_property('relative_location')
            assert abs(loc.x-start.x*100)<.01 and abs(loc.y-start.y*100)<.01 and loc.z>start.z*100
            comp.call_method('OpenJar',(1.0,))
            loc=lid.get_editor_property('relative_location');rot=lid.get_editor_property('relative_rotation')
            assert abs(loc.x-end.x*100)<.01 and abs(loc.y-end.y*100)<.01 and abs(loc.z-end.z*100)<.01
            assert abs(rot.roll)+abs(rot.pitch)+abs(rot.yaw)<.01
        else:
            comp.call_method('OpenBox',(1.0,))
            loc=lid.get_editor_property('relative_location');rot=lid.get_editor_property('relative_rotation')
            assert abs(loc.x-start.x*100)<.01 and abs(loc.y-start.y*100)<.01 and abs(loc.z-start.z*100)<.01
            assert abs(rot.roll+105.0)<.01 and abs(rot.yaw)<.01 and abs(rot.pitch)<.01
            # 检查盖前缘的实际运动方向，不能只用配置值自证旋转正确。
            front=unreal.MathLibrary.transform_location(lid.get_relative_transform(),unreal.Vector(0,20,0))
            assert front.z>start.z*100+10 and front.y<start.y*100 and abs(front.x-start.x*100)<.01
        report.append({'name':name,'mode':'抬升平移半遮盖' if jar else '绕轴翻盖','verified':True})
    finally:editor.destroy_actor(actor)
Path('I:/PROJECT/Games/BraveContinent/美术资源/宝箱模型/引擎导入版/开启方式验证.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
report

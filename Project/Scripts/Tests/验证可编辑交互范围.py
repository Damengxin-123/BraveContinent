"""检查具体宝箱拥有可编辑碰撞盒，重新绑定不会覆盖外形调整。"""
import unreal,json
from pathlib import Path
ROOT='/Game/项目内容/功能资产/交互对象/宝箱'
names=['宝箱交互','木桶','破木箱子','商旅货箱','守备补给箱','藤编储物篓','陶制储粮罐','石砌藏物匣','符文封存箱']
editor=unreal.get_editor_subsystem(unreal.EditorActorSubsystem);report=[]
for name in names:
    bp=unreal.load_asset(ROOT+'/'+name);cls=unreal.load_class(None,ROOT+'/'+name+'.'+name+'_C')
    cdo=unreal.get_default_object(cls);fn=cdo.get_editor_property('InteractionFunctions')
    bp.modify();fn.set_editor_property('create_asset_interaction_range',False)
    assert unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert unreal.EditorAssetLibrary.save_loaded_asset(bp,False)
    actor=editor.spawn_actor_from_class(cls,unreal.Vector(0,0,-100000),transient=True)
    try:
        box=actor.get_editor_property('InteractionRange');fn=actor.get_editor_property('InteractionFunctions')
        assert isinstance(box,unreal.BoxComponent)
        box.set_box_extent(unreal.Vector(160,100,90),True)
        box.set_relative_location(unreal.Vector(15,25,60),False,True)
        fn.call_method('RefreshInteractionRangeBindings')
        extent=box.get_unscaled_box_extent();position=box.get_editor_property('relative_location')
        assert abs(extent.x-160)<.01 and abs(extent.y-100)<.01 and abs(extent.z-90)<.01
        assert abs(position.x-15)<.01 and abs(position.y-25)<.01 and abs(position.z-60)<.01
        assert len(actor.get_components_by_class(unreal.StaticMeshComponent))==2
        assert not fn.get_editor_property('create_asset_interaction_range')
        report.append({'name':name,'range':box.get_name(),'transformAndSizePreserved':True,'meshCount':2})
    finally:editor.destroy_actor(actor)
    await asyncio.sleep(0)
Path('I:/PROJECT/Games/BraveContinent/美术资源/宝箱模型/引擎导入版/交互范围验证.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
await call_tool('EditorToolset.EditorAppToolset.OpenEditorForAsset',assetPath=ROOT+'/守备补给箱')
report

"""检查八种宝箱的功能对象归属、按需创建、重复初始化与换树清理。"""
import unreal,json
from pathlib import Path
ROOT='/Game/项目内容/功能资产/交互对象/宝箱'
names=['木桶','破木箱子','商旅货箱','守备补给箱','藤编储物篓','陶制储粮罐','石砌藏物匣','符文封存箱']
editor=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
report=[]
for name in names:
    cls=unreal.load_class(None,ROOT+'/'+name+'.'+name+'_C')
    actor=editor.spawn_actor_from_class(cls,unreal.Vector(0,0,-100000),transient=True)
    try:
        fn=actor.get_editor_property('InteractionFunctions');tree=fn.get_editor_property('interaction_tree_asset')
        fn.initialize_interaction_features();features=fn.get_interaction_features()
        assert len(features)==1 and isinstance(features[0],unreal.LxTreasureChestInteractionComponent)
        first=features[0];assert first.get_outer()==fn and not isinstance(first,unreal.ActorComponent)
        fn.initialize_interaction_features();assert fn.get_interaction_features()[0]==first
        assert fn.set_interaction_tree_asset(None) and len(fn.get_interaction_features())==0
        assert fn.set_interaction_tree_asset(tree) and len(fn.get_interaction_features())==1
        cfg=fn.get_editor_property('feature_config');cfg.set_editor_property('enable_treasure_chest',False);cfg.set_editor_property('enable_warehouse',True);fn.set_editor_property('feature_config',cfg)
        fn.load_interaction_tree_asset();assert len(fn.get_interaction_features())==0
        cfg.set_editor_property('enable_treasure_chest',True);fn.set_editor_property('feature_config',cfg);fn.load_interaction_tree_asset()
        assert len(fn.get_interaction_features())==1
        meshes=actor.get_components_by_class(unreal.StaticMeshComponent);assert len(meshes)==2
        report.append({'name':name,'meshComponents':len(meshes),'featureCount':1,'featureOuter':fn.get_name(),'idempotent':True,'unusedFeaturesSkipped':True,'unloadClearsFeatures':True})
    finally:editor.destroy_actor(actor)
    await asyncio.sleep(0)
assets=[ROOT+'/宝箱交互']+[ROOT+'/'+name for name in names]
validation=await call_tool('EditorToolset.AssetToolset.ValidateAssets',assetPaths=assets)
out={'tests':report,'validation':validation}
Path('I:/PROJECT/Games/BraveContinent/美术资源/宝箱模型/引擎导入版/宝箱功能验证.json').write_text(json.dumps(out,ensure_ascii=False,indent=2),encoding='utf-8')
out

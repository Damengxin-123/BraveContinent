"""通过官方 MCP 创建组件驱动的宝箱父类与八个具体类型。"""
import unreal,json,math
from pathlib import Path
ROOT='/Game/项目内容/功能资产/交互对象/宝箱'
ART='/Game/项目内容/美术资产/单体静态网格体/宝箱'
SOURCE=Path('I:/PROJECT/Games/BraveContinent/美术资源/宝箱模型/引擎导入版')
names=['木桶','破木箱子','商旅货箱','守备补给箱','藤编储物篓','陶制储粮罐','石砌藏物匣','符文封存箱']
native=unreal.load_class(None,'/Script/LxARPG.LxChestInteractionActor')
assert native
tools=unreal.AssetToolsHelpers.get_asset_tools()

def blueprint(name,parent):
    """创建缺失的蓝图类型，保留已有资产。"""
    path=ROOT+'/'+name
    if unreal.EditorAssetLibrary.does_asset_exist(path):return unreal.load_asset(path)
    factory=unreal.BlueprintFactory();factory.set_editor_property('parent_class',parent)
    bp=tools.create_asset(name,ROOT,unreal.Blueprint,factory)
    assert bp and unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    return bp

base=blueprint('宝箱交互',native)
unreal.EditorAssetLibrary.save_loaded_asset(base)
parent=unreal.load_class(None,ROOT+'/宝箱交互.宝箱交互_C')
report=[]
for name in names:
    bp=blueprint(name,parent)
    cls=unreal.load_class(None,ROOT+'/'+name+'.'+name+'_C');cdo=unreal.get_default_object(cls)
    body=cdo.get_editor_property('Body');lid=cdo.get_editor_property('Lid');fn=cdo.get_editor_property('InteractionFunctions')
    # 共享原生默认树，避免跨蓝图引用私有默认子对象。
    native_functions=unreal.get_default_object(unreal.load_class(None,'/Script/LxARPG.LxInteractiveUnitComponent'))
    fn.set_editor_property('interaction_tree_asset',native_functions.get_editor_property('interaction_tree_asset'))
    body.set_static_mesh(unreal.load_asset(ART+'/'+name+'/'+name+'_箱体'))
    lid.set_static_mesh(unreal.load_asset(ART+'/'+name+'/'+name+'_盖子'))
    info=json.loads((SOURCE/name/'盖子'/'导入信息.json').read_text(encoding='utf-8'))
    close=info['closedOffsetMeters'];opened=info['openOffsetMeters'];rot=info['openRotationRadians']
    fn.set_editor_property('ClosedPositionMeters',unreal.Vector(close[0],-close[1],close[2]))
    fn.set_editor_property('OpenPositionMeters',unreal.Vector(opened[0],-opened[1],opened[2]))
    fn.set_editor_property('OpenRotation',unreal.Rotator(pitch=0.0,yaw=0.0,roll=math.degrees(rot[0])))
    fn.set_editor_property('OpenDurationSeconds',1.00)
    fn.set_editor_property('bUseJarOpening',name in ['木桶','藤编储物篓','陶制储粮罐'])
    fn.set_editor_property('InteractionRadiusMeters',2.50)
    lid.set_editor_property('relative_location',unreal.Vector(close[0]*100,-close[1]*100,close[2]*100))
    config=fn.get_editor_property('feature_config')
    config.set_editor_property('enable_treasure_chest',True)
    reward=config.get_editor_property('treasure_chest_config')
    # 使用现有有效金币定义作为最低可测试默认奖励，后续在组件中编辑具体掉落。
    gold=config.get_editor_property('trade_container_config').get_editor_property('gold_item_id_tag')
    assert unreal.GameplayTagLibrary.is_gameplay_tag_valid(gold)
    reward.set_editor_property('item_list',[unreal.LxItemQuote(item_id_tag=gold,item_count=1)])
    reward.set_editor_property('acquire_completion_limit',0)
    config.set_editor_property('treasure_chest_config',reward);fn.set_editor_property('feature_config',config)
    assert unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.EditorAssetLibrary.set_metadata_tag(bp,'配置位置','交互功能组件')
    unreal.EditorAssetLibrary.set_metadata_tag(bp,'默认奖励','1金币，仅作基础联调，可在组件的宝箱配置中修改')
    assert unreal.EditorAssetLibrary.save_loaded_asset(bp)
    report.append({'name':name,'path':bp.get_path_name(),'parent':parent.get_path_name(),'component':fn.get_class().get_path_name(),'tree':fn.get_editor_property('interaction_tree_asset').get_path_name()})
    await asyncio.sleep(0)
(SOURCE/'宝箱交互类型.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
await call_tool('EditorToolset.EditorAppToolset.SetContentBrowserPath',path=ROOT)
report

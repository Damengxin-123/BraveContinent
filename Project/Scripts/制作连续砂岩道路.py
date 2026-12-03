"""通过官方 MCP 生成连续道路的材质和可拖入关卡的预设。"""
import json
import traceback
from pathlib import Path
import unreal as ue

BASE = "/CoastalRoad"
ART = Path(ue.Paths.project_dir()).resolve().parent / "美术资源/连续道路"

def make_material(label, prefix):
    """导入砂岩通道，以高度贴图驱动底色及法线采样的视差偏移。"""
    tools = ue.AssetToolsHelpers.get_asset_tools()
    lib = ue.MaterialEditingLibrary
    folder = BASE + "/材质"
    mat = ue.EditorAssetLibrary.load_asset(folder+"/"+label) if ue.EditorAssetLibrary.does_asset_exist(folder+"/"+label) else tools.create_asset(label,folder,ue.Material,ue.MaterialFactoryNew())
    lib.delete_all_material_expressions(mat)
    samples = {}
    for idx, (channel, compression, sampler) in enumerate([
        ("高度",ue.TextureCompressionSettings.TC_MASKS,ue.MaterialSamplerType.SAMPLERTYPE_MASKS),
        ("底色",ue.TextureCompressionSettings.TC_DEFAULT,ue.MaterialSamplerType.SAMPLERTYPE_COLOR),
        ("法线",ue.TextureCompressionSettings.TC_NORMALMAP,ue.MaterialSamplerType.SAMPLERTYPE_NORMAL)]):
        name = prefix + channel
        task = ue.AssetImportTask()
        for key, val in dict(filename=str(ART/(name+".png")),destination_path=folder+"/纹理",destination_name=name,automated=True,replace_existing=True).items():
            task.set_editor_property(key,val)
        tools.import_asset_tasks([task])
        tex = ue.load_asset(folder+"/纹理/"+name)
        tex.set_editor_property("srgb",channel=="底色")
        if channel=="底色":
            tex.set_editor_property("adjust_brightness",0.60)
        tex.set_editor_property("compression_settings",compression)
        ue.EditorAssetLibrary.save_loaded_asset(tex)
        sample = lib.create_material_expression(mat,ue.MaterialExpressionTextureSample,-700 if idx==0 else -200,idx*230)
        sample.set_editor_property("texture",tex)
        sample.set_editor_property("sampler_type",sampler)
        samples[channel]=sample
    parallax = lib.create_material_expression(mat,ue.MaterialExpressionBumpOffset,-450,0)
    parallax.set_editor_property("height_ratio",0.003)
    assert lib.connect_material_expressions(samples["高度"],"R",parallax,"Height")
    for channel,prop in [("底色",ue.MaterialProperty.MP_BASE_COLOR),("法线",ue.MaterialProperty.MP_NORMAL)]:
        assert lib.connect_material_expressions(parallax,"",samples[channel],"Coordinates")
        assert lib.connect_material_property(samples[channel],"RGB",prop)
    rough=lib.create_material_expression(mat,ue.MaterialExpressionConstant,-160,700)
    rough.set_editor_property("r",0.83)
    assert lib.connect_material_property(rough,"",ue.MaterialProperty.MP_ROUGHNESS)
    lib.recompile_material(mat)
    assert ue.EditorAssetLibrary.save_loaded_asset(mat)
    return mat

def build():
    """制作预设并用两个临时实例验证拖点、三通和正式网格。"""
    road=make_material("白砂岩石板","石板")
    curb=make_material("白砂岩长条","边石")
    cls=ue.load_class(None,"/Script/CoastalRoad.LxPolylineRoadActor")
    path="/Game/项目内容/美术资产/自动化资产/道路"
    name="连续砂岩道路"
    factory=ue.BlueprintFactory()
    factory.set_editor_property("parent_class",cls)
    bp=ue.load_asset(path+"/"+name) if ue.EditorAssetLibrary.does_asset_exist(path+"/"+name) else ue.AssetToolsHelpers.get_asset_tools().create_asset(name,path,ue.Blueprint,factory)
    default=ue.get_default_object(bp.generated_class())
    default.set_editor_property("road_material",road)
    default.set_editor_property("curb_material",curb)
    ue.BlueprintEditorLibrary.compile_blueprint(bp)
    assert ue.EditorAssetLibrary.save_loaded_asset(bp,False)
    actors=ue.get_editor_subsystem(ue.EditorActorSubsystem)
    spawned=[]
    try:
        for loc in [ue.Vector(0,0,0),ue.Vector(500,-900,0)]:
            spawned.append(actors.spawn_actor_from_class(bp.generated_class(),loc,transient=True))
        a,b=spawned
        b.set_point_count(2)
        b.set_point_position(1,ue.Vector(0,9,0))
        a.set_point_position(2,ue.Vector(12,12,2))
        for actor in spawned:
            actor.rebuild_road()
            assert not actor.get_editor_property("generation_diagnostic")
            assert actor.build_final_mesh()
            assert actor.get_editor_property("road_mesh").get_num_sections()==2
    finally:
        for actor in reversed(spawned):
            actors.destroy_actor(actor)
    return "两种材质、道路预设、连接与坡段正式网格通过检查"

@ue.uclass()
class CoastalRoadTools(ue.ToolsetDefinition):
    """连续砂岩道路专用制作入口。"""
    @ue.ufunction(static=True,ret=str,meta={"AICallable":"","DisplayName":"生成连续砂岩道路","Category":"道路"})
    def build_coastal_road():
        """生成并验证道路资产。"""
        try:
            return build()
        except Exception:
            return traceback.format_exc()

ue.EditorPythonScripting.set_keep_python_script_alive(True)
ue.ToolsetRegistry.register_toolset_class(CoastalRoadTools)
ue.SystemLibrary.execute_console_command(None,"ModelContextProtocol.RefreshTools")

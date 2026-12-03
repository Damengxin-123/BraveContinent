"""在 UE 编辑器运行，导入玩家住宅农田套件。使用项目的传统 FBX 导入器。"""
from pathlib import Path
import unreal as u

source=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())).parent/'美术资源/建筑组件/玩家住宅/农田'
root='/Game/项目内容/玩家住宅/农田/'
assets=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
lib=u.MaterialEditingLibrary


def setp(obj,**props):
    """批量设置编辑器属性。"""
    for key,value in props.items():
        obj.set_editor_property(key,value)
    return obj


def existing(name):
    """复用已有资产引用。"""
    return assets.load_asset(root+name) if assets.does_asset_exist(root+name) else None


def read(name,file):
    """导入单个带 UCX 碰撞的 FBX，或一张纹理。"""
    if asset:=existing(name): return asset
    task=setp(u.AssetImportTask(),filename=str(source/file),destination_path=root,destination_name=name,automated=True,save=False)
    if file.endswith('fbx'):
        opts=setp(u.FbxImportUI(),import_mesh=True,import_as_skeletal=False,import_materials=False,import_textures=False,automated_import_should_detect_type=False,mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH)
        setp(opts.static_mesh_import_data,auto_generate_collision=False,one_convex_hull_per_ucx=True,convert_scene_unit=True)
        setp(task,options=opts,factory=u.FbxFactory())
    else: setp(task,factory=u.TextureFactory())
    tools.import_asset_tasks([task])
    asset=task.get_objects()[0]
    if asset.get_name()!=name: assert assets.rename_loaded_asset(asset,root+name)
    return asset


mat=existing('田园材质') or tools.create_asset('田园材质',root,u.Material,u.MaterialFactoryNew())
lib.delete_all_material_expressions(mat)
setp(mat,two_sided=True)
for i,suffix in enumerate(['Color','Normal']):
    texture=read(['田园底色','田园法线'][i],f'Crop{suffix}.png')
    if i: setp(texture,compression_settings=u.TextureCompressionSettings.TC_NORMALMAP,srgb=False)
    node=lib.create_material_expression(mat,u.MaterialExpressionTextureSample,-450,300*i)
    setp(node,texture=texture,sampler_type=[u.MaterialSamplerType.SAMPLERTYPE_COLOR,u.MaterialSamplerType.SAMPLERTYPE_NORMAL][i])
    assert lib.connect_material_property(node,'RGB',[u.MaterialProperty.MP_BASE_COLOR,u.MaterialProperty.MP_NORMAL][i])
rough=setp(lib.create_material_expression(mat,u.MaterialExpressionConstant,-200,220),r=.84)
assert lib.connect_material_property(rough,'',u.MaterialProperty.MP_ROUGHNESS)
if 'nullrhi' not in u.SystemLibrary.get_command_line().lower(): lib.recompile_material(mat)
sub=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
for i,name in enumerate(['农田','湿土','幼苗','小麦生长','小麦成熟','胡萝卜生长','胡萝卜成熟']):
    mesh=read(name,f'Farm{i}.fbx')
    assert len(mesh.static_materials)==1,name
    mesh.set_material(0,mat)
    b=mesh.get_bounding_box()
    assert sub.get_convex_collision_count(mesh)==int(i<2),name
    if i<2:
        assert all(abs(getattr(b.min,k))<.01 and abs(getattr(b.max,k)-n)<.01 for k,n in zip('xyz',[100,100,20])),name
    else:
        assert all(getattr(b.min,k)>-50 and getattr(b.max,k)<50 for k in 'xy'),name
assert assets.save_directory(root,only_if_is_dirty=False)
u.log('农田网格、贴图和碰撞检查通过')

# 在建造面板的白名单末尾增加农田，保留已有组件和门窗配置。
manager=assets.load_asset('/Game/项目内容/玩家住宅/玩家建筑管理器')
defaults=u.get_default_object(manager.generated_class())
parts=list(defaults.get_editor_property('parts'))
bed=existing('农田')
if bed not in parts:
    setp(defaults,parts=parts+[bed])
    u.BlueprintEditorLibrary.compile_blueprint(manager)
    assert assets.save_loaded_asset(manager,False)

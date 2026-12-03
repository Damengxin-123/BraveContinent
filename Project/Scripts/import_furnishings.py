"""在 UE 编辑器运行，导入玩家住宅陈设套件。使用项目的传统 FBX 导入器。"""
from pathlib import Path
import unreal as u

source=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())).parent/'美术资源/建筑组件/玩家住宅/陈设'
root='/Game/项目内容/玩家住宅/陈设/'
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


color=read('陈设底色','HomeColor.png')
normal=read('陈设法线','HomeNormal.png')
setp(normal,compression_settings=u.TextureCompressionSettings.TC_NORMALMAP,srgb=False)
mats={}
for name,glow in [('木石',None),('灯罩',0.00),('晶石',.48)]:
    label=name+'材质'
    mat=existing(label) or tools.create_asset(label,root,u.Material,u.MaterialFactoryNew())
    mats[name]=mat
    lib.delete_all_material_expressions(mat)
    for i,t in enumerate([color,normal]):
        node=lib.create_material_expression(mat,u.MaterialExpressionTextureSample,-570,340*i)
        setp(node,texture=t,sampler_type=[u.MaterialSamplerType.SAMPLERTYPE_COLOR,u.MaterialSamplerType.SAMPLERTYPE_NORMAL][i])
        assert lib.connect_material_property(node,'RGB',[u.MaterialProperty.MP_BASE_COLOR,u.MaterialProperty.MP_NORMAL][i])
        if not i and glow is not None:
            strength=lib.create_material_expression(mat,u.MaterialExpressionScalarParameter,-580,-145)
            setp(strength,parameter_name='亮度',default_value=glow)
            mul=lib.create_material_expression(mat,u.MaterialExpressionMultiply,-220,-75)
            assert lib.connect_material_expressions(strength,'',mul,'A')
            assert lib.connect_material_expressions(node,'RGB',mul,'B')
            assert lib.connect_material_property(mul,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
    rough=setp(lib.create_material_expression(mat,u.MaterialExpressionConstant,-195,230),r=.64 if glow is None else .34)
    assert lib.connect_material_property(rough,'',u.MaterialProperty.MP_ROUGHNESS)
    if 'nullrhi' not in u.SystemLibrary.get_command_line().lower(): lib.recompile_material(mat)
sub=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
names=['木桌','木椅','长凳','铁锅','陶碗','木瓢','木盆','床铺','衣柜','储物箱','室内灯','庭院灯','民用防御塔','塔座']
hulls=[1,2,1,1,1,2,1,2,1,1,1,2,3,1]
for i,name in enumerate(names):
    mesh=read(name,f'Home{i}.fbx')
    slots=[str(slot.material_slot_name) for slot in mesh.static_materials]
    expected=['木石']+(['灯罩'] if i in (10,11) else ['晶石'] if i==12 else [])
    assert slots==expected,(name,slots)
    for j,label in enumerate(slots):mesh.set_material(j,mats[label])
    box=mesh.get_bounding_box()
    assert sub.get_convex_collision_count(mesh)==hulls[i],name
    if name=='塔座':
        assert all(abs(getattr(box.min,k)-n)<.01 and abs(getattr(box.max,k)-m)<.01 for k,n,m in zip('xyz',[0,0,-100],[100,100,0])),name
    else:
        width=2 if i in (0,2,7,8) else 1
        assert box.min.x>11.99 and box.min.y>11.99 and box.max.x<100*width-11.99 and box.max.y<88.01 and abs(box.min.z)<.01,name
assert assets.save_directory(root,only_if_is_dirty=False)
u.log('住宅陈设网格、材质槽和碰撞检查通过')

# 支座仅由塔自动安装，其余作为可选择的陈设。
manager=assets.load_asset('/Game/项目内容/玩家住宅/玩家建筑管理器')
defaults=u.get_default_object(manager.generated_class())
parts=list(defaults.get_editor_property('parts'))
for name in names[:-1]:
    mesh=assets.load_asset(root.rstrip('/')+'/'+name)
    assert mesh
    if mesh not in parts:parts.append(mesh)
setp(defaults,parts=parts)
u.BlueprintEditorLibrary.compile_blueprint(manager)
assert assets.save_loaded_asset(manager,False)

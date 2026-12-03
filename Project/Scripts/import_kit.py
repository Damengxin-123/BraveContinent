import unreal as u,json
from pathlib import Path
out=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())).parent/'美术资源/建筑组件/玩家住宅'
catalog=json.loads((out/'catalog.json').read_text('utf8'))
root='/Game/项目内容/玩家住宅/'
E=u.EditorAssetLibrary
T=u.AssetToolsHelpers.get_asset_tools()
L=u.MaterialEditingLibrary
# 设置编辑器属性。
def setp(obj,**kw):
    for k,v in kw.items():obj.set_editor_property(k,v)
    return obj
# 复用已导入的资产。
def existing(name):
    return E.load_asset(root+name) if E.does_asset_exist(root+name) else None
# 导入单个贴图或带凸碰撞的网格。
def read(name,file):
    if existing(name):return existing(name)
    task=setp(u.AssetImportTask(),filename=str(out/file),destination_path=root,destination_name=name,automated=True,save=False)
    if file.endswith('fbx'):
        opts=setp(u.FbxImportUI(),import_mesh=True,import_as_skeletal=False,import_materials=False,import_textures=False,automated_import_should_detect_type=False,mesh_type_to_import=u.FBXImportType.FBXIT_STATIC_MESH)
        setp(opts.static_mesh_import_data,auto_generate_collision=False,one_convex_hull_per_ucx=True,convert_scene_unit=True)
        setp(task,options=opts,factory=u.FbxFactory())
    else:setp(task,factory=u.TextureFactory())
    T.import_asset_tasks([task])
    asset=task.get_objects()[0]
    if asset.get_name()!=name:assert E.rename_loaded_asset(asset,root+name)
    return asset
mats={}
for i,label in enumerate(['白石','灰砖','青瓦','橡木','铁带','黄铜','蓝玻璃']):
    name=label+'材质'
    mat=existing(name) or T.create_asset(name,root,u.Material,u.MaterialFactoryNew())
    mats['Kit'+str(i)]=mat
    L.delete_all_material_expressions(mat)
    for j,suffix in enumerate('CN'):
        tex=read(label+['底色','法线'][j],f'T{i}{suffix}.png')
        if j:setp(tex,compression_settings=u.TextureCompressionSettings.TC_NORMALMAP,srgb=False)
        n=L.create_material_expression(mat,u.MaterialExpressionTextureSample,-400,300*j)
        setp(n,texture=tex,sampler_type=[u.MaterialSamplerType.SAMPLERTYPE_COLOR,u.MaterialSamplerType.SAMPLERTYPE_NORMAL][j])
        assert L.connect_material_property(n,'RGB',[u.MaterialProperty.MP_BASE_COLOR,u.MaterialProperty.MP_NORMAL][j])
    if i==6:
        setp(mat,blend_mode=u.BlendMode.BLEND_TRANSLUCENT,translucency_lighting_mode=u.TranslucencyLightingMode.TLM_SURFACE)
        n=setp(L.create_material_expression(mat,u.MaterialExpressionConstant,-150,500),r=.32)
        L.connect_material_property(n,'',u.MaterialProperty.MP_OPACITY)
    if "nullrhi" not in u.SystemLibrary.get_command_line().lower():L.recompile_material(mat)
meshes={}
sub=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
for name,(key,hinge,count) in catalog.items():
    mesh=read(name,key+'.fbx')
    meshes[name]=mesh
    for i,s in enumerate(mesh.static_materials):mesh.set_material(i,mats[str(s.material_slot_name)])
    if hinge and not mesh.find_socket('铰链'):
        mesh.add_socket(setp(u.StaticMeshSocket(outer=mesh),socket_name='铰链',relative_location=u.Vector(*(100*v for v in hinge))))
    bounds=mesh.get_bounding_box()
    u.log(f'KIT {name} {bounds.min} {bounds.max}')
    assert sub.get_convex_collision_count(mesh)==count,name
assert E.save_directory(root,only_if_is_dirty=False)
window=E.load_asset('/Game/项目内容/功能资产/交互配置/窗户/窗户交互')
door=existing('门交互') or E.duplicate_loaded_asset(window,root+'门交互')
nodes=[n for n in u.ObjectIterator(u.LxInteractionTreeNodeData) if n.get_outer()==door]
assert nodes
for node in nodes:
    setp(node,prompt_text=str(node.get_editor_property('prompt_text')).replace('窗户','门'))
# 保存引用正式资产的蓝图默认值。
def blueprint(name,parent,**kw):
    bp=existing(name) or T.create_asset(name,root,u.Blueprint,setp(u.BlueprintFactory(),parent_class=parent))
    setp(u.get_default_object(bp.generated_class()),**kw)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    return bp.generated_class()
panels={}
for n in ['大门','小门','木窗']:
    panels[n+'墙']=blueprint(n,u.LxBuildingLeaf,panel=meshes.pop(n+'扇'),actions=window if n=='木窗' else door)
if existing('农田/农田'): meshes['农田']=existing('农田/农田')
# 再导入基础组件时保留已经追加的陈设。
manager=existing('玩家建筑管理器')
if manager:
    for m in u.get_default_object(manager.generated_class()).get_editor_property('parts'):
        if m:meshes.setdefault(m.get_name(),m)
blueprint('玩家建筑管理器',u.LxPlayerBuilding,parts=list(meshes.values()),panels=panels)
assert E.save_directory(root,only_if_is_dirty=False)

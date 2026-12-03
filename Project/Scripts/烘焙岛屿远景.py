"""在主关卡中从已摆放的地形和装饰烘焙四座岛的静态远景。"""
import json
import math
from collections import defaultdict

ROOT = '/Game/关卡内容V1/关卡'
MAP = ROOT + '/主关卡'
OUTPUT = ROOT + '/岛屿远景'
LANDSCAPES = {
    '主城岛': '主关卡',
    '水磨村镇岛': 'Stylized_Village_Summer_Landscape',
    '五生境岛': 'M_5_Bioms_Showcase',
    '风格化森林岛': 'M_StylizedForestLandscape_Showcase',
}
PROXY_TAG = '岛屿远景.'
V = unreal.Vector
L = unreal.LinearColor
actors_api = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_api = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
asset_api = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
land_api = unreal.get_editor_subsystem(unreal.LandscapeEditorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
assert world.get_path_name().split('.')[0] == MAP, '请先打开主关卡'
actors = actors_api.get_all_level_actors()
landscapes = {a.get_path_name().split('.')[0].rsplit('/', 1)[1]: a for a in actors if isinstance(a, unreal.Landscape)}
assert all(p in landscapes for p in LANDSCAPES.values()), '请先显示所有岛屿的地形子关卡'

def capture_terrain(land, cx, cy, top, extent_x, extent_y):
    """由地形材质的基础色生成远景颜色，保留道路和生境的色块。"""
    width = 512
    height = max(32, round(width * extent_x / extent_y))
    target = unreal.RenderingLibrary.create_render_target2d(world, width, height, unreal.TextureRenderTargetFormat.RTF_RGBA16F)
    capture = actors_api.spawn_actor_from_class(unreal.SceneCapture2D, V(cx, cy, top + 150000), unreal.Rotator(pitch=-90), True)
    try:
        comp = capture.get_editor_property('capture_component2d')
        comp.set_editor_properties({
            'capture_every_frame': False, 'capture_on_movement': False,
            'projection_type': unreal.CameraProjectionMode.ORTHOGRAPHIC, 'ortho_width': extent_y,
            'texture_target': target, 'capture_source': unreal.SceneCaptureSource.SCS_BASE_COLOR,
            'primitive_render_mode': unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST,
        })
        comp.show_only_actor_components(land)
        comp.capture_scene()
        pixels = unreal.RenderingLibrary.read_render_target_raw(world, target, False)
        return pixels, width, height
    finally:
        actors_api.destroy_actor(capture)

def terrain_mesh(land, pivot):
    """沿原地形分块采样，同时保留被删除地形块留下的外边界。"""
    components = land.get_components_by_class(unreal.LandscapeComponent)
    sections = [(c.get_editor_property('section_base_x'), c.get_editor_property('section_base_y')) for c in components]
    q = land.get_editor_property('component_size_quads')
    rect = land_api.get_landscape_resolution(land)
    heights = land_api.get_heightmap_data(land, '')
    origin = land.get_actor_location()
    scale = land.get_actor_scale3d()
    assert abs(land.get_actor_rotation().yaw) < 0.01
    min_x, min_y = min(x for x,y in sections), min(y for x,y in sections)
    x0, y0 = origin.x + min_x * scale.x, origin.y + min_y * scale.y
    ex, ey = (rect.x - 1) * scale.x, (rect.y - 1) * scale.y
    center, bounds = land.get_actor_bounds(False)
    pixels, width, height = capture_terrain(land, x0 + ex/2, y0 + ey/2, center.z+bounds.z, ex, ey)
    vertices, colors, triangles = [], [], []
    indices = {}
    divisions = max(4, math.ceil(q / (8 if len(components) < 60 else 15)))
    offsets = [round(q * i / divisions) for i in range(divisions+1)]
    def sample(x, y):
        """读取并缓存网格交点，让相邻地形块共用顶点。"""
        key = (x,y)
        if key in indices:
            return indices[key]
        ix, iy = x-min_x, y-min_y
        z = heights[iy*rect.x+ix]
        px = min(width-1, int(iy/(rect.y-1)*width))
        py = min(height-1, int((1-ix/(rect.x-1))*height))
        color = pixels[py*width+px]
        if color.r + color.g + color.b < 0.012:
            color = L(0.19, 0.27, 0.09) if z > 180 else L(0.19, 0.23, 0.18)
        shade = 1.06
        if 0 < ix < rect.x-1 and 0 < iy < rect.y-1:
            dx = (heights[iy*rect.x+ix+1]-heights[iy*rect.x+ix-1])/(2*scale.x)
            dy = (heights[(iy+1)*rect.x+ix]-heights[(iy-1)*rect.x+ix])/(2*scale.y)
            if abs(dx)+abs(dy)<8:
                shade = 0.72 + 0.34*max(0,(0.85+0.38*dx-0.30*dy)/math.sqrt(1+dx*dx+dy*dy))
        color = L(min(1,color.r*shade), min(1,color.g*shade), min(1,color.b*shade))
        index = len(vertices)
        indices[key] = index
        vertices.append(V(origin.x+x*scale.x-pivot.x,origin.y+y*scale.y-pivot.y,z-pivot.z))
        colors.append(color)
        return index
    for sx, sy in sorted(sections):
        grid = [[sample(sx+x,sy+y) for x in offsets] for y in offsets]
        for j in range(divisions):
            for i in range(divisions):
                a,b,c,d = grid[j][i],grid[j][i+1],grid[j+1][i+1],grid[j+1][i]
                triangles.extend((unreal.IntVector(a,c,b),unreal.IntVector(a,d,c)))
    mesh = unreal.DynamicMesh()
    buffers = unreal.GeometryScriptSimpleMeshBuffers()
    buffers.set_editor_properties({'vertices':vertices,'triangles':triangles,'vertex_colors':colors})
    mesh.append_buffers_to_mesh(buffers)
    return mesh

def classify(a):
    """归属由已存在的关卡包和持久关卡文件夹定义。"""
    package = a.get_path_name().split('.')[0].rsplit('/',1)[1]
    if package.startswith('Stylized_Village_Summer'):
        return '水磨村镇岛'
    if package != '主关卡':
        return next((k for k,p in LANDSCAPES.items() if package == p), None)
    if a.get_class().get_name() == 'BP_FX_RectLight_C':
        return '主城岛'
    folders = str(a.get_folder_path()).split('/')
    return next((folder for folder in folders if folder in LANDSCAPES), None)

def palette(mesh, label):
    """用静态顶点色烘焙装饰，避免原材质的时间节点与风摆。"""
    key = (mesh.get_name()+' '+label).lower()
    if any(s in key for s in ('roof','瓦')):
        return L(.32,.115,.068)
    if any(s in key for s in ('tree','pine','bush','foliage','spruce','植被','树','叶')):
        return L(.10,.24,.068)
    if any(s in key for s in ('cliff','rock','stone','岩','崖','壁')):
        return L(.28,.29,.26)
    if any(s in key for s in ('house','building','windmill','watermill','wall','柱','房')):
        return L(.54,.44,.31)
    if any(s in key for s in ('wood','bridge','fence','木','桥')):
        return L(.25,.15,.085)
    return L(.34,.27,.18)

def decorations(island, mesh, pivot):
    """按地面网格挑选最显著的装饰，合并最低源 LOD 并限制三角面。"""
    candidates = defaultdict(list)
    reference = landscapes[LANDSCAPES[island]]
    span = max(reference.get_actor_bounds(False)[1].x, reference.get_actor_bounds(False)[1].y)
    cell = max(900.0,span/23)
    for a in actors:
        if classify(a)!=island or str(a.get_folder_path()).startswith('岛屿远景'):
            continue
        label = a.get_actor_label()
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            static_mesh = c.get_editor_property('static_mesh')
            if not static_mesh or c.get_editor_property('hidden_in_game') or not c.get_editor_property('visible'):
                continue
            name = static_mesh.get_name().lower()
            if any(word in name for word in ('water','ocean','cloud','fog','fx_','plane','grass','grassblade','waterfall')) and 'watermill' not in name:
                continue
            box = static_mesh.get_bounding_box()
            extent = box.max-box.min
            if max(extent.x,extent.y,extent.z) < 110:
                continue
            is_instanced = isinstance(c, unreal.InstancedStaticMeshComponent)
            count = c.get_instance_count() if is_instanced else 1
            for i in range(count):
                t = c.get_instance_transform(i,True) if is_instanced else c.get_world_transform()
                x,y,z = abs(t.scale3d.x)*extent.x, abs(t.scale3d.y)*extent.y, abs(t.scale3d.z)*extent.z
                size = max(x,y,z)
                if size < 140:
                    continue
                position = t.translation
                priority = size * (2 if '浮岛岩壁' in label else 1)
                candidates[(math.floor(position.x/cell),math.floor(position.y/cell))].append((priority,static_mesh,t,label))
    selected = []
    for bucket in candidates.values():
        selected.extend(sorted(bucket,key=lambda row:row[0], reverse=True)[:3])
    selected.sort(key=lambda row:row[0], reverse=True)
    model_cache, groups = {}, defaultdict(list)
    selected = selected[:240]
    for size, asset, transform, label in selected:
        color = palette(asset,label)
        cache_key = (asset.get_path_name(),color.r,color.g,color.b)
        groups[cache_key].append(transform)
        if cache_key in model_cache:
            continue
        temp = unreal.DynamicMesh()
        lod = unreal.GeometryScriptMeshReadLOD()
        lod.set_editor_properties({'lod_type':unreal.GeometryScriptLODType.RENDER_DATA,'lod_index':max(0,asset.get_num_lods()-1)})
        _, outcome = unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(asset,temp,unreal.GeometryScriptCopyMeshFromAssetOptions(),lod)
        if outcome != unreal.GeometryScriptOutcomePins.SUCCESS or temp.get_triangle_count()==0:
            model_cache[cache_key] = None
            continue
        budget = 100 if size < 900 else 180
        if temp.get_triangle_count()>budget:
            temp.apply_simplify_to_triangle_count(budget,unreal.GeometryScriptSimplifyMeshOptions())
        for material_id in range(1,temp.get_max_material_id()[0]+1):
            temp.remap_material_i_ds(material_id,0)
        temp.set_mesh_constant_vertex_color(color,unreal.GeometryScriptColorFlags(),True)
        model_cache[cache_key] = temp
    to_local = unreal.Transform()
    to_local.set_editor_property('translation', V(-pivot.x,-pivot.y,-pivot.z))
    for key, transforms in groups.items():
        if model_cache[key]:
            mesh.append_mesh_transformed(model_cache[key],transforms,to_local,False,True)
    return len(selected)

def material(rebuild=False):
    """生成只读取顶点颜色的无光照材质。"""
    path = OUTPUT+'/远景材质'
    mat = asset_api.load_asset(path) if asset_api.does_asset_exist(path) else None
    if mat and not rebuild:
        return mat
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    if not mat:
        mat = tools.create_asset('远景材质',OUTPUT,unreal.Material,unreal.MaterialFactoryNew())
    mat.set_editor_property('shading_model',unreal.MaterialShadingModel.MSM_UNLIT)
    edit = unreal.MaterialEditingLibrary
    if rebuild:
        edit.delete_all_material_expressions(mat)
    def node(node_type, x, y):
        """在材质图中创建一个表达式节点。"""
        return edit.create_material_expression(mat,node_type,x,y)
    def connect(source, target, pin):
        """连接固定光照节点并检查输入名称。"""
        assert edit.connect_material_expressions(source,'',target,pin)
    color = node(unreal.MaterialExpressionVertexColor,-340,-160)
    normal = node(unreal.MaterialExpressionPixelNormalWS,-970,80)
    light = node(unreal.MaterialExpressionConstant3Vector,-970,210)
    light.set_editor_property('constant',L(-0.52,-0.44,0.73))
    direction = node(unreal.MaterialExpressionDotProduct,-750,100)
    connect(normal,direction,'A')
    connect(light,direction,'B')
    lambert = node(unreal.MaterialExpressionSaturate,-560,100)
    connect(direction,lambert,'')
    scale = node(unreal.MaterialExpressionMultiply,-380,100)
    scale.set_editor_property('const_b',0.42)
    connect(lambert,scale,'A')
    ambient = node(unreal.MaterialExpressionAdd,-200,100)
    ambient.set_editor_property('const_b',0.76)
    connect(scale,ambient,'A')
    shaded = node(unreal.MaterialExpressionMultiply,10,-80)
    connect(color,shaded,'A')
    connect(ambient,shaded,'B')
    assert edit.connect_material_property(shaded,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert not edit.recompile_material(mat)
    assert asset_api.save_loaded_asset(mat,False)
    return mat

async def bake(names):
    """构建代理资产并在持久关卡放置，成功后仅保存主关卡。"""
    assert level_api.set_current_level_by_name('主关卡')
    mat = material()
    result = []
    for name in names:
        land = landscapes[LANDSCAPES[name]]
        center, _ = land.get_actor_bounds(False)
        mesh = terrain_mesh(land,center)
        terrain_count = mesh.get_triangle_count()
        count = decorations(name,mesh,center)
        assert mesh.get_triangle_count()>terrain_count>0
        asset_path = OUTPUT+'/'+name
        options = unreal.GeometryScriptCreateNewStaticMeshAssetOptions()
        options.set_editor_properties({'enable_collision':False,'enable_nanite':False,'enable_recompute_normals':True})
        asset = asset_api.load_asset(asset_path) if asset_api.does_asset_exist(asset_path) else None
        if asset:
            copy = unreal.GeometryScriptCopyMeshToAssetOptions()
            copy.set_editor_properties({'enable_recompute_normals':True,'replace_materials':True,'new_materials':[mat]})
            _, outcome = unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh,asset,copy,unreal.GeometryScriptMeshWriteLOD())
        else:
            asset, outcome = unreal.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(mesh,asset_path,options)
        assert outcome == unreal.GeometryScriptOutcomePins.SUCCESS and asset, name
        asset.set_material(0,mat)
        assert asset_api.save_loaded_asset(asset,False)
        matches = [a for a in actors if PROXY_TAG + name in list(map(str,a.tags))]
        assert len(matches) <= 1
        actor = matches[0] if matches else actors_api.spawn_actor_from_class(unreal.StaticMeshActor,center)
        actor.set_actor_location(center,False,False)
        actor.set_actor_label(name+'远景')
        actor.set_folder_path('岛屿远景')
        actor.set_editor_property('tags',[PROXY_TAG+name])
        actor.set_actor_hidden_in_game(True)
        comp = actor.static_mesh_component
        comp.set_static_mesh(asset)
        comp.set_collision_profile_name('NoCollision')
        comp.set_editor_properties({'visible':False,'cast_shadow':False,'affect_distance_field_lighting':False,'visible_in_ray_tracing':False,'receives_decals':False})
        result.append((name,terrain_count,count,mesh.get_triangle_count()))
        await asyncio.sleep(0)
    for source in actors:
        name = classify(source)
        if name and source.get_path_name().split('.')[0] == MAP and source.get_outer() == landscapes[LANDSCAPES['主城岛']].get_outer():
            tags = list(map(str,source.tags))
            tag = '岛屿细节.' + name
            if tag not in tags:
                source.modify()
                source.set_editor_property('tags',tags+[tag])
    assert level_api.save_current_level()
    return result

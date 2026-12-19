"""在主关卡中，从已加载的静态景观重新生成独立的景观地表编辑层。"""

import math
import unreal as u


def 刷新景观地表():
    """按白桦树冠、花簇和林缘小景的世界坐标重算覆盖；不写基础地形或手刷层。"""
    ed = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    world = ed.get_editor_world()
    if not world or world.get_path_name() != "/Game/项目内容/关卡/勇者大陆地图.勇者大陆地图" or ed.get_game_world():
        raise RuntimeError("请在主关卡编辑状态刷新景观地表。")
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    partition = u.WorldPartitionBlueprintLibrary
    def 是景观(label, folder):
        """识别本次管理的景观及用于计算权重的组件拥有者。"""
        return (folder.startswith("大陆风物/随机景观试验区") or label in ("缓坡白桦林", "海湾花田") or
                ("林缘菌环/" in folder and label.endswith("树桩")) or
                ("橡树苔石/" in folder and "橡树" in label))
    loaded = {a.get_editor_property("actor_guid") for a in actors.get_all_level_actors()}
    pending = [d.guid for d in (partition.get_actor_descs() or []) if d.guid not in loaded and
               (是景观(str(d.label), str(d.folder_path)) or
                (d.native_class and d.native_class.get_name() in ("LandscapeStreamingProxy", "MeadowRegion", "MeadowBirchGrove", "MeadowFlowerField", "MeadowOakRocks", "MeadowMushroomRing")))]
    try:
        if pending:
            partition.load_actors(pending)
        aa = actors.get_all_level_actors()
        land = next(a for a in aa if a.get_actor_label() == "大陆基础地形")
        sub = u.get_editor_subsystem(u.LandscapeEditorSubsystem)
        layers = ["林下草地", "花田草地", "林间疏地", "林下落叶"]
        if any(not sub.get_target_layer_info(land, n) for n in layers):
            raise RuntimeError("大陆材质未登记完整的景观目标图层。")
        res = sub.get_landscape_resolution(land)
        origin = land.get_loaded_bounds().min
        dx = land.get_actor_scale3d().x / 100.0
        dy = land.get_actor_scale3d().y / 100.0
        ox, oy = origin.x / 100.0, origin.y / 100.0
        fields = [{} for _ in layers]

        def 平滑(t):
            """把边缘权重平滑地衰减到零。"""
            t = max(0.0, min(1.0, t))
            return t*t*(3.0-2.0*t)

        def 笔触(field, pos, inner, outer, strength):
            """在有限范围内按水平距离写入软边权重，长度单位为米。"""
            x, y = pos.x / 100.0, pos.y / 100.0
            for j in range(max(0, math.floor((y-outer-oy)/dy)), min(res.y, math.ceil((y+outer-oy)/dy)+1)):
                for i in range(max(0, math.floor((x-outer-ox)/dx)), min(res.x, math.ceil((x+outer-ox)/dx)+1)):
                    d = math.hypot(ox+i*dx-x, oy+j*dy-y)
                    w = round(255*strength*平滑((outer-d)/(outer-inner)))
                    if w:
                        k = j*res.x+i
                        field[k] = max(field.get(k, 0), w)

        for a in aa:
            name, folder = a.get_actor_label(), str(a.get_folder_path())
            pcg = isinstance(a, u.MeadowRegion)
            if not pcg and not 是景观(name, folder):
                continue
            # 试验区按景观标签识别，保留原样板的旧名称映射。
            kind = next((str(t).split("=", 1)[1] for t in a.get_editor_property("tags") if str(t).startswith("景观类型=")), "")
            if pcg:
                kind = next((label for cls, label in ((u.MeadowBirchGrove,"白桦林"), (u.MeadowFlowerField,"花田"), (u.MeadowOakRocks,"橡树苔石"), (u.MeadowMushroomRing,"林缘菌环")) if isinstance(a, cls)), kind)
            if name in ("缓坡白桦林", "海湾花田") or kind in ("白桦林", "花田"):
                forest = name == "缓坡白桦林" or kind == "白桦林"
                for c in a.get_components_by_class(u.InstancedStaticMeshComponent):
                    if not c.static_mesh:
                        continue
                    if pcg and not c.static_mesh.get_name().startswith("SM_BirchTree_" if forest else "SM_Flower_"):
                        continue
                    for i in range(c.get_instance_count()):
                        t = c.get_instance_transform(i, True)
                        if forest:
                            radius = c.static_mesh.get_bounds().box_extent.x * t.scale3d.x / 100.0
                            笔触(fields[0], t.translation, radius+1.00, radius+8.00, .98)
                            # 冠下落叶按实际树位形成软边斑块，树间保留草土。
                            variation = .66 + .26*math.sin(t.translation.x*.0013 + t.translation.y*.00083)
                            笔触(fields[3], t.translation, radius+1.00, radius+5.00, variation)
                        else:
                            笔触(fields[1], t.translation, 2.00, 6.50, .97)
                if forest:
                    transform = a.get_actor_transform()
                    radius = max(0, int(a.get_editor_property("length_meters")*.46)) if pcg else 43
                    for i in range(-radius, radius+1, 2):
                        q = transform.transform_location(u.Vector(100*i, (250*math.sin(i*.14) if pcg else 500*math.sin(i*.085)), 0))
                        half = a.get_editor_property("path_half_width") if isinstance(a,u.MeadowBirchGrove) else 2.70
                        笔触(fields[2], q, max(0.0,half-1.20), half+2.30, .90)
            elif "林缘菌环/" in folder or kind == "林缘菌环":
                笔触(fields[2], a.get_actor_location(), 2.00, 9.50, .78)
            elif kind == "橡树苔石":
                for c in a.get_components_by_class(u.InstancedStaticMeshComponent):
                    if not c.static_mesh or "OakTree" not in c.static_mesh.get_name():
                        continue
                    for i in range(c.get_instance_count()):
                        q = c.get_instance_transform(i, True).translation
                        笔触(fields[0], q, 2.50, 10.00, .85)
                        笔触(fields[3], q, 2.50, 8.50, .76)
            elif "橡树苔石/" in folder:
                笔触(fields[0], a.get_actor_location(), 2.50, 10.00, .85)
                笔触(fields[3], a.get_actor_location(), 2.50, 8.50, .76)
        layer = "景观地表联动"
        if layer not in [str(n) for n in sub.get_edit_layer_names(land)]:
            sub.create_edit_layer(land, layer)
        if sub.is_edit_layer_locked(land, layer):
            raise RuntimeError("景观地表联动层已锁定。")
        for name, field in zip(layers, fields):
            weights = u.Array(float)
            weights.resize(res.x*res.y)
            for k, value in field.items():
                weights[k] = value/255.0
            sub.set_weightmap_data(land, layer, name, weights)
            del weights
        return dict(zip(layers, map(len, fields)))
    finally:
        if pending:
            partition.unload_actors(pending)


if __name__ == "__main__":
    u.log(str(刷新景观地表()))

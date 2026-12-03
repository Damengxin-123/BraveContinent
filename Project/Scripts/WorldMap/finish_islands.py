"""保存近海群岛试玩落点、潮水材质和景物可视距离。"""
from pathlib import Path
import json
import unreal as u

def setup():
    """只调整新海岛的景物和巡游入口，原大陆和原远景不参与修改。"""
    engine=u.get_editor_subsystem(u.UnrealEditorSubsystem)
    world=engine.get_editor_world()
    assert world and world.get_name()=='勇者大陆地图' and not engine.get_game_world()
    roots='/Game/项目内容/勇者大陆/'
    rock=u.load_asset(roots+'大世界/岩层')
    sea_mat=u.load_asset(roots+'群岛/群岛海面')
    assert rock and sea_mat
    lib=u.WorldPartitionBlueprintLibrary
    lib.load_actors([d.guid for d in lib.get_actor_descs() if str(d.label).startswith('岛') and d.native_class.get_name()=='Actor'])
    actors=u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors()
    sea=next(o for o in actors if o.get_actor_label()=='外海与河湖')
    sea.modify()
    sea.static_mesh_component.modify()
    sea.static_mesh_component.set_material(0,sea_mat)
    route=next(o for o in actors if isinstance(o,u.ValleyRoute))
    path=Path(__file__).resolve().parents[2]/'Saved/Islands/stops.json'
    stops=json.loads(path.read_text(encoding='utf-8-sig'))
    route.modify()
    route.set_editor_property('island_names',[s['name'] for s in stops])
    route.set_editor_property('island_angles',[s['yaw'] for s in stops])
    route.set_editor_property('landings',list(route.get_editor_property('landings'))[:5]+[u.Vector(s['x'],s['y'],s['z']) for s in stops])
    n=0
    for actor in actors:
        if not actor.get_actor_label().startswith('岛'): continue
        for comp in actor.get_components_by_class(u.HierarchicalInstancedStaticMeshComponent):
            sm=comp.static_mesh
            if not sm: continue
            name=sm.get_name().lower()
            if 'rock' in name or 'tree' in name or 'bush' in name or 'grass' in name or 'flower' in name:
                actor.modify()
                comp.modify()
                if 'rock' in name:
                    # 岸边礁石共用自然灰岩，避免源资产的蓝紫色与海湾用色冲突。
                    for i in range(comp.get_num_materials()): comp.set_material(i,rock)
                    comp.set_cull_distances(90000,125000)
                elif 'tree' in name: comp.set_cull_distances(120000,155000)
                else:
                    comp.set_cull_distances(11000,15000)
                    comp.set_collision_profile_name('NoCollision')
                n+=1
    assert u.get_editor_subsystem(u.LevelEditorSubsystem).save_current_level()
    return n

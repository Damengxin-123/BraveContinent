"""独立地图的局部布景与试玩入口。"""
import json
from pathlib import Path
import unreal as u
from collections import defaultdict

def setup():
    """布置港城市民、试玩旅人，补植海湾的小树林。"""
    w=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name()=='/Game/项目内容/关卡/勇者大陆地图.勇者大陆地图'
    a=u.get_editor_subsystem(u.EditorActorSubsystem)
    labels={o.get_actor_label():o for o in a.get_all_level_actors()}
    cfg=w.get_world_settings()
    cfg.modify()
    mode=u.EditorAssetLibrary.load_blueprint_class('/Game/项目内容/测试资产/架构测试/系统/动作试验模式')
    hero=u.EditorAssetLibrary.load_blueprint_class('/Game/项目内容/测试资产/架构测试/角色/测试旅人')
    assert mode and hero
    cfg.set_editor_property('default_game_mode',mode)
    if '试玩旅人' not in labels:
        p=a.spawn_actor_from_class(hero,u.Vector(-5000,-52500,722),u.Rotator(yaw=-90))
        p.set_actor_label('试玩旅人')
        p.set_folder_path('白石城')
        p.set_editor_property('tags', ['动作试验玩家'])
    citizen='平民诺兰特/Stylized_NPC_-_Peasant_Nolant__DEMO_/Peasant_Nolant_Free_Version_'
    choices=[('奇幻男女/Models/SKM_StylizedFemale','奇幻男女/Animation/Female/MF_Idle'),
             ('奇幻男女/Models/SKM_StylizedMale','奇幻男女/Animation/Male/MM_Idle'),
             ('行会法师/Meshes/WizardSM','行会法师/Animations/Idle01Anim'),
             (citizen,citizen+'metarig_Idle')]
    residents=[('果商',3,-12,10,0),('花商',0,12,-10,180),('盐商',1,12,10,180),('粮商',3,-12,-10,0),
               ('顾客',1,-9,10,175),('学徒',0,3.6,7,-34),('行会法师',2,4.75,6.3,148),('旅客',0,9,9,10),
               ('水手',1,-2.5,-34,86),('海员',3,-2.1,-32.7,-103),('市民',0,-4,-62,-70),
               ('骑士',1,4.3,48,91),('行商',3,3.8,49.6,-70)]
    for i,(title,k,x,y,yaw) in enumerate(residents):
        if title in labels: continue
        sm,idle=[u.load_asset('/Game/FAB资产/NPC/'+path) for path in choices[k]]
        actor=a.spawn_actor_from_class(u.SkeletalMeshActor,u.Vector((x-50)*100,(y-550)*100,609),u.Rotator(yaw=yaw-90))
        actor.set_actor_label(title)
        actor.set_folder_path('白石城/居民')
        sc=actor.get_component_by_class(u.SkeletalMeshComponent)
        sc.set_skeletal_mesh_asset(sm)
        sc.override_animation_data(idle,True,True,(i%4)*.21,1.)
        sc.set_collision_profile_name('NoCollision')
    rock=u.load_asset('/Game/项目内容/勇者大陆/岩层')
    trees=defaultdict(list)
    for label,o in labels.items():
        for c in o.get_components_by_class(u.HierarchicalInstancedStaticMeshComponent):
            mesh=c.get_editor_property('static_mesh')
            if label.startswith('山石') and c.get_material(0)!=rock:
                o.modify()
                for i in range(c.get_num_materials()): c.set_material(i,rock)
            if label.startswith('白石') and mesh.get_num_triangles(0)>300000:
                # 精细公建保留行走碰撞，避免向导航系统导出大量三角形。
                o.modify()
                c.modify()
                c.set_editor_property('can_ever_affect_navigation',False)
            if label.startswith('林木'):
                trees[mesh.get_name()].append((c,o.get_actor_location()))
    if '海湾林' not in [str(s) for s in cfg.tags]:
        groups=defaultdict(list)
        src=Path(__file__).resolve().parents[2]/'Saved/WorldBuild/grove.json'
        for name,x,y,z,size,yaw in json.loads(src.read_text(encoding='utf-8-sig')):
            comp,_=min(trees[name],key=lambda item:(item[1].x-x*100)**2+(item[1].y-y*100)**2)
            groups[comp].append(u.Transform(u.Vector(x*100,y*100,z*100),u.Rotator(yaw=yaw),u.Vector(size,size,size)))
        for c,rows in groups.items():
            c.get_owner().modify()
            c.modify()
            c.add_instances(rows,False,True,False)
        cfg.set_editor_property('tags',list(cfg.tags)+['海湾林'])
    a.set_selected_level_actors([])
    return u.get_editor_subsystem(u.LevelEditorSubsystem).save_current_level()

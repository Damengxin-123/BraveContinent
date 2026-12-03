"""白石城的晴日环境。只适用于独立的勇者大陆地图。"""
import unreal as u

def setup():
    """放置海洋、灯光、天空、空气透视与出生点。"""
    w=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name()=='/Game/项目内容/关卡/勇者大陆地图.勇者大陆地图'
    actors=u.get_editor_subsystem(u.EditorActorSubsystem)
    existing={a.get_actor_label():a for a in actors.get_all_level_actors()}

    def spawn(cls,label,xyz=(0,0,0),yaw=0,pitch=0):
        """复用同名场景对象，米制位置在此换算为引擎单位。"""
        p=u.Vector(*[v*100 for v in xyz])
        r=u.Rotator(pitch=pitch,yaw=yaw,roll=0)
        actor=existing.get(label)
        if actor is None:
            actor=actors.spawn_actor_from_class(cls,p,r)
            actor.set_actor_label(label)
            actor.set_folder_path('海洋与天空' if cls!=u.PlayerStart else '白石城')
        actor.modify()
        actor.set_actor_location(p,False,False)
        actor.set_actor_rotation(r,False)
        return actor

    sea=spawn(u.StaticMeshActor,'外海与河湖',(1408,2304,0))
    sc=sea.static_mesh_component
    sc.set_static_mesh(u.load_asset('/Engine/BasicShapes/Plane'))
    sc.set_material(0,u.load_asset('/Game/项目内容/勇者大陆/碧海'))
    sc.set_collision_profile_name('NoCollision')
    sc.set_editor_property('cast_shadow',False)
    sea.set_actor_scale3d(u.Vector(96000,96000,96000))

    spawn(u.SkyAtmosphere,'晴空')
    spawn(u.VolumetricCloud,'海上云层')
    sun=spawn(u.DirectionalLight,'午前日光',(0,0,300),52,-47).get_editor_property('directional_light_component')
    sun.set_mobility(u.ComponentMobility.MOVABLE)
    sun.set_editor_property('atmosphere_sun_light',True)
    sun.set_editor_property('intensity',4.9)
    sun.set_editor_property('use_temperature',True)
    sun.set_editor_property('temperature',5670.0)
    sky=spawn(u.SkyLight,'天光',(0,0,350)).get_editor_property('light_component')
    sky.set_mobility(u.ComponentMobility.MOVABLE)
    sky.set_editor_property('real_time_capture',True)
    sky.set_editor_property('intensity',1.6)
    fog=spawn(u.ExponentialHeightFog,'海雾').get_component_by_class(u.ExponentialHeightFogComponent)
    fog.set_editor_property('fog_density',.0012)
    fog.set_editor_property('fog_height_falloff',.14)
    fog.set_editor_property('start_distance',10000.0)
    pp=spawn(u.PostProcessVolume,'日光色调')
    pp.set_editor_property('unbound',True)
    settings=pp.get_editor_property('settings')
    for k,v in [('auto_exposure_min_brightness',.8),('auto_exposure_max_brightness',.8),
                ('auto_exposure_bias',.0),('bloom_intensity',.14),('motion_blur_amount',0.0)]:
        settings.set_editor_property('override_'+k,True)
        settings.set_editor_property(k,v)
    pp.set_editor_property('settings',settings)
    spawn(u.PlayerStart,'港城出生点',(-50,-525,7.22),-90)
    actors.set_selected_level_actors([])
    return u.get_editor_subsystem(u.LevelEditorSubsystem).save_current_level()

"""通过编辑器接口安装扩建大陆的材质；原地图的旧材质保持不变。"""
import unreal as u
import surface
from pathlib import Path

DEST='/Game/项目内容/勇者大陆/大世界'

def setup(wide=False):
    """为新大陆准备区域图集和单通道路面距离场。"""
    surface.ROOT=DEST
    surface.SRC=Path(__file__).resolve().parents[2]/'Saved'/('WideWorld' if wide else 'Continent30')
    atlas=surface.texture('continent.png','山海' if wide else '地貌',True)
    lanes=surface.texture('roads.png','山路' if wide else '驿道',False)
    lanes.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_GRAYSCALE)
    lanes.set_editor_property('srgb',False)
    for axis in ('address_x','address_y'):
        lanes.set_editor_property(axis,u.TextureAddress.TA_CLAMP)
    # 距离场采用世界坐标采样，避免大尺度地形被误判只需最低分辨率。
    lanes.set_editor_property('never_stream',True)
    atlas.set_editor_property('never_stream',True)
    for tex in (lanes,atlas):
        assert u.EditorAssetLibrary.save_loaded_asset(tex,False)

def make(names,wide=False):
    """按材质分别编辑，允许独立重做需要调整的部分。"""
    surface.ROOT=DEST
    return [surface.material(name,True,wide) for name in names]

def sky():
    """将外海的中心移到新大陆中心，同时保留适度的远景空气透视。"""
    a=u.get_editor_subsystem(u.EditorActorSubsystem)
    w=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    assert w.get_name()=='勇者大陆地图'
    objects={o.get_actor_label():o for o in a.get_all_level_actors()}
    sea=objects['外海与河湖']
    sea.modify()
    sea.static_mesh_component.set_material(0,u.load_asset(DEST+'/碧海'))
    wide='大陆宽版' in [str(tag) for tag in w.get_world_settings().tags]
    sea.set_actor_location(u.Vector(268800 if wide else 396800,1446400,0),False,False)
    # 宽图有更多可登临的高峰，将海面外边缘推至海雾中，避免在高处看见切边。
    sea_span=900000 if wide else 140000
    sea.set_actor_scale3d(u.Vector(sea_span,sea_span,sea_span))
    objects['海雾'].modify()
    fog=objects['海雾'].get_component_by_class(u.ExponentialHeightFogComponent)
    fog.set_editor_property('fog_density',.00040)
    objects['晴空'].modify()
    atmosphere=objects['晴空'].get_component_by_class(u.SkyAtmosphereComponent)
    # 5.9 的公开反射字段名保留了 Pespective 这一拼写。
    atmosphere.set_editor_property('aerial_pespective_view_distance_scale',.55)
    return u.get_editor_subsystem(u.LevelEditorSubsystem).save_current_level()

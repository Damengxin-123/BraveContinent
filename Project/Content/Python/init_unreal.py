"""进入勇者大陆主关卡时，加载原生地形、城市和林木近景。"""
import unreal


# 当前主城模型、由距离切换隐藏的对象，以及上次检查后的累计秒数。
_city_models = []
_distance_hidden = set()
_elapsed = 0.00


def update_city_preview(delta_seconds):
    """远城替身完全显示后收起街区实体，镜头返回时优先恢复可编辑模型。"""
    global _elapsed
    _elapsed += delta_seconds
    if _elapsed < 0.25 or not _city_models:
        return
    _elapsed = 0.00
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    if editor.get_game_world():
        return
    view = editor.get_level_viewport_camera_info()
    if not view:
        return
    eye = view[0]
    for actor in _city_models:
        if not unreal.SystemLibrary.is_valid(actor):
            continue
        center, extent = actor.get_actor_bounds(False)
        gap = abs(eye.x-center.x)-extent.x, abs(eye.y-center.y)-extent.y, abs(eye.z-center.z)-extent.z
        distance_sq = sum(max(0.00, axis)**2 for axis in gap)
        # 材质远景最晚在 1635.00 米完全显示，留出重叠和往返缓冲。
        if distance_sq > 166000.00**2 and not actor.is_temporarily_hidden_in_editor():
            actor.set_is_temporarily_hidden_in_editor(True)
            _distance_hidden.add(actor)
        elif distance_sq < 164000.00**2 and actor in _distance_hidden:
            actor.set_is_temporarily_hidden_in_editor(False)
            _distance_hidden.discard(actor)


def load_continent_ground(filename="", as_template=False):
    """按关卡和对象类型加载编辑用近景，世界分区负责随关卡释放加载引用。"""
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    world = editor.get_editor_world() if editor else None
    _city_models.clear()
    for actor in _distance_hidden:
        if unreal.SystemLibrary.is_valid(actor):
            actor.set_is_temporarily_hidden_in_editor(False)
    _distance_hidden.clear()
    if as_template or not world or world.get_path_name() != "/Game/项目内容/关卡/勇者大陆地图.勇者大陆地图":
        return
    covers = {"山脚晶洞覆土", "雪谷星殿覆土", "北岭泉洞覆土", "东台泉洞覆土"}
    partition = unreal.WorldPartitionBlueprintLibrary
    actors = partition.get_actor_descs() or []
    def is_near_scenery(actor):
        """识别城市实体和含树木的近景分块，按原绘制距离与远景衔接。"""
        folder = str(actor.folder_path)
        label = str(actor.label)
        return (
            folder.startswith("白石城/")
            or folder in {"大陆风物/林木", "大陆风物/西岬植被/近景"}
            or (folder == "海岸/碎岛" and label.startswith("碎岛风松"))
            or (folder.startswith("海岸/群岛/风物/") and "·草丛·" not in label)
        )

    ids = [
        actor.guid for actor in actors if actor.native_class and
        (actor.native_class.get_name() == "LandscapeStreamingProxy" or
         (actor.native_class.get_name() == "StaticMeshActor" and str(actor.label) in covers) or is_near_scenery(actor))
    ]
    if ids:
        partition.load_actors(ids)
        loaded = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        _city_models.extend(a for a in loaded if str(a.get_folder_path()) == "白石城/城区建筑与道路")


if "-run=" not in unreal.SystemLibrary.get_command_line().lower():
    level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if level_editor:
        level_editor.on_map_opened.add_callable_unique(load_continent_ground)
        load_continent_ground()
        _preview_tick = unreal.register_slate_post_tick_callback(update_city_preview)


if "-run=" not in unreal.SystemLibrary.get_command_line().lower():
    import bc_pcg_tools
    bc_pcg_tools.安装菜单()

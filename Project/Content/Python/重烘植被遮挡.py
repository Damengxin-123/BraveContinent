"""在主关卡执行本脚本，重新烘焙静态遮挡后恢复世界分区的加载状态。"""

import unreal


def bake_grass_cover():
    """临时加载主关卡的场景几何，烘焙草、花和疏林共用的落点排除范围。"""
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    world = editor.get_editor_world()
    if not world or world.get_path_name() != "/Game/项目内容/关卡/勇者大陆地图.勇者大陆地图":
        raise RuntimeError("请先打开勇者大陆地图。")
    if editor.get_game_world():
        raise RuntimeError("请在编辑状态下烘焙。")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    partition = unreal.WorldPartitionBlueprintLibrary
    loaded = {actor.get_editor_property("actor_guid") for actor in actors.get_all_level_actors()}
    descriptions = partition.get_actor_descs() or []
    excluded = {"WorldPartitionHLOD", "PointLight", "LxAISpawnPointActor", "InstancedFoliageActor"}
    pending = [
        desc.guid for desc in descriptions
        if desc.guid not in loaded and desc.native_class
        and desc.native_class.get_name() not in excluded
        and not str(desc.folder_path).startswith(("野外裂境", "大陆远景", "海洋与天空"))
    ]
    try:
        if pending:
            partition.load_actors(pending)
        unreal.SystemLibrary.execute_console_command(world, "TerrainGrassCover.Bake")
    finally:
        if pending:
            partition.unload_actors(pending)


if __name__ == "__main__":
    bake_grass_cover()

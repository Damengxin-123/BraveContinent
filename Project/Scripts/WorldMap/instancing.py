"""只复制缺少实例用途标记的材质和相关实例，保留原工程资产。"""
from pathlib import Path
import hashlib
import unreal as u

def apply():
    """为新关卡单独覆写不支持实例化的材质槽。"""
    w=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name()=='/Game/项目内容/关卡/勇者大陆地图.勇者大陆地图'
    root='/Game/项目内容/勇者大陆/城镇材质/'
    flagged=set((Path(__file__).resolve().parents[2]/'Saved/WorldBuild/fixmats.txt').read_text(encoding='utf-8-sig').splitlines())
    cache={}
    lib=u.EditorAssetLibrary

    def prepare(m):
        """保留材质实例参数并递归替换父材质。"""
        if not m: return m
        key=m.get_path_name()
        if key in cache: return cache[key]
        old=m.get_editor_property('parent') if isinstance(m,u.MaterialInstanceConstant) else None
        parent=prepare(old)
        result=m
        if key in flagged or old!=parent:
            dest=root+m.get_name()+'_'+hashlib.sha1(key.encode()).hexdigest()[:5]
            if lib.does_asset_exist(dest):
                result=u.load_asset(dest)
            else:
                result=lib.duplicate_asset(key,dest)
                if parent:
                    u.MaterialEditingLibrary.set_material_instance_parent(result,parent)
                else:
                    result.set_editor_property('used_with_instanced_static_meshes',True)
                assert lib.save_loaded_asset(result,False)
        cache[key]=result
        return result

    count=0
    actors=u.get_editor_subsystem(u.EditorActorSubsystem)
    for a in actors.get_all_level_actors():
        for c in a.get_components_by_class(u.HierarchicalInstancedStaticMeshComponent):
            for i in range(c.get_num_materials()):
                old=c.get_material(i)
                new=prepare(old)
                if new!=old:
                    a.modify()
                    c.modify()
                    c.set_material(i,new)
                    count+=1
    assert u.get_editor_subsystem(u.LevelEditorSubsystem).save_current_level()
    return count

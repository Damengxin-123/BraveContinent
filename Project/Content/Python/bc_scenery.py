"""白石城草坡景观编辑器。布局由 C++ 根据种子生成，地面与目标图层使用官方编辑器接口。"""
import importlib
import math
import os
import random
import re
import struct
import unreal as u

# 本批工具只改带有专属标记的对象，预设名称与位置相互独立。
TAG = "草甸试验区生成"
FOLDER = "大陆风物/随机景观试验区"
ROOT = "/Game/ANGRY_MESH/StylizedPack_MeadowEnvironment/Meshes/"
SLOTS = [("白桦林", 60.00)]*2 + [("花田", 43.00)] + [("橡树苔石", 14.00)]*3 + [("林缘菌环", 6.00)]*4
PARENTS = {6:0, 7:0, 8:1, 9:1}
LABELS = ["西坡桦林","东坡桦林","坡间花田","橡石甲","橡石乙","橡石丙","西林菌环甲","西林菌环乙","东林菌环甲","东林菌环乙"]
# 暂存原有脏包、场景包等本次编辑状态，避免顺带保存无关修改。
_before = None
_touched = set()
_assets = {}


def _dirty():
    """取得编辑器内所有尚未保存的包。"""
    s=u.EditorLoadingAndSavingUtils
    return list(s.get_dirty_map_packages())+list(s.get_dirty_content_packages())


def _tags(a):
    """读取景观对象标记。"""
    return list(map(str,a.get_editor_property("tags")))


def _value(tags,key,default=None):
    """解析带前缀的场景标记。"""
    return next((v[len(key):] for v in tags if v.startswith(key)),default)


def _mesh(path):
    """复用同一份草甸网格资产。"""
    if path not in _assets:
        _assets[path]=u.EditorAssetLibrary.load_asset(ROOT+path)
    if not _assets[path]:
        raise RuntimeError("缺少景观网格 "+path)
    return _assets[path]


def _parts(a):
    """按静态网格返回当前景观组的实例组件。"""
    return {s.static_mesh.get_path_name():s for s in a.get_components_by_class(u.HierarchicalInstancedStaticMeshComponent) if s.static_mesh}


def _install(es,a,slot,site,seed,buckets,region):
    """原地复用实例组件和父对象；不重建静态网格资产。"""
    x,y,z,yaw=site
    esub=u.get_engine_subsystem(u.SubobjectDataSubsystem)
    if a is None:
        a=es.spawn_actor_from_class(u.StaticMeshActor,u.Vector(x*100,y*100,z*100))
        a.set_actor_label(LABELS[slot]);a.set_folder_path(FOLDER)
    a.modify()
    a.set_actor_location_and_rotation(u.Vector(x*100,y*100,z*100),u.Rotator(yaw=yaw),False,True)
    tags=[t for t in _tags(a) if not t.startswith(("景观类型=","景观种子=","占地半径米=","景观点位=","所属树林=","生成范围="))]
    tags += [TAG,"景观类型="+SLOTS[slot][0],"景观点位="+str(slot),"景观种子="+str(seed),"占地半径米=%.2f"%SLOTS[slot][1],"生成范围=%.2f,%.2f,%.2f"%region]
    if slot in PARENTS:tags.append("所属树林="+str(PARENTS[slot]))
    a.set_editor_property("tags",list(dict.fromkeys(tags)))
    handle=esub.k2_gather_subobject_data_for_instance(a)[0]
    old=_parts(a)
    for c in old.values():
        c.modify();c.clear_instances()
    for path,ts in buckets.items():
        me=_mesh(path);c=old.get(me.get_path_name())
        if not c:
            h,err=esub.add_new_subobject(u.AddNewSubobjectParams(parent_handle=handle,new_class=u.HierarchicalInstancedStaticMeshComponent))
            c=u.SubobjectDataBlueprintFunctionLibrary.get_object(u.SubobjectDataBlueprintFunctionLibrary.get_data(h))
            if not c:raise RuntimeError(str(err))
            c.set_static_mesh(me)
        if path.startswith(("Flowers/","Mushrooms/")):c.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        c.add_instances(ts,False,True,False)
        if c.get_instance_count()!=len(ts):raise RuntimeError("实例数量不符")
    _touched.add(a.get_package().get_path_name())
    return a


def run(action="generate",seed=609317,cx=1120.00,cy=-2230.00,half=235.00):
    """生成、局部重抽、切换锁定，或刷新并保存试验区。坐标和范围使用米。"""
    global _before
    ed=u.get_editor_subsystem(u.UnrealEditorSubsystem);es=u.get_editor_subsystem(u.EditorActorSubsystem)
    w=ed.get_editor_world()
    if not w or w.get_path_name()!="/Game/项目内容/关卡/勇者大陆地图.勇者大陆地图" or ed.get_game_world():
        raise RuntimeError("请在勇者大陆主关卡的编辑状态操作。")
    if action not in ("generate","reroll","lock","save"):raise ValueError(action)
    previous={p.get_path_name() for p in _dirty()}
    if _before is None:_before=previous.copy()
    wp=u.WorldPartitionBlueprintLibrary
    aa=es.get_all_level_actors();loaded={a.get_editor_property("actor_guid") for a in aa}
    desc=wp.get_actor_descs() or []
    ids=[d.guid for d in desc if d.guid not in loaded and (str(d.folder_path).startswith((FOLDER,"大陆风物/随机景观","大陆风物/橡树苔石")) or (d.native_class and d.native_class.get_name()=="LandscapeStreamingProxy"))]
    if ids:wp.load_actors(ids)
    aa=es.get_all_level_actors()
    land=next(a for a in aa if a.get_actor_label()=="大陆基础地形")
    groups={int(_value(_tags(a),"景观点位=")):a for a in aa if TAG in _tags(a)}
    selected={i for i,a in groups.items() if a in es.get_selected_level_actors()}
    if action=="save":
        if not groups:raise RuntimeError("请先生成试验区。")
        result=importlib.import_module("刷新景观地表").刷新景观地表()
        lp={a.get_package().get_path_name() for a in aa if isinstance(a,u.LandscapeProxy)}
        gp={a.get_package().get_path_name() for a in groups.values()}
        ps=[p for p in _dirty() if p.get_path_name() in gp or p.get_path_name() in _touched or (p.get_path_name() in lp and p.get_path_name() not in _before)]
        if ps and not u.EditorLoadingAndSavingUtils.save_packages(ps,True):raise RuntimeError("保存失败")
        _touched.clear();_before=None
        return result
    if action=="lock":
        if not selected:raise RuntimeError("请在场景大纲中选中一个或多个试验区景观。")
        with u.ScopedEditorTransaction("切换景观锁定"):
            for i in selected:
                a=groups[i];a.modify();t=_tags(a);key="景观锁定"
                a.set_editor_property("tags",[x for x in t if x!=key] if key in t else t+[key])
                _touched.add(a.get_package().get_path_name())
        return
    if action=="reroll" and not selected:raise RuntimeError("请先选中试验区中的景观。")
    locked={i for i,a in groups.items() if "景观锁定" in _tags(a)}
    locked.update(PARENTS[i] for i in list(locked) if i in PARENTS)
    change=(set(range(len(SLOTS))) if action=="generate" else selected)-locked
    change.update(k for k,parent in PARENTS.items() if parent in change and k not in locked)
    if not change:return "选中的景观已锁定"
    sub=u.get_editor_subsystem(u.LandscapeEditorSubsystem);r=sub.get_landscape_resolution(land);b=land.get_loaded_bounds().min
    step=land.get_actor_scale3d().x/100.0;ox,oy=b.x/100,b.y/100
    h=sub.get_heightmap_data(land,"Layer");mud=sub.get_weightmap_data(land,"","泥径");sand=sub.get_weightmap_data(land,"","沙岸")
    if half<=0 or not (ox<cx-half and cx+half<ox+(r.x-1)*step and oy<cy-half and cy+half<oy+(r.y-1)*step):raise ValueError("生成范围必须在大陆地形内。")
    def sample(x,y):
        """双线性采样地表高度，并检测相邻顶点上的手刷道路和沙岸。"""
        fx=(x-ox)/step;fy=(y-oy)/step;i=int(fx)+r.x*int(fy);a=fx%1;b1=fy%1
        ids=(i,i+1,i+r.x,i+r.x+1)
        return (sum(h[k]*v for k,v in zip(ids,[(1-a)*(1-b1),a*(1-b1),(1-a)*b1,a*b1]))/100,max(max(mud[k],sand[k]) for k in ids))
    root=u.Paths.convert_relative_path_to_full(u.Paths.project_plugins_dir())
    with open(os.path.join(root,"TerrainSurface/Resources/GrassCover.bin"),"rb") as f:data=f.read()
    if data[:4]!=b"GCV1" or len(data)!=8+24*int.from_bytes(data[4:8],"little"):raise RuntimeError("地表遮挡烘焙数据无效。")
    rect=[(l,t,u1,b1) for l,t,u1,b1,_,__ in struct.iter_unpack("<iiiiff",data[8:]) if u1>cx-half-20 and l<cx+half+20 and b1>cy-half-20 and t<cy+half+20]
    # 再检查活动道路样条和运行中编辑的房屋，不以道路中心代替道路占地。
    roads=[]
    for a in aa:
        if "Road" in a.get_class().get_name() or "道路" in a.get_actor_label():
            for sp in a.get_components_by_class(u.SplineComponent):
                length=sp.get_spline_length()
                for j in range(math.ceil(length/400)+1):
                    q=sp.get_location_at_distance_along_spline(min(length,400*j),u.SplineCoordinateSpace.WORLD)
                    if abs(q.x/100-cx)<half+35 and abs(q.y/100-cy)<half+35:roads.append((q.x/100,q.y/100))
        if "Building" in a.get_class().get_name() or a.actor_has_tag("地形草禁种"):
            p,e=a.get_actor_bounds(False)
            if abs(p.x/100-cx)<half+e.x/100 and abs(p.y/100-cy)<half+e.y/100:
                rect.append(((p.x-e.x)/100,(p.y-e.y)/100,(p.x+e.x)/100,(p.y+e.y)/100))
    reserve=[]
    for a in aa:
        if TAG in _tags(a):continue
        folder=str(a.get_folder_path());name=a.get_actor_label()
        if name in ("缓坡白桦林","海湾花田") or folder.startswith("大陆风物/橡树苔石") or "林缘菌环/" in folder:
            q=a.get_actor_location();reserve.append((q.x/100,q.y/100,{"缓坡白桦林":60,"海湾花田":43}.get(name,7)))
    sites={i:(a.get_actor_location().x/100,a.get_actor_location().y/100,a.get_actor_location().z/100,a.get_actor_rotation().yaw) for i,a in groups.items() if i not in change}
    prepared={};trees={};seeds={}
    def ground(x,y,z):
        """逐实例射线核对裸地命中，排除道路、房屋和过陡表面。"""
        hit=u.SystemLibrary.line_trace_single(w,u.Vector(x*100,y*100,(z+30)*100),u.Vector(x*100,y*100,(z-6)*100),u.TraceTypeQuery.TRACE_TYPE_QUERY1,True,ignore,u.DrawDebugTrace.NONE,True)
        txt=hit.export_text() if hit else ""
        if "LandscapeHeightfieldCollisionComponent" not in txt:return None
        nz=float(re.search(r"ImpactNormal=\([^)]*Z=([-\d.]+)",txt)[1])
        return float(re.search(r"ImpactPoint=\([^)]*Z=([-\d.]+)",txt)[1])/100 if nz>.91 else None
    ignore=list(groups.values())
    for i in sorted(change):
        kind,rad=SLOTS[i];parent=PARENTS.get(i)
        seed_i=((int(_value(_tags(groups[i]),"景观种子=",str(seed)))+7919) if action=="reroll" and i in groups else int(seed)+1009*i)&0x7fffffff
        seeds[i]=seed_i;rng=random.Random(seed_i)
        layout=u.MeadowSceneryLayout.make_layout(kind,seed_i)
        for attempt in range(900):
            yaw=rng.uniform(-180,180)
            if parent is None:
                if half<=rad+5:raise ValueError("生成范围小于景观占地。")
                x=cx+rng.uniform(-half+rad,half-rad);y=cy+rng.uniform(-half+rad,half-rad)
            else:
                if parent not in sites:raise RuntimeError("菌环缺少所属白桦林。")
                px,py,_,facing=sites[parent];ang=rng.uniform(0,math.tau)
                lx=46*math.cos(ang)*rng.uniform(.91,1.05);ly=34*math.sin(ang)*rng.uniform(.91,1.06)
                if abs(ly-5*math.sin(lx*.085))<12:continue
                cs=math.cos(math.radians(facing));sn=math.sin(math.radians(facing))
                x=px+lx*cs-ly*sn;y=py+lx*sn+ly*cs
                if parent not in trees:
                    trees[parent]=[(t.translation.x/100,t.translation.y/100) for c in _parts(groups[parent]).values() for j in range(c.get_instance_count()) for t in [c.get_instance_transform(j,True)]]
                if min((math.hypot(x-a,y-b) for a,b in trees[parent]),default=99)<5.3:continue
            z,_=sample(x,y)
            if not 5.00<z<220.00 or min((math.hypot(max(l-x,0,x-u1),max(t-y,0,y-b1)) for l,t,u1,b1 in rect),default=9999)<rad+7:continue
            if any(math.hypot(x-a,y-b)<rad+15 for a,b in roads):continue
            if any(math.hypot(x-a,y-b)<rad+s+5 for a,b,s in reserve):continue
            if any(math.hypot(x-q[0],y-q[1])<rad+SLOTS[j][1]+(5 if parent is not None else 12) for j,q in sites.items() if j!=parent):continue
            off=range(-int(rad),int(rad)+1,6)
            if any(sample(x+a,y+b)[0]<4.5 or sample(x+a,y+b)[1]>.07 or math.hypot(sample(x+a+2,y+b)[0]-sample(x+a-2,y+b)[0],sample(x+a,y+b+2)[0]-sample(x+a,y+b-2)[0])>1.45 for a in off for b in off if a*a+b*b<=rad*rad):continue
            cs=math.cos(math.radians(yaw));sn=math.sin(math.radians(yaw));batch={};treepts=[];num=0
            for item in layout:
                path=item.mesh;q=item.offset;xx=x+q.x*cs-q.y*sn;yy=y+q.x*sn+q.y*cs;zz,_=sample(xx,yy)
                zz=ground(xx,yy,zz)
                if zz is None:continue
                mesh=_mesh(path);bounds=mesh.get_bounds();sc=item.scale;rot=yaw+item.yaw;pitch=0
                bottom=bounds.origin.z-bounds.box_extent.z
                sink=6 if path.startswith("Trees/") else min(36,bounds.box_extent.z*.32) if path.startswith("Rocks/") else 7 if path.startswith("Props/") else 1.5
                if "/SM_Log_" in path:
                    dl=bounds.box_extent.x*sc*.008
                    ex=math.cos(math.radians(rot))*dl;ey=math.sin(math.radians(rot))*dl
                    l=ground(xx-ex,yy-ey,zz);r1=ground(xx+ex,yy+ey,zz)
                    if l is None or r1 is None:continue
                    pitch=math.degrees(math.atan2(r1-l,2*dl));zz=(r1+l)*.5
                tr=u.Transform(location=u.Vector(xx*100,yy*100,zz*100-(bottom+sink)*sc),rotation=u.Rotator(yaw=rot,pitch=pitch),scale=u.Vector(sc,sc,sc))
                batch.setdefault(path,[]).append(tr);num+=1
                if kind=="白桦林":treepts.append((xx,yy))
            if num<(len(layout) if kind in ("林缘菌环","橡树苔石") else len(layout)*.97):continue
            sites[i]=(x,y,z,yaw);prepared[i]=batch
            if kind=="白桦林":trees[i]=treepts
            break
        else:raise RuntimeError("没有找到满足净空和坡度的完整落点："+LABELS[i]+"。原景观未动，请扩大范围或换一个中心。")
    with u.ScopedEditorTransaction("生成草坡景观"):
        for i in sorted(prepared):
            groups[i]=_install(es,groups.get(i),i,sites[i],seeds[i],prepared[i],(cx,cy,half))
    for p in _dirty():
        if p.get_path_name() not in previous and "/__ExternalObjects__/" in p.get_path_name():_touched.add(p.get_path_name())
    return {LABELS[i]:(round(sites[i][0],2),round(sites[i][1],2),sum(map(len,b.values()))) for i,b in prepared.items()}

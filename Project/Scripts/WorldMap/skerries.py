"""在右湾岛岸与白石城沿海驿道外布置小岛。只输出局部地形及其观看、岸距和通航数据。"""
import json
import math
from pathlib import Path

import numpy as np
from shapely import LineString,Point,Polygon,STRtree,points


SAVED=Path(__file__).resolve().parents[2]/"Saved"
OUT,ISLES,WIDE=SAVED/"Skerries",SAVED/"Islands",SAVED/"WideWorld"
STEP=2.00


def read(file):
    """读取同一版本的地形、港口和道路元数据。"""
    return json.loads(file.read_text(encoding="utf-8-sig"))


def curve(a,b,x):
    """在两端以水平切线衔接。"""
    t=np.clip((x-a)/(b-a),0,1)
    return t*t*(3-2*t)


def zval(data,x0,y0,step,x,y):
    """读取地形三角面上的真实标高，范围外返回海床。"""
    u=(np.asarray(x)-x0)/step;v=(np.asarray(y)-y0)/step
    i=np.floor(u).astype(int).clip(0,data.shape[1]-2)
    j=np.floor(v).astype(int).clip(0,data.shape[0]-2)
    a,b=(u-i).clip(0,1),(v-j).clip(0,1)
    z=data[j,i]*(1-np.maximum(a,b))+data[j+1,i+1]*np.minimum(a,b)
    z+=data[j,i+1]*np.maximum(a-b,0)+data[j+1,i]*np.maximum(b-a,0)
    return np.where((u>=0)&(u<data.shape[1]-1)&(v>=0)&(v<data.shape[0]-1),z,-55.)


def build_terrain(shape,length,width,top,style,angle,seed):
    """围绕实际不规则岸线建立不同的滩面、成层岩、双峰草丘与水下基座。"""
    from shapely import contains_xy
    cx,cy=shape.centroid.coords[0]
    a,b,c,d=shape.bounds
    x0,y0=np.floor((np.array([a,b])-92)/STEP)*STEP
    xs=np.arange(x0,c+94,STEP,dtype='f')[None,:]
    ys=np.arange(y0,d+94,STEP,dtype='f')[:,None]
    rim=np.full((ys.size,xs.size),1e7,'f')
    ring=list(shape.exterior.coords)
    for (u,v),(p,q) in zip(ring,ring[1:]):
        x=xs-u;y=ys-v;dx,dy=p-u,q-v
        t=np.clip((x*dx+y*dy)/max(1e-8,dx*dx+dy*dy),0,1)
        np.minimum(rim,(x-t*dx)**2+(y-t*dy)**2,out=rim)
    dist=np.where(contains_xy(shape,xs,ys),np.sqrt(rim),-np.sqrt(rim))
    ct,st=math.cos(angle),math.sin(angle)
    u=((xs-cx)*ct+(ys-cy)*st)*2/length
    v=(-(xs-cx)*st+(ys-cy)*ct)*2/width
    rng=np.random.default_rng(seed)
    sh=rng.uniform(-.36,.36); bend=rng.uniform(-.34,.34)
    x=u+0.09*np.sin(3*v+sh)
    y=v-sh-bend*np.cos(2.9*u)
    def dome(x0,y0,rx,ry):
        """山体由偏移山肩、低鞍部及次峰相接构成。"""
        return np.exp(-((x-x0)/rx)**2-((y-y0)/ry)**2)
    shelf=np.sin(x*7.3+y*10.8+1.5*np.sin(x*2.8+seed))*.045
    if style=="绿屿":
        hills=.15+.73*dome(-.25,.12,.52,.69)+.62*dome(.48,-.15,.39,.56)+shelf*.27
        f=curve(0,max(8,width*.29),dist)
    elif style=="砾滩":
        hills=.26+.65*dome(.38,-.23,.49,.65)+.30*dome(-.45,.14,.53,.62)+shelf*.20
        f=curve(0,max(7,width*.44),dist)**.81
    elif style=="层岩":
        ribs=.12*np.sin(4.2*x+8.0*y+.46*np.sin(4*x))
        hills=.27+.85*dome(.29,-.23,.60,.52)+.45*dome(-.43,.27,.36,.43)+ribs+shelf*.70
        f=curve(0,max(5,width*.30),dist*(1+.48*np.tanh(y+.20)))**.65
    else:
        hills=.25+.65*dome(-.34,.17,.48,.43)+.70*dome(.40,-.18,.43,.38)+shelf*1.40
        f=curve(0,max(5,width*.32),dist)**.74
    rough=np.maximum(0,hills)*f
    relief=rough*top/max(.01,rough.max())
    # 岸边正负斜率平稳衔接，外圈进入深海；网格裁至 -12 米后也不会露边。
    depth=np.maximum(-dist,0)
    bottom=-np.minimum(41,depth*(.20+.13*curve(2,30,depth))+.0019*depth**2)
    h=np.where(dist>=0,relief,bottom).astype("<f4")
    assert max(h[[0,-1],:].max(),h[:,[0,-1]].max())<-32.0
    return float(x0),float(y0),h


def coast_shape(center,length,width,angle,style,seed):
    """在主轴上生成弯曲海岬和有缺口的岛岸，保持每座岛为独立陆块。"""
    rng=np.random.default_rng(seed);p=rng.uniform(0,2*np.pi,9)
    a=np.linspace(0,2*np.pi,128,endpoint=False)
    r=1+.18*np.cos(3*a+p[0])+.135*np.cos(2*a+p[1])+.067*np.sin(5*a+p[2])
    r+=.048*np.cos(7*a+p[3])+.029*np.sin(11*a+p[4])
    if style=="层岩" or style=="潮礁":
        r+=.060*np.sin(4*a+p[5])+.024*np.sin(13*a+p[6])
    u,v=r*np.cos(a),r*np.sin(a)
    v+=.15*np.sin(3.2*u+p[7]) + rng.uniform(-.34,.34)*u*u
    u=length*((u-u.min())/np.ptp(u)-.5)
    v=width*((v-v.min())/np.ptp(v)-.5)
    ca,sa=np.cos(angle),np.sin(angle)
    return Polygon(np.column_stack((center[0]+ca*u-sa*v,center[1]+sa*u+ca*v)))


# 地点、岸线里程分数、离岸、长、宽、峰高、地貌。局部群落间留空以显露海域尺度。
BAY_PLANS=[
 ("双岬岛","南岬潮坪",[("潮舌屿",.064,97,135,60,13.7,"绿屿"),("灰脊礁",.077,154,68,26,6.4,"层岩"),("小瓷礁",.086,87,31,15,3.8,"潮礁")]),
 ("双岬岛","东岬外海",[("桨叶屿",.413,154,108,44,12.2,"层岩"),("碎银礁",.431,82,39,18,4.0,"潮礁")]),
 ("双岬岛","背风北岸",[("青禾屿",.769,135,151,65,22.5,"绿屿"),("雁足礁",.783,169,56,24,7.8,"层岩"),("浅盘屿",.796,103,77,35,6.3,"砾滩")]),
 ("望潮岛","望潮南岬",[("斑鳍礁",.191,103,91,31,9.1,"层岩"),("银梭屿",.216,165,62,26,5.4,"砾滩")]),
 ("望潮岛","望潮北滩",[("落帆礁",.669,93,64,25,7.3,"层岩"),("弯月滩",.713,143,121,43,7.0,"砾滩")]),
 ("白帆岛","白帆西岸",[("矶松屿",.186,145,105,48,17.6,"绿屿"),("泥螺礁",.219,107,43,19,4.4,"潮礁"),("折羽礁",.267,119,85,30,8.4,"层岩")])]

# 大道位置是沿现有路线的实际距离，单位米。第一段在白石栈桥东面，末段位于东林海角。
ROAD_PLANS=[
 (1,"栈桥东侧",[("看潮屿",218,124,109,54,13.4,"绿屿"),("蚌脊礁",299,129,46,19,4.9,"潮礁")]),
 (20,"东门海曲",[("水燕屿",150,129,78,30,6.9,"砾滩"),("乌羽礁",247,83,44,18,4.7,"层岩"),("铜背屿",379,156,94,43,11.8,"层岩")]),
 (20,"浅浪滩",[("白芽礁",623,81,37,17,3.6,"潮礁"),("双线屿",739,148,115,43,9.5,"砾滩"),("苍砾礁",856,122,58,26,6.9,"层岩")]),
 (20,"东林入口",[("海雀屿",1110,133,153,62,18.9,"绿屿"),("燕卵礁",1293,90,53,27,5.3,"潮礁")]),
 (21,"灯湾东道",[("灰舟礁",2545,126,116,44,10.5,"层岩"),("缟滩屿",2638,175,63,28,6.3,"砾滩")]),
 (21,"东林海角",[("蓝脊屿",3735,143,137,51,19.7,"绿屿"),("圆帽礁",3840,159,53,30,6.0,"潮礁"),("切石礁",3970,89,76,27,8.8,"层岩")])]


def plan():
    """结合实测海岸、航线、泊位和道路，通过几何净空筛选最终布置。"""
    OUT.mkdir(exist_ok=True)
    items=read(ISLES/"islands.json")["items"]; trails=[LineString(p) for p in read(ISLES/"trails.json")]
    stops=read(ISLES/"stops.json")
    coasts={s["name"]:Polygon(s["shore"]) for s in items}
    map_h=np.load(WIDE/"height.npy",mmap_mode="r");dry=map_h>0
    coast_pts=[]
    for a in (0,1):
        j,i=np.nonzero(np.diff(dry,axis=a))
        t=map_h[j,i]/(map_h[j,i]-map_h[j+(a==0),i+(a==1)])
        coast_pts.append(np.column_stack((-10112+10*(i+t*(a==1)),-1536+10*(j+t*(a==0)))))
    xy=np.vstack(coast_pts);tree=STRtree(points(xy))
    lanes=[LineString(line) for line in read(WIDE/"roads.json")]
    baygrid=[(s,np.fromfile(ISLES/s["file"],"<f4").reshape(s["ny"],s["nx"])) for s in items if s["group"]=="右湾"]
    sections=[];entries=[];islets=[];rng=np.random.default_rng(276)
    rail=LineString([(158,-586),(268,-256)])
    # 宽版沿用扩图版原位栈道；从实际网格清单验证桥面边界和顶面标高。
    bridge_file=WIDE/"bridge.tsv"
    if not bridge_file.exists():bridge_file=SAVED/"Continent30"/"bridge.tsv"
    bridge_rows=[r.split("\t") for r in bridge_file.read_text(encoding="utf-8-sig").splitlines()
                 if r.startswith("海滨栈道\t")]
    body=max(bridge_rows,key=lambda r:float(r[6])*float(r[7]))
    x,y,z,l,w,t,yaw=map(float,body[3:10])
    axis=np.array([math.cos(math.radians(yaw)),math.sin(math.radians(yaw))])
    delta=axis*l/2;pos=np.array([x,y])
    deck=LineString([pos-delta,pos+delta]).buffer(w/2,cap_style="flat")
    deck_top=z+t/2
    nav=LineString([(-7680,10520),(-6160,10470),(-5360,10265),(-4780,9980),
                    (-3930,9840),(-3000,9970),(-1980,9830),(-1100,9630)])
    quay=[]
    with (ISLES/"life.tsv").open(encoding="utf-8-sig") as fp:
        for line in fp:
            k,m,_,x,y,z,*rest=line.split("\t")
            if "船只静态部件_船体" in m:
                quay.append(Point(float(x),float(y)))
    assert quay
    def ground(x,y):
        """读取大陆、原五座湾岛和新增岛的合成地表。"""
        val=zval(map_h,-10112,-1536,10,x,y)
        for s,h in baygrid+islets:
            if np.min(x)>s["x0"]+(s["nx"]-1)*s["step"] or np.max(x)<s["x0"]:continue
            if np.min(y)>s["y0"]+(s["ny"]-1)*s["step"] or np.max(y)<s["y0"]:continue
            val=np.maximum(val,zval(h,s["x0"],s["y0"],s["step"],x,y))
        return val

    def emit(group,cluster,anchor,bank,norm,tan,design):
        """寻找符合离岸目标的摆位，避免支礁合并、阻断栈桥和船道。"""
        name,station,gap,length,width,high,style=design
        seed=111+len(entries)*61
        angle=math.atan2(tan[1],tan[0])+rng.uniform(-.48,.48)
        if style=="砾滩":angle+=.32
        best=None
        for slide in (0,34,-39,61,-72,111,-124,169,-176):
            for offset in (gap,gap+34,gap-22,gap+59):
                cen=bank+norm*offset+tan*slide
                shape=coast_shape(cen,length,width,angle,style,seed)
                shore=shape.exterior
                if min((shape.distance(prev) for prev in sections),default=10000)<30:continue
                d=Point(cen)
                if group=="湾岛":
                    other=min(poly.distance(shape) for poly in coasts.values())
                    deep=min(q.distance(shape) for q in quay)
                    if other<34 or deep<178 or nav.distance(shape)<157:continue
                    sc=min(poly.distance(d) for poly in coasts.values())
                else:
                    # 此区靠城港外海、与河口间隔数千米。全轮廓及水下肩部均须离开原陆地。
                    coord=np.array(shore.coords)[::4]
                    near=xy[tree.nearest(points(coord))]
                    other=float(np.min(np.linalg.norm(near-coord,axis=1)))
                    if other<30 or ground(coord[:,0],coord[:,1]).max()>=-1:continue
                    if rail.distance(shape)<45 or deck.distance(shape)<40 or min(l.distance(shape) for l in lanes)<23:continue
                    sc=d.distance(Point(xy[tree.nearest(d)]))
                score=abs(sc-gap)+abs(slide)*.14+abs(offset-gap)*.105
                if best is None or score<best[0]:best=(score,cen,shape,sc,other)
        assert best is not None,name
        _,cen,shape,sc,other=best
        x0,y0,h=build_terrain(shape,length,width,high,style,angle,seed)
        j,i=np.unravel_index(h.argmax(),h.shape);f=f"skerry{len(entries)+1:02}.bin"
        h.tofile(OUT/f)
        pp=Point(cen)
        rd=min(l.distance(pp) for l in lanes)
        island_road=min(l.distance(pp) for l in trails)
        e=dict(name=name,group=group,cluster=cluster,style=style,parent=anchor,order=len(entries)+1,
               x0=x0,y0=y0,nx=h.shape[1],ny=h.shape[0],step=STEP,file=f,peak=round(float(h.max()),2),
               area=round((h>0).sum()*STEP**2/1e6,6),center=np.round(cen,2).tolist(),
               length_m=length,width_m=width,peak_xy=[x0+i*STEP,y0+j*STEP],
               coast_distance_m=round(sc,2),clear_water_m=round(other,2),
               mainland_road_distance_m=round(rd,2),island_trail_distance_m=round(island_road,2),
               road_distance_m=round(min(island_road,rd),2),
               shore=np.round(np.asarray(shape.exterior.coords)[::2],2).tolist())
        entries.append(e);sections.append(shape);islets.append((e,h))

    for parent,cluster,designs in BAY_PLANS:
        line=coasts[parent].exterior
        for d in designs:
            t=line.length*d[1]
            p=np.array(line.interpolate(t).coords[0])
            tan=np.array(line.interpolate(t+36).coords[0])-line.interpolate(t-36).coords[0]
            tan/=np.linalg.norm(tan);norm=np.array([-tan[1],tan[0]])
            if coasts[parent].contains(Point(p+norm*4)):norm*=-1
            emit("湾岛",cluster,parent,p,norm,tan,d)
    for index,cluster,designs in ROAD_PLANS:
        for d in designs:
            point=lanes[index].interpolate(d[1]);p=xy[tree.nearest(point)]
            vx=zval(map_h,-10112,-1536,10,p[0]-12,p[1])-zval(map_h,-10112,-1536,10,p[0]+12,p[1])
            vy=zval(map_h,-10112,-1536,10,p[0],p[1]-12)-zval(map_h,-10112,-1536,10,p[0],p[1]+12)
            norm=np.array([vx,vy]);norm/=np.linalg.norm(norm);tan=np.array([-norm[1],norm[0]])
            emit("大道",cluster,"大陆",p,norm,tan,d)

    # 为每座岛筛选能看见岛峰的路面或海岸点，返回地表坐标和站立观察朝向。
    def view(e):
        """检查候选点与岛峰之间的地表遮挡，优先选已有可通行的路面。"""
        ex,ey=e["peak_xy"];p=Point(ex,ey);candidates=[]
        if e["group"]=="大道":
            for k in (1,20,21):
                line=lanes[k];t=line.project(p)
                if line.distance(p)>720:continue
                for dist in np.arange(max(0,t-290),min(line.length,t+290)+1,12):
                    x,y=line.interpolate(dist).coords[0]
                    z=max(deck_top+.02 if deck.covers(Point(x,y)) else 0,float(ground(x,y)))
                    candidates.append((x,y,z,"栈桥" if rail.distance(Point(x,y))<3.65 else "大陆驿道",0))
        else:
            orig=coasts[e["parent"]];line=orig.exterior
            along=line.project(p)
            for trail in trails:
                if trail.distance(p)>1800:continue
                for dist in np.arange(0,trail.length+1,26):
                    x,y=trail.interpolate(dist).coords[0];candidates.append((x,y,float(ground(x,y)),"岛上步道",0))
            for stop in stops:
                if stop["name"]==e["parent"]:
                    candidates.append((stop["x"],stop["y"],stop["z"],"岛上停靠点",0))
            for t in np.arange(along-180,along+181,14):
                loc=np.array(line.interpolate(t%line.length).coords[0])
                tan=np.array(line.interpolate((t+10)%line.length).coords[0])-line.interpolate((t-10)%line.length).coords[0]
                norm=np.array([-tan[1],tan[0]])/np.linalg.norm(tan)
                if not orig.contains(Point(loc+norm*5)):norm*=-1
                for offset in (9,18,30,48):
                    x,y=loc+norm*offset;z=float(ground(x,y))
                    if z>=1.25:candidates.append((x,y,z,"岛岸观景位",105))
        best=None
        for x,y,z,label,penalty in candidates:
            dist=math.hypot(ex-x,ey-y)
            if dist<15:continue
            t=np.linspace(.01,.99,max(32,math.ceil(dist/4)))
            eye=z+1.70;end=e["peak"]+.13
            margin=np.min(eye+(end-eye)*t-ground(x+(ex-x)*t,y+(ey-y)*t))
            score=dist+penalty+max(0,-margin)*150+max(0,.18-margin)*18
            if best is None or score<best[0]:best=score,margin,x,y,z,label,dist
        assert best is not None,e["name"]
        _,m,x,y,z,label,dist=best
        return dict(type=label,x=round(x,2),y=round(y,2),z=round(z,2),yaw=round(math.degrees(math.atan2(ey-y,ex-x)),2),
                    distance_m=round(dist,2),visible=bool(m>=-.12),min_ray_clearance_m=round(float(m),2))
    for e in entries:e["viewpoint"]=view(e)
    vistas=[]
    for cluster in dict.fromkeys(e["cluster"] for e in entries):
        group=[e for e in entries if e["cluster"]==cluster]
        best=None
        for item in group:
            v=item["viewpoint"];x,y,z=v["x"],v["y"],v["z"]+1.70
            visible=[];angles=[]
            for e in group:
                ex,ey=e["peak_xy"];t=np.linspace(.015,.985,110)
                if np.min(z+t*(e["peak"]-z)-ground(x+(ex-x)*t,y+(ey-y)*t))<-.12:continue
                angles.append(math.atan2(ey-y,ex-x));visible.append(e["name"])
            if not angles:continue
            aim=np.angle(np.exp(1j*np.asarray(angles)).sum())
            spread=max(abs(np.angle(np.exp(1j*(a-aim)))) for a in angles)
            score=len(angles)-.74*spread
            if best is None or score>best[0]:
                best=(score,dict(cluster=cluster,type=v["type"],x=x,y=y,eye_z=round(z,2),
                                 yaw=round(math.degrees(aim),2),visible=visible,
                                 suggested_fov=round(min(120,max(64,12+2*math.degrees(spread))),2)))
        if best:vistas.append(best[1])
    (OUT/"skerries.json").write_text(json.dumps(dict(items=entries,cluster_views=vistas),ensure_ascii=False,indent=2),encoding="utf-8")
    print(f"新增 {len(entries)} 座独立近岸岛屿，地形通视 {sum(e['viewpoint']['visible'] for e in entries)} 座")


if __name__=="__main__":
    plan()

"""将近岸碎岛分块绘为独立地表图与水深图，原有大陆和群岛资料保持不变。"""

import json
import math
from pathlib import Path

import numpy as np
from PIL import Image


# 局部图块统一划分，每块在地图中覆盖 128.00 米见方。索引图不作插值。
PROJECT = Path(__file__).resolve().parents[2]
OUT = PROJECT / "Saved/Skerries"
SIZE, CELL = 4096, 128.0
FOLIAGE = "/Game/外部资产/待整理资产/Stylized_PBR_Nature/Foliage/Assets/"
ROCK = "/Game/Orasot_Bundle/Stylized_Landscape_5_Bioms/Biom_Desert/StaticMeshes/"
FLOWER = "/Game/FAB副本资产/水磨村镇/Assets/Foliage/Flowers/RosesAndDandelions/SM_Dandelion_02"


def smooth(lo,hi,x):
    """对潮湿、草皮、裸岩带做柔和过渡。"""
    a = np.clip((x-lo)/(hi-lo),0.0,1.0)
    return a*a*(3.0-2.0*a)


def wave(x,y,m,seed):
    """以世界坐标采样连续的笔触，跨图块不产生边界。"""
    rng = np.random.default_rng(seed)
    field = 0
    for i in range(4):
        a = (i + rng.uniform(0.08,0.92)) * math.pi/4
        k = math.tau/m * rng.uniform(0.66,1.15)
        field += np.sin((x*math.cos(a)+y*math.sin(a))*k+rng.uniform(0,math.tau)) * 0.39
    return field


def height(s,x,y):
    """取最高原生网格表面，严格按对角分割，与角色碰撞表面相同。"""
    h = s["data"]
    u,v = (x-s["x0"])/s["step"],(y-s["y0"])/s["step"]
    i,j = np.floor(u).astype(int).clip(0,h.shape[1]-2),np.floor(v).astype(int).clip(0,h.shape[0]-2)
    a,b = np.clip(u-i,0,1),np.clip(v-j,0,1)
    z = h[j,i]*(1-np.maximum(a,b))+h[j+1,i+1]*np.minimum(a,b)+h[j,i+1]*np.maximum(a-b,0)+h[j+1,i]*np.maximum(b-a,0)
    return np.where((u>=0)&(u<=h.shape[1]-1)&(v>=0)&(v<=h.shape[0]-1), z, -60.0)


def fetch_direction(s,land):
    """朝向较长无遮挡水面的方向视为迎浪面。全程用前一批岛屿和大陆陆点作参照。"""
    x,y=s["center"][:2]
    offsets=land-[x,y]
    lengths=np.linalg.norm(offsets,axis=1)
    near=(lengths>2)&(lengths<2100)
    offsets,lengths=offsets[near],lengths[near]
    dirs=np.column_stack((np.cos(np.arange(16)*math.tau/16),np.sin(np.arange(16)*math.tau/16)))
    openness=[]
    for ray in dirs:
        hits=(offsets@ray)>lengths*0.973
        reach=min(1900,float(lengths[hits].min()) if hits.any() else 1900)
        # 风向有主导方向，相邻小礁仍会有一致的受浪侧。
        openness.append(reach+320*float(ray@[0.67,-0.74]))
    return dirs[int(np.argmax(openness))]


def styles(s,x,y):
    """岩性与植被潜力随岛的形态、海拔、坡面朝向和遮蔽情况而变化。"""
    z = height(s,x,y)
    d = s["step"] * 0.52
    gx=(height(s,x+d,y)-height(s,x-d,y))/(2*d)
    gy=(height(s,x,y+d)-height(s,x,y-d))/(2*d)
    slope=np.hypot(gx,gy)
    wx,wy=s["wind"]
    blow=-(gx*wx+gy*wy)/(0.4+slope)
    coarse=wave(x,y,48,s["seed"])
    fine=wave(x,y,7,s["seed"]+19)
    label=s["style"]
    # 部分裸岩侵入砂面，盐碱地的植被沿凹地和缓坡不规则分布。
    shelter=smooth(0.49,-0.34,blow+0.12*coarse)
    sand=smooth(0.44,0.08,slope-0.06*coarse)*smooth(4.9,1.3,z+0.7*coarse+0.16*fine)
    sand*= (0.30+0.70*shelter) * {"绿屿":1.0,"砾滩":1.0,"层岩":0.55,"潮礁":0.47}[label]
    cover={"绿屿":0.97,"砾滩":0.48,"层岩":0.34,"潮礁":0.12}[label]
    grass=smooth(1.55,4.3,z+0.72*coarse)*smooth(0.64,0.09,slope+0.05*fine)
    grass*=cover*(0.38+0.62*shelter)*smooth(-0.91,0.47,coarse+0.36*fine+0.29)
    grass*=smooth(2.0,8.0,s["peak"])
    return z,gx,gy,slope,blow,sand,np.clip(grass,0,1),coarse,fine


def stone(s,x,y):
    """绘制从潮下岩、潮间湿带、避风砂滩到干岩和薄草皮的过渡。"""
    z,gx,gy,slope,blow,sand,grass,coarse,fine=styles(s,x,y)
    wx,wy=s["wind"]
    u=x*wx+y*wy
    v=y*wx-x*wy
    uv=wave(x,y,12,s["seed"]+11)
    grain=wave(x,y,2.9,s["seed"]+7)
    # 地质纹脉偏斜穿过顶面，风化作用会使其在迎浪处较清晰。
    tilted=z*0.61+0.11*u+0.095*v+1.20*coarse+0.34*uv
    seam=np.abs(np.sin(tilted*1.35+0.42*uv))
    dark=(1-smooth(0.025,0.22,seam))*smooth(-0.68,0.38,coarse+0.48*fine)
    salt=smooth(-0.36,0.45,coarse+0.37*uv)*smooth(-0.45,0.73,blow)
    palette={"绿屿":[159,154,135],"砾滩":[171,158,134],"层岩":[148,149,143],"潮礁":[133,140,143]}
    rgb=np.empty((*z.shape,3),np.float32)
    rgb[:]=palette[s["style"]]
    def tint(alpha,color):
        """混入 sRGB 色层，保留同一海岸线上的连续色彩。"""
        rgb[:]+=(np.asarray(color,np.float32)-rgb)*alpha[...,None]
    tint(salt*0.70,[205,195,169])
    tint(dark*(0.31+0.14*smooth(0.2,0.7,slope)),[89,95,101])
    tint(smooth(1.52,-0.62,z+0.33*fine)*0.82,[98,115,112])
    tint(smooth(0.55,-0.65,z+0.17*fine)*0.36,[82,103,94])
    tint(sand,[225,204,158])
    tint(sand*smooth(1.88,-0.36,z+0.29*uv)*0.73,[154,159,136])
    tint(grass,[118,153,84])
    tint(grass*smooth(-0.13,0.83,coarse+0.36*uv)*0.53,[86,133,84])
    # 潮上带只有零星的晒白外皮，不额外画一圈绝对水平的色带。
    tone=(coarse*3.3+fine*3.8+uv*3.0+grain*3.2)*(1-0.33*grass)
    rgb+=tone[...,None]
    return z, np.clip(rgb,0,255).astype(np.uint8)


def inputs():
    """读取正式地形、源样式与海域水面。网格边缘深度须低于可见浅滩下界。"""
    specs=json.loads((OUT/"skerries.json").read_text(encoding="utf-8-sig"))["items"]
    big=PROJECT/"Saved"
    h=np.load(big/"WideWorld/height.npy",mmap_mode="r")[::13,::13]
    j,i=np.where(h>0.5)
    surf=[np.column_stack((-10112+i*130,-1536+j*130))]
    group=big/"Islands"
    for s in json.loads((group/"islands.json").read_text(encoding="utf-8-sig"))["items"]:
        h=np.fromfile(group/s["file"],dtype="<f4").reshape(s["ny"],s["nx"])[::8,::8]
        j,i=np.where(h>0.25)
        surf.append(np.column_stack((s["x0"]+i*s["step"]*8,s["y0"]+j*s["step"]*8)))
    nearby=np.vstack(surf)
    for i,s in enumerate(specs):
        s["seed"]=215+17*i
        s["data"]=np.fromfile(OUT/s["file"],dtype="<f4").reshape(s["ny"],s["nx"])
        assert np.isfinite(s["data"]).all()
        h=s["data"]
        s["peak"]=float(h.max())
        s.setdefault("center",[s["x0"]+s["step"]*(s["nx"]-1)*0.5,
                               s["y0"]+s["step"]*(s["ny"]-1)*0.5])
        selected=next((k for k in ("绿屿","砾滩","层岩","潮礁")
                       if any(isinstance(v,str) and k in v for v in s.values())),None)
        s["style"]=selected or ("潮礁" if s["peak"]<3.4 else "绿屿" if s["peak"]>12.0 and i%3==0 else "层岩" if i%2==0 else "砾滩")
        s["wind"]=fetch_direction(s,nearby)
    return specs


def atlas(specs):
    """只给实际浅滩与周边一圈滤波填充占用图集，世界以外和空图块不受影响。"""
    cells={}
    for index,s in enumerate(specs):
        h=s["data"]
        j,i=np.where(h>-33.0)
        xx,yy=s["x0"]+s["step"]*i,s["y0"]+s["step"]*j
        # 让深水远端保留 12.00 米采样过渡，防止不同图块的低级 mip 混入相邻海域。
        for delta_x,delta_y in ((-12,-12),(-12,12),(12,-12),(12,12)):
            ix=np.floor((xx+delta_x)/CELL).astype(np.int32)
            iy=np.floor((yy+delta_y)/CELL).astype(np.int32)
            for tx,ty in {tuple(p) for p in np.unique(np.column_stack((ix,iy)),axis=0)}:
                cells.setdefault((int(tx),int(ty)),set()).add(index)
    # 至少八个保护像素，所有图块按二的幂次对齐，利于各级 mip 过滤。
    stride=256
    while (SIZE//stride)**2<len(cells):
        stride//=2
    assert stride>=64
    border=max(8,stride//16)
    inner=stride-border*2
    cols=SIZE//stride
    kx=[p[0] for p in cells]
    ky=[p[1] for p in cells]
    start=(min(kx),min(ky))
    def pot(n):
        """使引擎中索引图和图集都能按标准二次幂尺寸保存。"""
        return 1<<(n-1).bit_length()
    mapw,maph=pot(max(kx)-start[0]+1),pot(max(ky)-start[1]+1)
    lookup=np.zeros((maph,mapw,3),np.uint8)
    image=Image.new("RGBA",(SIZE,SIZE),(141,148,140,0))
    cache={}
    for n,((sx,sy),indices) in enumerate(sorted(cells.items())):
        px,py=n%cols,n//cols
        lookup[sy-start[1],sx-start[0],:2]=(px+1,py+1)
        x=sx*CELL+(np.arange(stride,dtype=np.float32)+0.5-border)*CELL/inner
        y=sy*CELL+(np.arange(stride,dtype=np.float32)+0.5-border)*CELL/inner
        z=np.full((stride,stride),-60.0,np.float32)
        chunk=np.full((stride,stride,4),(141,148,140,0),np.uint8)
        for k in indices:
            s=specs[k]
            if k not in cache:
                cache[k]=(s["x0"],s["y0"],s["x0"]+s["step"]*(s["nx"]-1),s["y0"]+s["step"]*(s["ny"]-1))
            a,b,c,d=cache[k]
            l,r=np.searchsorted(x,(a,c),"left")
            t,bt=np.searchsorted(y,(b,d),"left")
            if r<=l or bt<=t: continue
            zz,rgb=stone(s,x[None,l:r],y[t:bt,None])
            high=zz>z[t:bt,l:r]
            z[t:bt,l:r][high]=zz[high]
            chunk[t:bt,l:r,:3][high]=rgb[high]
        chunk[...,3]=np.rint(np.clip(204+z*6.375,0,255)).astype(np.uint8)
        image.paste(Image.fromarray(chunk),(px*stride,py*stride))
    chart={"origin":[start[0]*CELL,start[1]*CELL],"index":[mapw,maph],"size":SIZE,
           "cell":CELL,"stride":stride,"pad":border,"tiles":len(cells)}
    (OUT/"tiles.json").write_text(json.dumps(chart,ensure_ascii=False),encoding="utf-8")
    image.save(OUT/"碎岛图谱.png")
    Image.fromarray(lookup).save(OUT/"浅滩索引.png")
    print("局部图块",len(cells),"索引尺寸",mapw,maph,"米/纹素",round(CELL/inner,3))
    return chart


def decorate(specs):
    """岩礁以海浪冲刷的层石为主，较大海岛只长零星海岸松、低矮灌丛与黄花。"""
    rows=[]
    stats={"石":0,"松":0,"灌":0,"花":0}
    unique=set()
    for n,s in enumerate(specs):
        rng=np.random.default_rng(6730+n)
        z=s["data"]
        step=s["step"]
        area=np.count_nonzero(z>0)*step**2
        used=[]
        def place(what,model,x,y,z,w,d,h,yaw=0,pitch=0):
            """自然景物均保留原有材质，花草交给现有近距离剔除机制。"""
            prefix={"石":"碎岛岸石","松":"碎岛风松","灌":"草丛碎岛","花":"草丛碎岛"}[what]
            tag=f"{prefix}·{s['cluster']}"
            values=(x,y,z,w,d,h,yaw,pitch,0)
            unique.add(model)
            rows.append("\t".join([tag,model,"",*(f"{v:.4f}" for v in values)]))
            stats[what]+=1

        def sites(count):
            """优先在有效沙、石和土面内选取抖动采样点。"""
            j,i=np.where(z>-2.0)
            if not len(i):return np.array([]),np.array([])
            pick=rng.choice(len(i),min(len(i),count),replace=False)
            return s["x0"]+(i[pick]+rng.uniform(-0.45,0.45,len(pick)))*step,s["y0"]+(j[pick]+rng.uniform(-0.45,0.45,len(pick)))*step

        def fits(x,y,r):
            """保护岩石、树木根部的净空。"""
            return all((x-px)**2+(y-py)**2 > (rr+r)**2 for px,py,rr in used)

        # 一至数簇相互挨近的层状潮石，岩脚嵌入真实表面。
        xs,ys=sites(max(40,round(area/20)))
        zz,gx,gy,grade,wind,sand,green,c,f=styles(s,xs,ys)
        valid=(zz>-1.65)&(zz<s["peak"]*0.86+0.1)&(sand<0.50)&(grade<1.0)
        scores=wind+0.27*c+0.20*f+rng.uniform(0,0.6,len(xs))
        limit=min(18,max(1,round(area/760)))
        centers=0
        for i in np.argsort(-np.where(valid,scores,-1000)):
            if not valid[i] or centers>=limit:
                break
            x,y=xs[i],ys[i]
            if not fits(x,y,7.3):
                continue
            centers+=1
            stretches=rng.integers(2,6)
            for j in range(stretches):
                sc=rng.uniform(0.36,1.38) * (1.08 if j==0 else 0.76)
                rx,ry=x+rng.uniform(-3,3),y+rng.uniform(-3,3)
                h=float(height(s,rx,ry))
                if h<-2.80:
                    continue
                model=ROCK+("SM_Gray_Rock_2" if j%3==0 else "SM_Gray_Rock_1")
                place("石",model,rx,ry,h-0.14*sc,sc*1.36,sc*rng.uniform(0.80,1.10),
                      sc*rng.uniform(0.69,1.10),math.degrees(math.atan2(gy[i],gx[i]))+rng.uniform(-15,15),
                      math.degrees(math.atan(grade[i])))
            used.append((x,y,3.0))
        if area<700 or s["peak"]<3.8:
            continue
        xs,ys=sites(max(70,round(area/12)))
        zz,gx,gy,grade,wind,sand,green,c,f=styles(s,xs,ys)
        if area>2500 and s["peak"]>6.2 and s["style"]!="潮礁":
            allow=(zz>3.7)&(green>0.19)&(grade<0.42)
            planted=[]
            for i in np.argsort(-np.where(allow,green+rng.uniform(0,0.5,len(xs)),-10)):
                if not allow[i] or len(planted)>=min(10,max(1,round(area/1500))):break
                x,y=xs[i],ys[i]
                if not fits(x,y,3.25) or any((x-a)**2+(y-b)**2<40 for a,b in planted):
                    continue
                sc=rng.uniform(0.88,1.44)
                model=FOLIAGE+("SM_Pine_Tree_3" if rng.random()<0.7 else "SM_Pine_Tree_2")
                if model.endswith("Tree_2"):sc*=0.65
                wx,wy=s["wind"]
                place("松",model,x,y,zz[i]-0.08-0.20*grade[i],sc,sc,sc*rng.uniform(0.78,1.0),
                      math.degrees(math.atan2(wy,wx))+rng.uniform(-13,13),rng.uniform(9,17))
                planted.append((x,y))
                used.append((x,y,1.1))
        allow=(zz>2.1)&(green>0.09)&(grade<0.44)
        score=green*0.85+0.25*c+rng.uniform(0,0.95,len(xs))
        used_count=0
        for i in np.argsort(-np.where(allow,score,-10)):
            if not allow[i] or used_count>min(105,area/130):break
            x,y=xs[i],ys[i]
            if not fits(x,y,0.45):continue
            used_count+=1
            if fine_flower := (green[i]>0.23 and rng.random()<0.55):
                for j in range(rng.integers(3,9)):
                    rx,ry=x+rng.uniform(-1.3,1.3),y+rng.uniform(-1.3,1.3)
                    sc=rng.uniform(0.66,1.10)
                    place("花",FLOWER,rx,ry,float(height(s,rx,ry))-0.013,sc,sc,sc,rng.uniform(0,360))
            if not fine_flower or rng.random()<0.25:
                size=rng.uniform(0.40,0.76)
                place("灌",FOLIAGE+"SM_Bush",x,y,zz[i]-0.065,size,size,size*rng.uniform(0.60,1.00),rng.uniform(0,360))
            used.append((x,y,0.37))
    for mdl in unique:
        assert (PROJECT/"Content"/(mdl[6:]+".uasset")).is_file(),mdl
    (OUT/"decor.tsv").write_text("\n".join(rows)+"\n",encoding="utf-8-sig")
    print("碎岛自然景物",stats)


def build():
    """读取正式碎岛，生成材质输入与无需工程代码的静态景物。"""
    specs=inputs()
    atlas(specs)
    decorate(specs)


if __name__=="__main__":
    build()

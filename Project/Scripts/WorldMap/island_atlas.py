"""把近岸十一座海岛的地表底色和海底高程合并为一张 RGBA 图集，不接触大陆原图。"""
import itertools
import json
import time
from pathlib import Path

import numpy as np
from PIL import Image


# 四周护边避免相邻海区的纹理过滤混入岛岸。
OUT = Path(__file__).resolve().parents[2]/"Saved"/"Islands"
N, PAD = 4096, 24


def ease(a,b,x):
    """两端平缓过渡，可反向使用。"""
    t=np.clip((x-a)/(b-a),0,1)
    return t*t*(3-2*t)


def groups(specs):
    """挑出有效浅滩的包围盒，深于 32.00 米时原海面已经呈现最深颜色。"""
    result={}
    for item in specs:
        rows,cols=int(item["ny"]),int(item["nx"])
        h=np.fromfile(OUT/item["file"],dtype="<f4").reshape(rows,cols)
        x0,y0,step=item["x0"],item["y0"],item["step"]
        r,c=np.where(h>-32.5)
        box=np.array([x0+c.min()*step-42,y0+r.min()*step-42,
                      x0+c.max()*step+42,y0+r.max()*step+42],float)
        name=item["group"]
        if name in result:
            box[:2]=np.minimum(result[name][:2],box[:2])
            box[2:]=np.maximum(result[name][2:],box[2:])
        result[name]=box
    return result


def pack(zones):
    """尝试三个海区的次序、纵横排列与旋转，选择每米像素最多的一种。"""
    def trial(step):
        """以给定米制分辨率检查三张图能否留出护边。"""
        for order in itertools.permutations(zones):
            for turns in itertools.product((False,True),repeat=len(order)):
                sizes=[]
                for key,turn in zip(order,turns):
                    w,h=np.ceil((zones[key][2:]-zones[key][:2])/step).astype(int)+2*PAD
                    sizes.append((h,w) if turn else (w,h))
                for flip in (False,True):
                    dims=[(h,w) if flip else (w,h) for w,h in sizes]
                    for first in (1,2,3):
                        origins=[]
                        for row,yy in ((dims[:first],0),(dims[first:],max(h for w,h in dims[:first]))):
                            xx=0
                            for ww,hh in row:
                                if xx+ww>N or yy+hh>N:
                                    break
                                origins.append((yy,xx) if flip else (xx,yy))
                                xx+=ww
                        if len(origins)==len(order):
                            return {key:dict(bounds=zones[key].tolist(),rotated=turn,
                                             tile=[int(x+PAD),int(y+PAD),int(w-2*PAD),int(h-2*PAD)])
                                    for key,turn,(x,y),(w,h) in zip(order,turns,origins,sizes)}
        return None

    lo,hi=0.25,12.
    for _ in range(20):
        mid=(lo+hi)/2
        if trial(mid): hi=mid
        else: lo=mid
    return trial(hi),hi


def ground(item,xs,ys):
    """在岛屿网格内按两个三角形插值，与实际地表保持一致。"""
    h=np.fromfile(OUT/item["file"],dtype="<f4").reshape(item["ny"],item["nx"])
    u=(xs-item["x0"])/item["step"]; v=(ys-item["y0"])/item["step"]
    i,j=np.floor(u).astype(int).clip(0,h.shape[1]-2),np.floor(v).astype(int).clip(0,h.shape[0]-2)
    a,b=(u-i).clip(0,1),(v-j).clip(0,1)
    return (h[j,i]*(1-np.maximum(a,b))+h[j+1,i+1]*np.minimum(a,b)
            +h[j,i+1]*np.maximum(a-b,0)+h[j+1,i]*np.maximum(b-a,0))


def stripe_noise(x,y,scale,seed):
    """在世界坐标中叠加不同方向的笔触，岛与岛之间不重复同一斑纹。"""
    rng=np.random.default_rng(seed)
    field=0
    for i in range(5):
        angle=np.pi*(i+rng.random())/5
        wave=2*np.pi*rng.uniform(.64,1.65)/scale
        field=field+np.sin(x*(np.cos(angle)*wave)+y*(np.sin(angle)*wave)+rng.uniform(-np.pi,np.pi))
    return (field*.25).astype(np.float32)


def tile(key,cfg,items,paths):
    """在同一海区取海底与岛面的最高表面，分别绘制海草、湿滩、草地和裸岩。"""
    x0,y0,x1,y1=cfg["bounds"]
    _,_,w,h=cfg["tile"]
    if cfg["rotated"]:
        w,h=h,w
    dx,dy=(x1-x0)/w,(y1-y0)/h
    xx=x0+(np.arange(w,dtype=np.float32)+0.5)*dx
    yy=y0+(np.arange(h,dtype=np.float32)+0.5)*dy
    height=np.full((h,w),-60.,np.float32)
    for item in items:
        sx,sy,step=item["x0"],item["y0"],item["step"]
        c,e=np.searchsorted(xx,[sx,sx+step*(item["nx"]-1)])
        r,f=np.searchsorted(yy,[sy,sy+step*(item["ny"]-1)])
        if c==e or r==f:
            continue
        cell=height[r:f,c:e]
        np.maximum(cell,ground(item,xx[None,c:e],yy[r:f,None]),out=cell)
    gy,gx=np.gradient(height,dy,dx)
    slope=np.hypot(gx,gy)
    # 用分段精确距离画细路，覆盖率随纹素尺寸计算，避免道路忽粗忽细。
    dist=np.full((h,w),7.0,np.float32)
    for path in paths:
        for (ax,ay),(bx,by) in zip(path,path[1:]):
            c,e=np.searchsorted(xx,[min(ax,bx)-7,max(ax,bx)+7])
            r,f=np.searchsorted(yy,[min(ay,by)-7,max(ay,by)+7])
            if c==e or r==f:
                continue
            x,y=xx[None,c:e]-ax,yy[r:f,None]-ay
            vx,vy=bx-ax,by-ay
            t=np.clip((x*vx+y*vy)/max(.001,vx*vx+vy*vy),0,1)
            win=dist[r:f,c:e]
            np.minimum(win,np.hypot(x-vx*t,y-vy*t),out=win)
    patch=np.empty((h,w,4),np.uint8)
    seed={"右湾":30,"左下":46,"左上":62}[key]
    for r in range(0,h,128):
        sl=np.s_[r:r+128]
        x,y=xx[None,:],yy[sl,None]
        z,grade=height[sl],slope[sl]
        broad=stripe_noise(x,y,260,seed)
        tufts=stripe_noise(x,y,68,seed+1)
        small=stripe_noise(x,y,11,seed+2)
        salt=stripe_noise(x,y,32,seed+3)
        rgb=np.empty((*z.shape,3),np.float32)
        def paint(factor,color):
            """在 sRGB 底色上混入风化、植被或沉积带。"""
            rgb[:]+=(np.array(color,np.float32)-rgb)*factor[...,None]
        rgb[:]=[109,158,80]
        paint(np.clip(.45+.22*broad+.16*tufts,0,1),[173,194,102])
        grove=ease(-.36,.71,broad+.31*tufts+.006*(z-51))*ease(4,19,z)
        paint(grove*.90, [63,127,86] if key!="左上" else [55,117,88])
        rock=ease(.32,.92,grade+.095*tufts+.07*small)
        rock=np.maximum(rock,.61*ease(90,226,z+16*broad+.8*tufts))
        paint(rock,[148,148,134])
        ledge=ease(-.20,.70,.58*tufts+broad*.31+salt*.20)
        paint(rock*ledge*.40,[180,169,146])
        substrate=ease(8.20,1.20,z+1.7*broad+.58*small)*ease(.82,.30,grade)
        paint(substrate,[229,208,160] if key!="左下" else [234,207,146])
        wet=ease(2.20,-.50,z+.45*small)*substrate
        paint(wet*.72,[169,160,124])
        e=.52*max(dx,dy)
        road=ease(1.25+e,1.25-e,dist[sl]+.095*small)*ease(-.05,.35,z)
        paint(road*.91,[197,181,141])
        rgb+=(broad*5+tufts*4+small*4+salt*2)[...,None]
        patch[sl,:,:3]=rgb.clip(0,255).astype(np.uint8)
    # 碧海原始解码为 max(0,32-alpha*40)，因此沿用原有编码并把深海固定为零。
    patch[...,3]=np.rint(np.clip(204+height*6.375,0,255)).astype(np.uint8)
    return Image.fromarray(patch.transpose(1,0,2) if cfg["rotated"] else patch)


def build():
    """以最终岛形生成图集；trails.json 可在步道完成后二次补画。"""
    items=json.loads((OUT/"islands.json").read_text("utf-8-sig"))["items"]
    trail_file=OUT/"trails.json"
    paths=json.loads(trail_file.read_text("utf-8-sig")) if trail_file.exists() else []
    layout,res=pack(groups(items))
    image=Image.new("RGBA",(N,N),(172,161,131,0))
    for key,cfg in layout.items():
        art=tile(key,cfg,[i for i in items if i["group"]==key],paths)
        u,v,w,h=cfg["tile"]
        assert art.size==(w,h) and 0<u<=N-w-PAD and 0<v<=N-h-PAD
        image.paste(art,(u,v))
    # 图集原点与格子范围均记入材质映射，便于以后只重导底色。
    (OUT/"island-uv.json").write_text(json.dumps(layout,ensure_ascii=False,indent=2),encoding="utf-8")
    # 导入器偶尔会短时间打开现有文件；完整写完临时图再切换，避免读取半张图。
    file=OUT/"群岛图谱.png"
    temp=OUT/"群岛图谱.pending.png"
    image.save(temp)
    for attempt in range(30):
        try:
            temp.replace(file)
            break
        except PermissionError:
            if attempt==29:
                raise
            time.sleep(0.5)
    print(f"岛岸图集 {N} × {N}，约 {res:.2f} 米/纹素，{len(paths)} 条步道。")


if __name__=="__main__":
    build()

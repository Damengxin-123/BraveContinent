"""按参考图三个海域生成有浅水岸坡的独立可编辑海岛，高程与平面尺度均为米。"""
from pathlib import Path
import math
import json
import numpy as np
from shapely.geometry import Polygon
from shapely import contains_xy

OUT=Path(__file__).resolve().parents[2]/'Saved/Islands'
# 海域、岛名、中心、长宽、轴线偏角、山脊高度、岸线样式。
PLAN=[
 ('右湾','双岬岛',-4480,11250,3130,1780,-14,238,'cove'),
 ('右湾','望潮岛',-3180,9060,2150,1090,9,149,'blade'),
 ('右湾','白帆岛',-5630,9430,1520,940,-51,126,'fan'),
 ('右湾','外灯屿',-6710,11930,950,595,48,73,'blade'),
 ('右湾','燕尾屿',-2160,10570,510,355,62,42,'fan'),
 ('左上','青松岛',10930,22690,1650,1070,-43,163,'fan'),
 ('左上','双礁岛',10050,24630,1180,690,22,96,'cove'),
 ('左上','鹭石屿',11590,20590,990,540,56,71,'blade'),
 ('左下','金沙岛',14120,4110,1390,815,64,121,'cove'),
 ('左下','斜照岛',14590,5360,880,510,50,74,'blade'),
 ('左下','月牙屿',13460,2770,900,485,-3,51,'fan')]

OUTLINES={
 'cove':[(-1,.10),(-.83,.45),(-.56,.59),(-.63,.87),(-.36,1),(-.06,.86),(.18,.94),(.4,.72),(.71,.65),(.92,.33),(.99,.03),(.85,-.19),(.59,-.29),(.45,-.12),(.20,-.25),(.11,-.53),(.24,-.69),(.51,-.79),(.41,-.96),(.10,-.93),(-.11,-.83),(-.37,-.93),(-.47,-.69),(-.73,-.53),(-.70,-.30),(-.91,-.13)],
 'blade':[(-1,-.34),(-.74,.18),(-.49,.38),(-.32,.76),(-.09,.93),(.1,.84),(.27,.92),(.37,.60),(.72,.56),(1,.36),(.85,.06),(.57,.05),(.51,-.22),(.32,-.32),(.14,-.65),(-.13,-.75),(-.24,-.96),(-.50,-.80),(-.53,-.62),(-.79,-.64)],
 'fan':[(-1,.18),(-.83,.58),(-.61,.72),(-.52,.98),(-.31,.85),(-.21,.61),(.06,.62),(.34,.92),(.48,.87),(.60,.57),(.83,.53),(.99,.32),(.85,.04),(.51,-.08),(.39,-.46),(.16,-.77),(-.17,-.95),(-.43,-.76),(-.50,-.56),(-.76,-.51),(-.88,-.26)]}

def outline(name,l,w,a,x0,y0,idx):
    """用闭合样条作出岬、湾和岩角，按离岸方位分配不同岸线。"""
    points=np.array(OUTLINES[name],float)
    if idx%4==2: points[:,1]*=-1
    if idx%3==1: points[:,0]*=-1
    rot=np.array([[math.cos(a),math.sin(a)],[-math.sin(a),math.cos(a)]])
    points=points*np.array([l/2,w/2]) @ rot
    out=[]
    for i,p in enumerate(points):
        old,nxt,far=points[i-1],points[(i+1)%len(points)],points[(i+2)%len(points)]
        for t in np.linspace(0,1,max(3,int(np.linalg.norm(nxt-p)/28)),endpoint=False):
            s=p+(nxt-p)*t*t*(3-2*t)+.5*((nxt-old)*(1-t)-(far-p)*t)*t*(1-t)
            out.append(s+[x0,y0])
    return np.asarray(out)

def ramp(a):
    """在区间两端连续过渡。"""
    a=np.clip(a,0,1)
    return a*a*(3-2*a)

def highlands(rec,idx):
    """计算曲折海岸到山脊的连续高程，山脚偏向内湾的一侧留作易登岸的缓坡。"""
    group,name,cx,cy,l,w,deg,top,shape=rec
    a=math.radians(deg)
    shore=outline(shape,l,w,a,cx,cy,idx)
    ext=420
    x0,y0=np.floor((shore.min(0)-ext)/10).astype(int)*10
    x1,y1=np.ceil((shore.max(0)+ext)/10).astype(int)*10
    Y,X=np.mgrid[y0:y1+1:10,x0:x1+1:10]
    dx=X-cx;dy=Y-cy
    # 细小波蚀凹槽只使用有限的尺度，保留宽而平稳的着陆区。
    j=idx+1
    xx=X+12*np.sin(dy/83+dx/151+j)+4*np.sin(dx/31-dy/73)
    yy=Y+11*np.sin(dx/97+dy/166-j)+4*np.sin(dy/39+.5*j)
    mind=np.full(X.shape,1.e9)
    for b,e in zip(shore,np.roll(shore,-1,axis=0)):
        sx,sy=e-b
        t=np.clip(((xx-b[0])*sx+(yy-b[1])*sy)/max(sx*sx+sy*sy,.001),0,1)
        np.minimum(mind,(xx-b[0]-t*sx)**2+(yy-b[1]-t*sy)**2,out=mind)
    d=np.sqrt(mind)*np.where(contains_xy(Polygon(shore),xx,yy),1,-1)
    u=(dx*math.cos(a)+dy*math.sin(a))/(l*.5)
    v=(-dx*math.sin(a)+dy*math.cos(a))/(w*.5)
    relief=np.exp(-1.48*(u+.14)**2-3.8*(v-.35+.18*np.sin(2.9*u+j*.35))**2)
    relief*=.77+.23*np.cos((u+.24)*3.3+j*.49)**2
    rib=(.50*np.sin(dx/151+dy/239+j)+.28*np.sin(dy/111-dx/370)+.15*np.sin((dx+dy)/50))
    pied=top*(.14+.91*relief+rib*.054)
    p=ramp((d-9)/max(110,min(485,w*.38)))
    beach=4.2*ramp(np.maximum(d,0)/(26+6*np.cos(dy/90)))
    z=beach+p*pied
    # 迎浪一侧局部为短岩崖，其余海滩允许从海岸向岛内直接行走。
    bluff=ramp((v-.19)/.48)*ramp((.89-np.abs(u))/.34)
    z+=bluff*min(30,top*.14)*ramp((d-1)/32)
    shelf=130+45*np.sin(u*2.7+j)+22*np.cos(v*3.0)
    z=np.where(d>=0,z,-.072*np.minimum(-d,45)-51*ramp((-d-11)/shelf))
    z=z.astype('<f4')
    assert z[[0,-1],:].max()<-35 and z[:,[0,-1]].max()<-35
    f=f'isle{idx+1:02d}.bin'
    z.tofile(OUT/f)
    return dict(name=name,group=group,x0=int(x0),y0=int(y0),step=10.00,nx=int(z.shape[1]),ny=int(z.shape[0]),file=f,
        area=float((z>0).sum())*.0001,peak=round(float(z.max()),2),center=[cx,cy],shore=shore.round(2).tolist())

def build():
    """导出各岛地形，并核对露出海面的边缘位于指定海域。"""
    OUT.mkdir(parents=True,exist_ok=True)
    reg=json.loads((OUT/'registration.json').read_text(encoding='utf-8-sig'))
    groups=['左上','左下','右湾']
    items=[highlands(row,idx) for idx,row in enumerate(PLAN)]
    for row in items:
        idx=groups.index(row['group'])
        safe=Polygon(reg['rectangles'][idx]['water_safe_polygon_m'])
        p=Polygon(row['shore'])
        pts=np.column_stack([row['shore'],np.ones(len(row['shore']))])@np.asarray(reg['H']).T
        pix=pts[:,:2]/pts[:,2,None]
        bounds=[round(float(k),1) for k in [*pix.min(0),*pix.max(0)]]
        row['order']=1+sum(r['group']==row['group'] and r['area']>row['area'] for r in items)
        row['bbox_pixel']=bounds
        print(row['group'],row['name'],row['order'],round(row['area'],3),row['peak'],bounds, 'safe',round(p.intersection(safe).area/p.area,3))
    (OUT/'islands.json').write_text(json.dumps({'items':items},ensure_ascii=False),encoding='utf-8')

if __name__=='__main__':
    build()

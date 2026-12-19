"""为原生水系的岩泉和实际道路过水点生成可碰撞网格。"""
import numpy as np
from shapely.geometry import LineString
from scipy.spatial import cKDTree
import native_waters as nw
from native_waters import g,W
h=nw.H+np.fromfile(W/'delta.f32','f4').reshape(g.SHAPE)
spec=g.read(W/'network.json')['rivers']
paths={k:np.array(v) for k,v in g.read(W/'paths.json').items()}
props={}


def grotto(name,p):
    """将不规则山岩与盲端泉洞作体积布尔运算，生成有厚度的顶壁、岩肩及封闭后壁。"""
    axis=p[3,:2]-p[0,:2];axis/=np.linalg.norm(axis);side=np.array([-axis[1],axis[0]])
    origin=p[0];ss=nw.length(p);step=.90
    grid0=np.array([-37.,-29.,-20.])
    shape=(73,66,51)
    coords=np.indices(shape).transpose(1,2,3,0)*step+grid0
    x,y,z=coords.transpose(3,0,1,2)
    lumps=[(-6,0,1,23,16,12),(-15,4,3,15,14,12),(7,0,6,13,14,7.2),
           (12,9,-.2,10,8,9),(14,-9,1.3,9,8.5,8.6),(0,15,-1,16,7,6),(0,-15,-1.5,14,8,6)]
    surface=np.full(shape,1000.)
    for ox,oy,oz,rx,ry,rz in lumps:
        q=(abs((x-ox)/rx)**2.9+abs((y-oy)/ry)**2.9+abs((z-oz)/rz)**2.9)**(1/2.9)
        field=(q-1)*min(rx,ry,rz)
        # 岩体接缝保留折面，轮廓不重复。
        k=1.0;v=np.maximum(k-abs(surface-field),0)/k
        surface=np.minimum(surface,field)-v*v*k*.25
    ripple=.35*np.sin(.57*x+.31*y+.25*z)+.39*np.sin(.47*z-.42*y)+.21*np.sin(.85*x-.55*z)
    outer=surface+ripple
    inner_y=(y-.80*np.sin(.19*x)) / (5.1+.07*(np.clip(x,-4,22)+4))
    inner_z=(z+.65)/(5.45+.32*np.sin(.32*x))
    tube=(abs(inner_y)**2.5+abs(inner_z)**2.5)**.4-1
    cavity=np.maximum(tube*5+.24*np.sin(.6*x+.3*y-.4*z),-x-4.0+.65*np.sin(y*.47))
    field=np.maximum(outer,-cavity)
    corners=np.array([[0,0,0],[1,0,0],[0,1,0],[1,1,0],[0,0,1],[1,0,1],[0,1,1],[1,1,1]])
    base=np.array(shape)-1
    sliced=[field[a:a+base[0],b:b+base[1],c:c+base[2]] for a,b,c in corners]
    triangles=[]
    for tet in ([0,1,3,7],[0,3,2,7],[0,2,6,7],[0,6,4,7],[0,4,5,7],[0,5,1,7]):
        vals=[sliced[k] for k in tet]
        mask=sum((q<0).astype(np.uint8)*(1<<i) for i,q in enumerate(vals))
        for case in range(1,15):
            ij=np.where(mask==case)
            if not len(ij[0]):continue
            cell=np.column_stack(ij)
            ins=[i for i in range(4) if case&(1<<i)];outs=[i for i in range(4) if i not in ins]
            if len(ins)==2:
                a,b=ins;c,d=outs;edges=[(a,c),(a,d),(b,d),(b,c)]
            else:edges=[(a,b) for a in ins for b in outs]
            ring=[]
            for a,b in edges:
                t=vals[a][ij]/(vals[a][ij]-vals[b][ij])
                ring.append((cell+corners[tet[a]]+t[:,None]*(corners[tet[b]]-corners[tet[a]]))*step+grid0)
            outward=corners[np.array(tet)[outs]].mean(0)-corners[np.array(tet)[ins]].mean(0)
            for i in range(1,len(ring)-1):
                tri=np.stack([ring[0],ring[i],ring[i+1]],axis=1)
                flip=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])@outward>0
                tri[flip]=tri[flip][:,[0,2,1],:]
                triangles.append(tri)
    loc,inv=np.unique(np.concatenate(triangles).reshape(-1,3).round(5),axis=0,return_inverse=True)
    faces=inv.reshape(-1,3);faces=faces[(faces[:,0]!=faces[:,1])&(faces[:,1]!=faces[:,2])&(faces[:,2]!=faces[:,0])]
    xy=origin[:2]+loc[:,0,None]*axis+loc[:,1,None]*side;zz=np.interp(loc[:,0],ss,p[:,2])+loc[:,2]
    props[name]={'origin':origin.tolist(),'vertices':np.column_stack((xy,zz)).round(4).tolist(),'faces':faces.tolist(),
                 'uv':np.column_stack((loc[:,0]/7,(loc[:,1]+loc[:,2])/7)).round(5).tolist(),'kind':'rock'}



def bridge(name,road,p,point,river):
    """按河宽和两岸高程确定桥台及缓拱，在每一跨下面生成连续桥面碰撞。"""
    station=road.project(point);length=nw.length(p)
    knots=np.array(river['points']);tree=cKDTree(p[:,:2]);ki=tree.query(knots[:,:2])[1]
    width=np.interp(length,length[ki],river['width'])
    def here(s):
        xy=np.array(road.interpolate(np.clip(s,0,road.length)).coords[0]);_,k=tree.query(xy)
        return xy,k
    ends=[]
    for sign in (-1,1):
        for ds in np.arange(27 if name in ("南坡木桥","西麓木桥") else 18,161,1):
            xy,k=here(station+sign*ds)
            if np.linalg.norm(xy-p[k,:2])>width[k]/2+5:break
        else:raise ValueError(name+'交叉角过小')
        ends.append(station+sign*ds)
    left,right=ends;L=right-left
    def center(t):
        return here(left+t*L)[0]
    def frame(t):
        axis=center(min(1,t+.002))-center(max(0,t-.002));axis/=np.linalg.norm(axis)
        return np.array([-axis[1],axis[0]])
    h0,h1=g.sample(h,np.array([center(0),center(1)]))+.04
    arc=0.0
    for t in np.linspace(.012,.988,121):
        c=center(t);normal=frame(t)
        for off in (-1.75,0,1.75):
            xy=c+off*normal;ds,k=tree.query(xy)
            wanted=g.sample(h,c) if .10<t<.90 else -1.e10
            if ds<width[k]/2:
                best=(1.e10,0)
                for j in [max(0,k-1),min(k,len(p)-2)]:
                    v=p[j+1,:2]-p[j,:2];f=np.clip((xy-p[j,:2])@v/max(.001,v@v),0,1)
                    best=min(best,(np.linalg.norm(xy-p[j,:2]-f*v),p[j,2]+f*(p[j+1,2]-p[j,2])))
                wanted=max(wanted,best[1]+.85)
            arc=max(arc,(wanted-h0-(h1-h0)*t)/(4*t*(1-t)))
    def deck(t):
        return h0+(h1-h0)*t+arc*4*t*(1-t)
    def pos(t,off,z):
        return np.r_[center(t)+frame(t)*off,z]
    verts=[];faces=[];uv=[]
    def beam(a,b,w,height):
        axis=b-a;axis/=np.linalg.norm(axis);v=np.cross([0,0,1],axis)
        if np.linalg.norm(v)<1.e-5:v=np.r_[frame(.5),0]
        v=v/np.linalg.norm(v)*w/2;n=np.cross(axis,v);n=n/np.linalg.norm(n)*height/2
        pp=[a-v-n,a+v-n,a+v+n,a-v+n,b-v-n,b+v-n,b+v+n,b-v+n]
        for ring in ([0,1,2,3],[4,7,6,5],[0,4,5,1],[1,5,6,2],[2,6,7,3],[3,7,4,0]):
            j=len(verts);verts.extend([pp[i].tolist() for i in ring]);uv.extend([[0,0],[1,0],[1,1],[0,1]])
            faces.extend([[j,j+1,j+2],[j,j+2,j+3]])
    n=round(L/.32)
    for i in range(n):
        t=(i+.5)/n;beam(pos(t,-1.95,deck(t)-.09),pos(t,1.95,deck(t)-.09),L/n-.012,.18)
    n=max(2,round(L/3.7))
    for i in range(n+1):
        t=i/n
        for side in (-1.78,1.78):
            z=min(g.sample(h,pos(t,side,0)[:2])-.65,deck(t)-.5)
            beam(pos(t,side,z),pos(t,side,deck(t)+1.04),.18,.19)
            if i<n:
                nt=(i+1)/n
                for dz,w,ht in [(-.35,.25,.44),(.52,.11,.12),(.99,.14,.15)]:
                    beam(pos(t,side,deck(t)+dz),pos(nt,side,deck(nt)+dz),w,ht)
        if i<n:beam(pos(t,0,deck(t)-.19),pos((i+1)/n,0,deck((i+1)/n)-.19),3.82,.15)
    props[name]={'origin':pos(.5,0,deck(.5)).tolist(),'vertices':np.round(verts,4).tolist(),'faces':faces,'uv':uv,'kind':'wood','length_m':round(L,2)}
    print('过水桥',name,round(L,2),'拱高',round(arc,2))


for name in ('东台溪','北岭溪'):grotto(spec[name]['source'],paths[name])
names={('西麓河',5):'西麓木桥',('南坡溪',23):'南坡木桥',('西麓河',6):'西麓下桥',('北岭溪',21):'北岭溪桥',('南谷河',11):'南谷上桥',('南谷河',17):'南谷下桥'}
for name,p in paths.items():
    stream=LineString(p[:,:2])
    for i,road in enumerate(nw.ROADS):
        pt=stream.intersection(road)
        if pt.is_empty:continue
        assert (name,i) in names and pt.geom_type=='Point',(name,i,str(pt))
        bridge(names[name,i],road,p,pt,spec[name])
nw.save('structures.json',props)

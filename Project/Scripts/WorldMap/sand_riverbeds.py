"""用实际河面三角形量测过水断面，并生成河道湿沙与干沙的分布。"""
from pathlib import Path
import json
import numpy as np
from scipy import ndimage as nd
from scipy.spatial import cKDTree
from PIL import Image, ImageDraw, ImageFilter
import terrain_grade as g

WORK=g.SAVED/'RiverbedRepair'
DATA=g.read(WORK/'rivers.json')
H=np.fromfile(WORK/'current.f32','<f4').reshape(g.SHAPE)
CAM=np.array([6216.13,4939.14])


def water(data,query):
    """按原生水面三角形的重心坐标求标高，保留真实弯道边界。"""
    triangles=np.array(data['v'])[np.array(data['f'])]
    xy=triangles[:,:,:2]
    tree=cKDTree(xy.mean(axis=1))
    result=[]
    for pts in np.array_split(query,max(1,len(query)//4096)):
        _,idx=tree.query(pts,k=min(24,len(xy)))
        tri=triangles[idx]
        a=tri[:,:,0];b=tri[:,:,1]-a;c=tri[:,:,2]-a
        d=pts[:,None,:]-a[:,:,:2]
        det=b[:,:,0]*c[:,:,1]-b[:,:,1]*c[:,:,0]
        den=np.where(abs(det)>1.e-9,det,1)
        u=(d[:,:,0]*c[:,:,1]-d[:,:,1]*c[:,:,0])/den
        v=(b[:,:,0]*d[:,:,1]-b[:,:,1]*d[:,:,0])/den
        inside=(u>=-.00001)&(v>=-.00001)&(u+v<=1.00001)&(abs(det)>1.e-9)
        z=np.where(inside,a[:,:,2]+u*b[:,:,2]+v*c[:,:,2],-np.inf)
        result.append(z.max(axis=1))
    return np.concatenate(result)


def sections(name):
    """在中心线和两侧取样，重复运行时使用同一拍摄位置做对比。"""
    data=DATA[name];p=np.array(data['p'])
    side=p[:,[4,3]].copy();side[:,0]*=-1;side/=np.maximum(1.e-8,np.linalg.norm(side,axis=1))[:,None]
    fractions=np.linspace(-.85,.85,9)
    q=p[:,None,:2]+p[:,None,5:6]*side[:,None,:]*fractions[None,:,None]*.5
    q=q.reshape(-1,2);z=water(data,q)
    return p,q,z


def audit():
    """统计中心裸露、整排裸露和截图附近的水深。"""
    for n in DATA:
        p,q,z=sections(n);dep=(z-g.sample(H,q)).reshape(-1,9)
        valid=np.isfinite(dep)
        near=np.linalg.norm(p[:,:2]-CAM,axis=1)<70
        print(n,'sampled',valid.sum(),'dry',((dep<=.03)&valid).sum(),'center_dry',((dep[:,4]<=.03)&valid[:,4]).sum(),'fullydry',((np.where(valid,dep,-np.inf).max(1)<.03)&valid.any(1)).sum(),'min',round(dep[valid].min(),2))
        if near.any():print('screenshot',np.percentile(dep[near&valid[:,4],4],[0,25,50,100]),'valid',valid[near].sum(), 'nearby dry',((dep[near]<=.03)&valid[near]).sum())




def raster_surface(triangles,lo,size):
    """在一米格点投影实际渲染三角形，返回表面标高和水面梯度。"""
    z=np.full((size,size),-np.inf);gx=np.zeros_like(z);gy=np.zeros_like(z)
    for tri in triangles:
        a,b,c=tri;ab=b-a;ac=c-a;det=ab[0]*ac[1]-ab[1]*ac[0]
        if abs(det)<1.e-8:continue
        lower=np.maximum(0,np.ceil(tri[:,:2].min(0)-lo-1.e-6).astype(int))
        upper=np.minimum(size-1,np.floor(tri[:,:2].max(0)-lo+1.e-6).astype(int))
        if np.any(lower>upper):continue
        l,t=lower;r,btm=upper
        xx=np.arange(l,r+1)[None,:]+lo[0]-a[0];yy=np.arange(t,btm+1)[:,None]+lo[1]-a[1]
        u=(xx*ac[1]-yy*ac[0])/det;v=(ab[0]*yy-ab[1]*xx)/det
        hh=a[2]+u*ab[2]+v*ac[2];sl=np.s_[t:btm+1,l:r+1]
        ok=(u>=-1.e-6)&(v>=-1.e-6)&(u+v<=1.000001)&(hh>z[sl])
        z[sl][ok]=hh[ok];gx[sl][ok]=(ab[2]*ac[1]-ac[2]*ab[1])/det;gy[sl][ok]=(ac[2]*ab[0]-ab[2]*ac[0])/det
    return z,gx,gy


def build():
    """由同一条实际水线生成细分范围、河床改变量和砂质纹理覆盖。"""
    from shapely import contains_xy
    from shapely.geometry import Polygon
    base=np.array([g.X0,g.Y0]);cell=160;halo=44;pad=4;stride=cell+2*pad
    tri=np.vstack([np.array(m['v'])[np.array(m['f'])] for m in DATA.values()])
    low=tri[:,:,:2].min(1);high=tri[:,:,:2].max(1)
    blockmap={}
    for i in range(len(tri)):
        l,t=np.floor((low[i]-base-18)/cell).astype(int);r,b=np.floor((high[i]-base+18)/cell).astype(int)
        for j in range(t,b+1):
            for k in range(l,r+1):blockmap[k,j]=True
    native=g.read(g.SAVED/'NativeWaters/network.json')
    lakes=[Polygon(l['polygon']) for l in native['lakes'].values()]
    bridges=g.read(g.SAVED/'NativeWaters/structures.json')
    ends=[]
    for item in bridges.values():
        if item['kind']!='wood':continue
        n=round(item['length_m']/.32);vs=np.asarray(item['vertices'])
        for batch in (vs[:24],vs[24*(n-1):24*n]):ends.append(batch[:,:2].mean(0))
    blocks={};textures={};tiles=set()
    for k,j in sorted(blockmap):
        corner=base+cell*np.array([k,j]);lo=corner-halo;sz=cell+2*halo+1
        use=np.all(high>=lo,axis=1)&np.all(low<=lo+sz-1,axis=1)
        zz,dx,dy=raster_surface(tri[use],lo,sz);wet=np.isfinite(zz)
        if not wet.any():continue
        outside,idx=nd.distance_transform_edt(~wet,return_indices=True)
        signed=np.where(wet,nd.distance_transform_edt(wet)-.5,.5-outside)
        along=signed[halo-pad:halo+cell+pad,halo-pad:halo+cell+pad]
        if along.max() < -17:continue
        yy,xx=np.mgrid[:sz,:sz];wx=lo[0]+xx;wy=lo[1]+yy;ij=tuple(idx)
        # 连续外推邻近的实际水面，斜坡岸缘不会按水面格点产生阶梯。
        wz=zz[ij]+np.clip(dx[ij]*(xx-idx[1])+dy[ij]*(yy-idx[0]),-15,15)
        old=g.sample(H,np.column_stack((wx.ravel(),wy.ravel()))).reshape(zz.shape)
        bw=nd.maximum_filter(np.maximum(signed,0),size=19)
        reach=np.clip(.66*bw,1.6,6)
        wetness=g.ramp((signed+.10)/reach)
        bed=wz+.32-(1.70+.42*g.ramp(bw/13))*wetness
        bed+=.10*np.clip(old-bed,-1.1,1.1)*wetness
        edge=wz+.32+.135*np.maximum(0,-signed)
        blend=1-g.ramp(np.maximum(0,-signed)/15)
        wanted=np.where(wet,bed,old+(edge-old)*blend)
        for lake in lakes:
            a,b,c,d=lake.bounds
            if a<wx.max() and c>wx.min() and b<wy.max() and d>wy.min():
                inside=contains_xy(lake,wx,wy)
                wanted=np.where(inside,np.minimum(wanted,old),wanted)
        wanted=np.where((wz<.23)&(old<0),np.minimum(wanted,old),wanted)
        protect=np.ones_like(wanted)
        for e in ends:
            if np.all(e>=lo-9) and np.all(e<=lo+sz+9):
                protect=np.minimum(protect,g.ramp((np.hypot(wx-e[0],wy-e[1])-2.4)/5))
        delta=(wanted-old)*protect
        delta[abs(delta)<.001]=0
        active=1-g.ramp((-signed-3.0)/12)
        field=np.stack((delta,active),axis=-1)[halo:halo+cell+1,halo:halo+cell+1].astype('<f4')
        if field[...,1].max()>0:
            blocks[k,j]=field
            field.tofile(WORK/f'bed_{k}_{j}.bin')
            tiles.add((k//8+1,j//8+1))
        # 湿沙色从水下延续到水线，岸带外缘随实测水线缓慢过渡。
        cover=1-g.ramp((-signed-4.2)/6.0)
        damp=g.ramp((signed+4.2)/4.8)
        tex=np.stack((cover,damp*cover,np.zeros_like(cover)),axis=-1)
        textures[k,j]=np.rint(255*tex[halo-pad:halo+cell+pad,halo-pad:halo+cell+pad]).astype('u1')
    keys=sorted(textures);cols=2**int(np.ceil(np.log2(np.sqrt(len(keys))*stride)))
    rows=2**int(np.ceil(np.log2(np.ceil(len(keys)/(cols//stride))*stride)))
    atlas=np.zeros((rows,cols,3),'u1');index=np.zeros((200,160,3),'u1')
    for i,key in enumerate(keys):
        x=i%(cols//stride);y=i//(cols//stride)
        atlas[y*stride:(y+1)*stride,x*stride:(x+1)*stride]=textures[key]
        index[key[1],key[0],:2]=[x+1,y+1]
    atlas_dir=g.WIDE
    Image.fromarray(atlas).save(atlas_dir/'河沙分区.png')
    Image.fromarray(index).save(atlas_dir/'河沙索引.png')
    (WORK/'blocks.txt').write_text(''.join(f'{x} {y}\n' for x,y in blocks),encoding='utf8')
    (WORK/'layout.json').write_text(json.dumps(dict(cols=cols,rows=rows,stride=stride,pad=pad,cell=cell,index=[160,200],tiles=sorted(tiles))),encoding='utf8')
    print('blocks',len(blocks),'tiles',len(tiles),'atlas',atlas.shape,'delta extrema',min(f[...,0].min() for f in blocks.values()),max(f[...,0].max() for f in blocks.values()))


if __name__=='__main__':
    audit()
    build()

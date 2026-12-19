"""按当前统一大陆的地表规划原生河流、湖盆、地下泉口和入海水道。"""
import json
import heapq
from pathlib import Path
import numpy as np
from scipy import ndimage as nd
from scipy.optimize import isotonic_regression
from scipy.spatial import cKDTree
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra
from shapely.geometry import LineString, Point
import terrain_grade as g

W=g.SAVED/'NativeWaters'
ORIGIN=np.array([g.X0,g.Y0])
H=np.fromfile(W/'current.f32','<f4').reshape(g.SHAPE)
OLD={n:np.array(v) for n,v in g.read(g.WORK/'streams.json').items()}
ROADS=[LineString(p) for p in g.read(g.WORK/'roads.json')]
BRIDGES=np.array([g.read(g.WORK/f'bridge_{k}.json')['origin'][:2] for k in (5,23)])
OCEAN=nd.label(H[::2,::2]<=0.05)[0]
OCEAN=OCEAN==OCEAN[0,0]
COAST=OCEAN & nd.binary_dilation(~OCEAN)
CY,CX=np.where(COAST)
COAST_XY=ORIGIN+20*np.column_stack([CX,CY])
COAST_TREE=cKDTree(COAST_XY)


def save(name,obj):
    """保存本次水系的米制设计数据。"""
    (W/name).write_text(json.dumps(obj,ensure_ascii=False,separators=(',',':')),encoding='utf8')


def length(p):
    """计算中心线各点的累计水平里程。"""
    return np.r_[0,np.cumsum(np.linalg.norm(np.diff(p[:,:2],axis=0),axis=1))]


def downstream(line):
    """寻找既有下游河床通向连海水域的低代价出口，并约束水面单调下降。"""
    if line[-1,2]<.1:
        direction=line[-1,:2]-line[-5,:2];direction/=np.linalg.norm(direction)
        for dist in (20,40,70,110):
            q=line[-1,:2]+direction*dist
            i,j=np.rint((q-ORIGIN)/20).astype(int)
            if OCEAN[j,i] and g.sample(H,q)<-.45:
                return np.vstack([line,[*q,-.25]]),len(line)-1
    best=None
    for frac in (1.0,.94,.84):
        k=int((len(line)-1)*frac);start=line[k,:2];z0=line[k,2]
        near,idx=COAST_TREE.query(start);goal=COAST_XY[idx]
        pad=max(650,min(1700,near*.75))
        lo=np.maximum(0,np.floor((np.minimum(start,goal)-pad-ORIGIN)/20).astype(int))
        hi=np.minimum([OCEAN.shape[1]-1,OCEAN.shape[0]-1],np.ceil((np.maximum(start,goal)+pad-ORIGIN)/20).astype(int))
        zs=H[2*lo[1]:2*hi[1]+1:2,2*lo[0]:2*hi[0]+1:2]
        sea=OCEAN[lo[1]:hi[1]+1,lo[0]:hi[0]+1]
        coast=COAST[lo[1]:hi[1]+1,lo[0]:hi[0]+1]
        yy,xx=np.mgrid[lo[1]:hi[1]+1,lo[0]:hi[0]+1]
        x=ORIGIN[0]+20*xx;y=ORIGIN[1]+20*yy
        ds=np.hypot(x-start[0],y-start[1])
        dc=nd.distance_transform_edt(~sea)*20
        wanted=z0*dc/np.maximum(1,ds+dc)
        cost=1+.020*abs(zs-wanted)**1.55+np.maximum(0,zs-z0)**1.6+np.maximum(0,-zs-1)**1.4
        for bx,by in BRIDGES:cost+=700*np.exp(-((x-bx)**2+(y-by)**2)/120**2)
        ny,nx=zs.shape;ids=np.arange(nx*ny).reshape(ny,nx);rr=[];cc=[];ww=[]
        for dx,dy in [(1,0),(-1,0),(0,1),(0,-1),(1,1),(1,-1),(-1,1),(-1,-1)]:
            src=np.s_[max(0,-dy):min(ny,ny-dy),max(0,-dx):min(nx,nx-dx)]
            dst=np.s_[max(0,dy):min(ny,ny+dy),max(0,dx):min(nx,nx+dx)]
            step=20*np.hypot(dx,dy);grade=(zs[dst]-zs[src])/step
            valid=~sea[src]
            rr.append(ids[src][valid]);cc.append(ids[dst][valid])
            ww.append((step*((cost[src]+cost[dst])*.5+32*np.maximum(grade,0)**1.5))[valid])
        graph=coo_matrix((np.concatenate(ww),(np.concatenate(rr),np.concatenate(cc))),shape=(ny*nx,ny*nx)).tocsr()
        ix,iy=np.rint((start-ORIGIN)/20).astype(int)-lo;sid=iy*nx+ix
        dist,par=dijkstra(graph,indices=sid,return_predecessors=True)
        goals=ids[coast];end=goals[np.argmin(dist[goals])]
        if not np.isfinite(dist[end]):continue
        path=[end]
        while path[-1]!=sid:path.append(par[path[-1]])
        p=ORIGIN+20*(lo+np.array([[i%nx,i//nx] for i in reversed(path)]))
        p=g.along(np.vstack((start,p)),8)
        p=nd.gaussian_filter1d(p,1.8,axis=0,mode='nearest');p[0]=start
        # 把入海断面放在与外海相通的水下，避免岸上断流或与海平面共面。
        tail=p[-1];i,j=np.rint((tail-ORIGIN)/20).astype(int)
        ji=np.argwhere(OCEAN[max(0,j-8):j+9,max(0,i-8):i+9])
        candidates=ORIGIN+20*(ji[:,::-1]+[max(0,i-8),max(0,j-8)])
        bed=g.sample(H,candidates);valid=bed<-.8
        if not valid.any():continue
        candidates=candidates[valid];tip=candidates[np.argmin(np.linalg.norm(candidates-tail,axis=1))]
        p=g.along(np.vstack((p,tip)),8)
        s=length(p);floor=g.sample(H,p)
        mingrade=min(.0015,max(.00001,(z0+.25)/max(1,s[-1])*.35))
        target=np.clip(nd.gaussian_filter1d(floor,2)-.9,-.25,z0)
        levels=isotonic_regression(target+mingrade*s,increasing=False).x-mingrade*s
        levels=np.clip(levels,-.25,z0);levels[0]=z0;levels[-1]=-.25
        levels=np.minimum.accumulate(levels)
        score=np.mean(abs(floor-levels))+.22*np.max(abs(floor-levels))+.001*(s[-1]+3*(length(line)[-1]-length(line)[k]))
        if best is None or best[0]>score:best=score,np.vstack((line[:k],np.column_stack((p,levels)))),k
    if best is None:raise ValueError('未找到入海口')
    return best[1],best[2]


def drainage_parents():
    """从连通外海向内填洼建树，支脉只会指向先确定的下游。"""
    z=nd.gaussian_filter(H,.5)[::2,::2].astype(float)
    ny,nx=z.shape; seen=OCEAN.copy(); parent=np.full(z.shape,-1,np.int32)
    queue=[(z[y,x],int(y),int(x)) for y,x in zip(*np.where(COAST))]
    heapq.heapify(queue)
    steps=[(0,1,1),(0,-1,1),(1,0,1),(-1,0,1),(1,1,1.414),(-1,1,1.414),(1,-1,1.414),(-1,-1,1.414)]
    while queue:
        level,y,x=heapq.heappop(queue)
        for dy,dx,distance in steps:
            j,i=y+dy,x+dx
            if not (0<=i<nx and 0<=j<ny) or seen[j,i]:continue
            seen[j,i]=True;parent[j,i]=y*nx+x
            heapq.heappush(queue,(max(level+.016*distance,z[j,i]),j,i))
    return parent


def feeders(paths,res=20):
    """在两条自然集水谷寻找独立上游支脉，在原河线上固定汇流坐标。"""
    par=drainage_parents();ny,nx=par.shape;out={}
    for old_name,trunk in [('南坡溪','南谷河'),('东台溪','东湾河')]:
        main=paths[old_name];old=OLD[old_name];key=cKDTree(old[:,:2])
        lo=np.floor((old[:,:2].min(0)-1400-ORIGIN)/res).astype(int);hi=np.ceil((old[:,:2].max(0)+1400-ORIGIN)/res).astype(int)
        oldix=np.rint((old[:,:2]-ORIGIN)/res).astype(int)
        around={}
        for j,(ix,iy) in enumerate(oldix):
            for dy in (-1,0,1):
                for dx in (-1,0,1):
                    k=(iy+dy)*nx+ix+dx
                    if k not in around or np.linalg.norm(ORIGIN+res*np.array([ix+dx,iy+dy])-old[j,:2])<around[k][1]:
                        around[k]=j,np.linalg.norm(ORIGIN+res*np.array([ix+dx,iy+dy])-old[j,:2])
        best=None
        for iy in range(lo[1],hi[1]+1,5):
            for ix in range(lo[0],hi[0]+1,5):
                seed=ORIGIN+res*np.array([ix,iy])
                dist,_=key.query(seed)
                if not 380<dist<1500:continue
                pid=iy*nx+ix;ids=[]
                while pid>=0 and pid not in around and len(ids)<180:
                    ids.append(pid);pid=int(par.flat[pid])
                if pid not in around or len(ids)<23:continue
                j=around[pid][0]
                if not len(old)*.27<j<len(old)*.81 or j>len(main)*.85:continue
                join=old[j];p=ORIGIN+res*np.array([[v%nx,v//nx] for v in ids])
                p=np.vstack((p,join[:2]));zs=g.sample(H,p)
                fall=zs[0]-join[2]
                if fall<65 or np.any(np.maximum.accumulate(-zs)+zs>8):continue
                course=LineString(p)
                if any(course.distance(r)<30 for r in ROADS):continue
                slope=np.linalg.norm(np.gradient(H[2*iy-1:2*iy+2,2*ix-1:2*ix+2],10,axis=0))/3
                score=abs(length(p)[-1]-1650)/38+abs(j/len(old)-.6)*36+max(0,slope-.45)*20
                if best is None or score<best[0]:best=score,p,j
        if best is None:raise ValueError(old_name+'缺少合适支脉')
        _,p,j=best;p=g.along(p,8);p=nd.gaussian_filter1d(p,1.6,axis=0,mode='nearest');p[-1]=old[j,:2]
        z=nd.gaussian_filter1d(g.sample(H,p),1.5)-.65
        z=np.maximum(old[j,2],isotonic_regression(z,increasing=False).x);z[-1]=old[j,2]
        out[trunk]=np.vstack((np.column_stack((p,z)),main[j+1:]))
        paths[old_name]=main[:j+1].copy()
        print('汇流',old_name,'->',trunk,'join',paths[old_name][-1],flush=True)
    paths.update(out)


def circular_source(name,path):
    """按坡向放置沿等高线展开的冰斗源湖，河首伸进湖口。"""
    p=path[0,:2];d=path[min(4,len(path)-1),:2]-p;d/=np.linalg.norm(d);side=np.array([-d[1],d[0]])
    large=name in ('东湾河','南谷河')
    best=None
    # 在源点附近寻找天然山肩，让长轴顺等高线，溢流口与河首重合。
    for major,minor in ([(53.,24.),(43.,21.),(34.,17.)] if large else [(37.,18.),(31.,16.),(25.,13.)]):
        for angle in np.linspace(-np.pi,np.pi,40,endpoint=False):
            axis=np.array([np.cos(angle),np.sin(angle)]);across=np.array([-axis[1],axis[0]])
            for phi in (0.,-.65,.65,-1.2,1.2):
                offset=.78*(minor*np.cos(phi)*axis+major*np.sin(phi)*across)
                center=p-offset
                if offset@d<3:continue
                theta=np.arange(24)*2*np.pi/24
                ring=center+major*np.cos(theta)[:,None]*across+minor*np.sin(theta)[:,None]*axis
                heights=g.sample(H,ring); gap=abs(heights-path[0,2])
                score=np.percentile(gap,85)+.22*gap.max()+(.13*(53-major) if large else .14*(37-major))
                if best is None or score<best[0]:best=(score,center,axis,across,major,minor)
    _,center,d,side,major,minor=best
    return {'name':{'雪脊溪':'雪镜湖','松岚溪':'松岚湖','西麓河':'青杉湖','南坡溪':'云栖湖','东湾河':'东岭湖','南谷河':'南谷源湖'}[name],
            'center':center.tolist(),'axis':d.tolist(),'major':major,'minor':minor,'z':float(path[0,2]),
            'polygon':[(center+side*major*np.cos(t)*(1+.07*np.sin(3*t))+
                         d*minor*np.sin(t)*(1+.07*np.sin(3*t))).tolist() for t in np.arange(20)*np.pi/10]}


def raster(h,p,pad):
    """仅构造受河湖影响的局部十米网格。"""
    lo=np.maximum([0,0],np.floor((p.min(0)-pad-ORIGIN)/10).astype(int));hi=np.minimum(np.array(h.shape[::-1])-1,np.ceil((p.max(0)+pad-ORIGIN)/10).astype(int))
    y,x=np.mgrid[lo[1]:hi[1]+1,lo[0]:hi[0]+1]
    return np.s_[lo[1]:hi[1]+1,lo[0]:hi[0]+1],ORIGIN+10*np.stack((x,y),axis=-1)


def simplified(p):
    """按水平和垂直误差约束样条点密度，保留急弯和落差。"""
    keep={0,len(p)-1}; stack=[(0,len(p)-1)]
    while stack:
        a,b=stack.pop()
        if b<=a+1:continue
        q=p[a:b+1];d=p[b,:2]-p[a,:2];u=np.clip(((q[:,:2]-p[a,:2])*d).sum(1)/max(1e-8,d@d),0,1)
        err=np.linalg.norm(q[:,:2]-(p[a,:2]+u[:,None]*d),axis=1)/.65+abs(q[:,2]-(p[a,2]+u*(p[b,2]-p[a,2])))/.12
        if err.max()>1:j=a+int(np.argmax(err))
        elif np.linalg.norm(d)>72:j=(a+b)//2
        else:continue
        if j in (a,b):continue
        keep.add(j);stack.extend([(a,j),(j,b)])
    return sorted(keep)


def build():
    """生成同一网络的样条、湖盆、河床和汇流标记。"""
    h=H.copy();paths={};kinds={};lakes={};confs={'东台溪':'东湾河','南坡溪':'南谷河'}
    for name,line in OLD.items():
        paths[name],_=downstream(line)
    feeders(paths)
    # 汇流宽度内共享缓流标高，防止相交斜面在远景回退网格上露出矩形端面。
    for src,dest in confs.items():
        trib,main=paths[src],paths[dest];j=np.linalg.norm(main[:,:2]-trib[-1,:2],axis=1).argmin()
        level=trib[-1,2]
        for body,at in [(trib,len(trib)-1),(main,j)]:
            s=length(body);ds=abs(s-s[at])
            body[:,2]=level+(body[:,2]-level)*g.ramp((ds-21)/44)
    for name,p in paths.items():
        if name not in ('东台溪','北岭溪'):
            l=circular_source(name,p);lakes[name]=l
            # 以湖口外侧的天然出流水位定湖面，首段在湖的裁剪边界内保持同高。
            a=np.array(l['axis']);b=np.array([-a[1],a[0]]);q=p[:,:2]-l['center']
            xx=q@b/l['major']; yy=q@a/l['minor']
            r=np.hypot(xx,yy)/(1+.07*np.sin(3*np.arctan2(yy,xx)))
            outlet=int(np.flatnonzero(r>1.35)[0])
            l['z']=float(p[outlet,2]);p[:outlet+1,2]=l['z']
            poly=np.array(l['polygon']);sl,world=raster(h,poly,25)
            d=np.array(l['axis']);side=np.array([-d[1],d[0]]);delta=world-l['center']
            xx=(delta*side).sum(2)/l['major'];yy=(delta*d).sum(2)/l['minor']
            r=np.hypot(xx,yy)/(1+.07*np.sin(3*np.arctan2(yy,xx)))
            # 水线稍在样条边界内，岸外抬至水面以上并渐变接回天然坡。
            floor=l['z']+np.clip((r-.84)*12,-4.2,2.3);blend=1-g.ramp((r-1.08)/.82)
            h[sl]=h[sl]*(1-blend)+floor*blend
    data={};layers=[];shapes={}
    for name,p in paths.items():
        s=length(p);main=name in ('东湾河','南谷河')
        w=(18+17*g.ramp(s/1800)+14*g.ramp(s/s[-1]) if main else 13+11*g.ramp(s/1600))
        # 洞口处收窄。下游大河逐渐拓宽，桥位沿用现有可走桥跨。
        if name in ('东台溪','北岭溪'):w-=5*(1-g.ramp(s/85))
        for bx,by in BRIDGES:
            d=np.linalg.norm(p[:,:2]-[bx,by],axis=1)
            w=np.minimum(w,26+30*g.ramp((d-50)/90))
        if name in confs:
            # 支流端部收进干流的有效宽度，主河面可覆盖端面。
            w*=.15+.85*g.ramp((s[-1]-s)/16)
        depth=.85+.052*w
        vel=np.clip(.50+1.55*np.abs(np.gradient(p[:,2])/np.maximum(1,np.gradient(s))),.45,2.1)
        sl,world=raster(h,p[:,:2],75)
        k=cKDTree(p[:,:2]).query(world.reshape(-1,2))[1].reshape(world.shape[:2])
        near=np.full(k.shape,np.inf);water=near.copy();half=near.copy();dep=near.copy()
        for shift in (-1,0):
            i=np.clip(k+shift,0,len(p)-2);edge=p[i+1,:2]-p[i,:2];v=world-p[i,:2]
            u=np.clip((v*edge).sum(2)/np.maximum(.0001,(edge*edge).sum(2)),0,1)
            dist=np.linalg.norm(v-u[...,None]*edge,axis=2);sel=dist<near;near[sel]=dist[sel]
            for field,values in ((water,p[:,2]),(half,w/2),(dep,depth)):
                field[sel]=(values[i]+u*(values[i+1]-values[i]))[sel]
        normalized=near/half
        profile=water+dep*(np.minimum(normalized,1.5)**2/0.78**2-1)
        weight=1-g.ramp((near-half-3)/21)
        layers.append((sl,profile,weight,normalized))
        ids=simplified(p)
        # 汇流处必须是干流样条上的真实控制点。
        for src,dest in confs.items():
            if name==dest:ids.append(int(np.linalg.norm(p[:,:2]-paths[src][-1,:2],axis=1).argmin()))
        ids=sorted(set(ids));data[name]={'points':p[ids].round(4).tolist(),'width':w[ids].round(3).tolist(),'depth':depth[ids].round(3).tolist(),
                  'velocity':vel[ids].round(3).tolist(),'source':lakes[name]['name'] if name in lakes else ('东台泉洞' if name=='东台溪' else '北岭泉洞'),
                  'out':confs.get(name,'外海'),'length_m':round(s[-1],2)}
        units=np.gradient(p[:,:2],axis=0);units/=np.maximum(np.linalg.norm(units,axis=1)[:,None],.001)
        perp=np.column_stack((-units[:,1],units[:,0]));shapes[name]=np.vstack((p[:,:2]+perp*w[:,None]/2,(p[:,:2]-perp*w[:,None]/2)[::-1])).round(2).tolist()
    # 先铺岸，再取交会处最低的河床，防止支流岸坡堵住干流。
    bed=np.full(h.shape,np.inf,np.float32)
    for sl,profile,weight,norm in layers:
        blend=h[sl]+weight*np.clip(profile-h[sl],-12.0,6.0)
        h[sl]=blend
        use=norm<1.04;bed[sl][use]=np.minimum(bed[sl][use],profile[use])
    h=np.minimum(h,bed)
    for name,l in lakes.items():
        # 湖口水下完整连通至第一段河心，避免河岸叠入湖内。
        poly=np.array(l['polygon']);sl,world=raster(h,poly,2)
        d=np.array(l['axis']);side=np.array([-d[1],d[0]]);delta=world-l['center']
        xx=(delta*side).sum(2)/l['major'];yy=(delta*d).sum(2)/l['minor']
        r=np.hypot(xx,yy)/(1+.07*np.sin(3*np.arctan2(yy,xx)))
        h[sl]=np.minimum(h[sl],np.where(r<.87,l['z']-np.maximum(.25,(.91-r)*6),np.inf))
    # 给低岸留出连续的滩缘。避开交会断面、湖口和入海口，不能在这些地方横筑挡水埂。
    wet=np.full(h.shape,30.,np.float32)
    for sl,profile,weight,norm in layers:wet[sl]=np.minimum(wet[sl],norm)
    for (name,p),(sl,profile,weight,norm) in zip(paths.items(),layers):
        local,world=raster(h,p[:,:2],75)
        flat=world.reshape(-1,2);tree=cKDTree(p[:,:2]);_,k=tree.query(flat);k=k.reshape(norm.shape)
        delta_xy=np.ones_like(norm)
        for target in confs:
            delta_xy*=g.ramp((np.linalg.norm(world-paths[target][-1,:2],axis=2)-27)/25)
        delta_xy*=g.ramp((np.linalg.norm(world-p[0,:2],axis=2)-14)/24)
        delta_xy*=g.ramp((np.linalg.norm(world-p[-1,:2],axis=2)-16)/25)
        s=length(p);knot=np.array(data[name]['points']);ix=tree.query(knot[:,:2])[1]
        half=np.interp(s,s[ix],data[name]['width'])[k]/2
        # 在河岸连续插值水位，避免八米一阶的堤形。
        water=np.zeros_like(norm);nearest=np.full_like(norm,np.inf)
        for shift in (-1,0):
            a=np.clip(k+shift,0,len(p)-2);edge=p[a+1,:2]-p[a,:2]
            v=world-p[a,:2];u=np.clip((v*edge).sum(2)/np.maximum(.001,(edge*edge).sum(2)),0,1)
            dd=np.linalg.norm(v-u[:,:,None]*edge,axis=2);sel=dd<nearest;nearest[sel]=dd[sel]
            water[sel]=(p[a,2]+u*(p[a+1,2]-p[a,2]))[sel]
        influence=g.ramp((wet[sl]-.36)/.45)*(1-g.ramp(np.maximum(0,nearest-half-7)/34))*delta_xy
        h[sl]+=influence*np.maximum(0,water+1.35-h[sl])
    # 用与大陆相同的两三角剖分约束河心和内侧水道；窄河或陡坡也有连续湿断面。
    for name,p in paths.items():
        s=length(p);meta=data[name];knots=np.array(meta['points']);kw=np.array(meta['width'])
        _,idx=cKDTree(p[:,:2]).query(knots[:,:2]);width=np.interp(s,s[idx],kw)
        direction=np.gradient(p[:,:2],axis=0);direction/=np.maximum(.001,np.linalg.norm(direction,axis=1)[:,None])
        side=np.column_stack((-direction[:,1],direction[:,0]))
        for off in (0,-.21,.21,-.33,.33):
            xy=p[:,:2]+side*width[:,None]*off
            q=(xy-ORIGIN)/10;i,j=np.floor(q).astype(int).T;u,v=(q-np.floor(q)).T
            w0=1-np.maximum(u,v);w1=abs(u-v);w2=np.minimum(u,v)
            target=p[:,2]-(.80 if abs(off)<.3 else .28)
            excess=np.maximum(0,g.sample(h,xy)-target)
            den=w0*w0+w1*w1+w2*w2
            sub=np.zeros_like(h)
            for x,y,weight in ((i,j,w0),(i+(u>=v),j+(u<v),w1),(i+1,j+1,w2)):
                np.maximum.at(sub,(y,x),excess*weight/den)
            h-=sub
    for name in ('东台溪','北岭溪'):
        p=paths[name];axis=p[3,:2]-p[0,:2];axis/=np.linalg.norm(axis);side=np.array([-axis[1],axis[0]])
        sl,world=raster(h,p[:4,:2],24);v=world-p[0,:2];station=(v*axis).sum(2);off=abs((v*side).sum(2))
        z=np.interp(station,length(p),p[:,2],left=p[0,2])
        blend=g.ramp((station+16)/6)*(1-g.ramp((station-18)/8))*(1-g.ramp((off-6)/6))
        h[sl]+=blend*np.minimum(0,z-1.6-h[sl])
    def constrain(points, targets, lower):
        """把三角形内的水深或岸高约束按重心权重分摊到实际地形顶点。"""
        points=np.asarray(points);targets=np.asarray(targets)
        q=(points-ORIGIN)/10;i,j=np.floor(q).astype(int).T;u,v=(q-np.floor(q)).T
        weights=[1-np.maximum(u,v),abs(u-v),np.minimum(u,v)]
        diff=targets-g.sample(h,points)
        corr=np.maximum(0,-diff if lower else diff)
        acc=np.zeros_like(h);den=sum(w*w for w in weights)
        for (x,y),wt in zip([(i,j),(i+(u>=v),j+(u<v)),(i+1,j+1)],weights):
            np.maximum.at(acc,(y,x),np.minimum(3.0,corr*wt/den))
        h[:]+=(-acc if lower else acc)
    wet_points=[];wet_z=[];banks=[];bank_z=[]
    for name,p in paths.items():
        dist=length(p);knots=np.array(data[name]['points']);ii=cKDTree(p[:,:2]).query(knots[:,:2])[1]
        wd=np.interp(dist,dist[ii],data[name]['width'])
        direction=np.gradient(p[:,:2],axis=0);direction/=np.maximum(.001,np.linalg.norm(direction,axis=1)[:,None])
        side=np.column_stack((-direction[:,1],direction[:,0]))
        keep=(dist>55)&(dist<dist[-1]-65)&(p[:,2]>1.5)
        for src in confs:keep &= np.linalg.norm(p[:,:2]-paths[src][-1,:2],axis=1)>85
        for sign in (-1,1):
            xy=p[:,:2]+sign*wd[:,None]*.5*side
            banks.extend(xy[keep]);bank_z.extend(p[keep,2]+.35)
        wet_points.extend(p[:,:2]);wet_z.extend(p[:,2]-.7)
    for l in lakes.values():
        # 湖体的渲染边稍入岸坡；在出水口保留真实河道缺口。
        s=paths[next(k for k,val in lakes.items() if val is l)];tree=cKDTree(s[:,:2])
        c=np.array(l['center']);ring=np.array(l['polygon'])
        shore=[];levels=[]
        for a,b in zip(ring,np.roll(ring,-1,axis=0)):
            for t in (0,.25,.5,.75):
                v=a+(b-a)*t
                for mul in (1.13,1.32,1.52):
                    xy=c+mul*(v-c);d,idx=tree.query(xy)
                    if d>7.5 and idx<len(s)//2:shore.append(xy);levels.append(l['z']+.85)
        banks.extend(shore);bank_z.extend(levels)
        for t in np.arange(0,.801,.08):
            for v in l['polygon']:
                wet_points.append((1-t)*np.array(l['center'])+t*np.array(v));wet_z.append(l['z']-.7)
    for _ in range(7):
        constrain(banks,bank_z,False);constrain(wet_points,wet_z,True)
    delta=h-H;delta[abs(delta)<.002]=0
    assert np.isfinite(delta).all()
    for name,p in paths.items():
        d=p[:,2]-g.sample(H+delta,p[:,:2])
        ix=np.flatnonzero(d<-.05)
        print(name,'n',len(p),'knots',len(data[name]['points']),'len',round(length(p)[-1]),'depth min',round(d.min(),2),'dry',len(ix),'rise',round(np.diff(p[:,2]).max(),4))
    delta.astype('<f4').tofile(W/'delta.f32')
    for l in lakes.values():
        c=np.array(l['center'])
        l['polygon']=(c+1.28*(np.array(l['polygon'])-c)).round(4).tolist()
    save('network.json',{'rivers':data,'lakes':lakes,'shapes':shapes})
    save('paths.json',{k:v.round(4).tolist() for k,v in paths.items()})
    print('delta',delta.min(),delta.max(),'area',np.count_nonzero(delta)/10000,flush=True)

if __name__=='__main__':build()

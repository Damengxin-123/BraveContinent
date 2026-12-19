"""基于当前已保存地形柔化梯度、重建山地排水，并调整原有驿道。长度单位为米。"""
import heapq
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage as nd
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra
from scipy.spatial import cKDTree

SAVED = Path(__file__).resolve().parents[2] / "Saved"
WORK = SAVED / "TerrainGradeWork"
WIDE = SAVED / "WideWorld"
X0, Y0, STEP = -10112.00, -1536.00, 10.00
SHAPE = (3201, 2561)


def read(path):
    """读取已有地图清单。"""
    return json.loads(path.read_text(encoding="utf-8-sig"))


def write(name, data):
    """输出经过校验的米制坐标和统计。"""
    (WORK / name).write_text(json.dumps(data, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")


def ramp(x):
    """使权重在两端以零斜率接续。"""
    x = np.clip(x, 0.0, 1.0)
    return x*x*(3-2*x)


def sample(h, xy):
    """按大陆网格从左上至右下的实际三角剖分取高程。"""
    g = (np.asarray(xy) - (X0,Y0)) / STEP
    ij = np.floor(g).astype(int)
    i,j = ij[...,0].clip(0,SHAPE[1]-2), ij[...,1].clip(0,SHAPE[0]-2)
    u,v = (g-ij).T
    a,b,c,d = h[j,i],h[j,i+1],h[j+1,i],h[j+1,i+1]
    return a+np.where(u>=v,u*(b-a)+v*(d-b),v*(c-a)+u*(d-c))


def along(points, spacing):
    """按弧长取样，同时保留首尾点。"""
    points = np.asarray(points,dtype=float)
    dist = np.r_[0,np.cumsum(np.linalg.norm(np.diff(points,axis=0),axis=1))]
    s = np.linspace(0,dist[-1],max(2,int(np.ceil(dist[-1]/spacing))+1))
    return np.column_stack([np.interp(s,dist,points[:,i]) for i in range(2)])


def soften(h, scope):
    """平滑高频折痕，保留原山脉轮廓、岸线、岛形与现有固定设施。"""
    area=np.zeros(SHAPE,bool)
    for name in scope['tiles']:
        x,y=(int(s)-1 for s in name.split('_')[1:])
        area[128*y:128*(y+1)+1,128*x:128*(x+1)+1]=True
    # 对新旧地块之间的边带平滑衰减。
    mask=nd.gaussian_filter(area.astype('f'),5,truncate=3)*ramp((h-8)/36)
    protect=np.zeros(SHAPE,bool)
    boxes=[b[1:] for b in scope['protected']]
    boxes += [[-380,-760,460,150],[3800,10740,4020,11045]]
    for l,t,r,b in boxes:
        i,j=np.floor((np.array([l,t])-(X0,Y0))/STEP).astype(int)
        k,n=np.ceil((np.array([r,b])-(X0,Y0))/STEP).astype(int)
        protect[max(0,j-3):n+4,max(0,i-3):k+4]=True
    for i,j,k,n in np.loadtxt(WIDE/'holes.txt',int,ndmin=2):
        protect[max(0,j-12):n+13,max(0,i-12):k+13]=True
    for folder,file in [('Islands','islands.json'),('Skerries','skerries.json')]:
        for a in read(SAVED/folder/file)['items']:
            x,y=a['x0'],a['y0'];dx=(a['nx']-1)*a['step'];dy=(a['ny']-1)*a['step']
            i,j=np.floor((np.array([x,y])-(X0,Y0))/STEP).astype(int)
            k,n=np.ceil((np.array([x+dx,y+dy])-(X0,Y0))/STEP).astype(int)
            protect[max(0,j-2):n+3,max(0,i-2):k+3]=True
    mask*=ramp(nd.distance_transform_edt(~protect)/7).astype('f')
    local=nd.gaussian_filter(h,2.4)
    broad=nd.gaussian_filter(h,6.0)
    correction=(.56*(local-h)+.28*(broad-h))*mask
    correction=np.clip(correction,-24,24)
    # 大笔刷台阶宽达数百米。只在人工抬升变化剧烈的山肩扩大滤波范围。
    reference=np.load(WIDE/'height.npy')
    painted=h-reference
    slope_y,slope_x=np.gradient(painted,STEP)
    steep=np.hypot(slope_x,slope_y)
    feature=nd.gaussian_filter(nd.maximum_filter(ramp((steep-.20)/.75),size=29),12)
    hand=ramp(nd.gaussian_filter(abs(painted),11)/24)
    # 长波高差来自当前山体；叠回少量原有岩脊纹理，避免把山坡磨成球面。
    broad_shape=.40*nd.gaussian_filter(h,17)+.60*nd.gaussian_filter(h,29)
    ridge=np.clip(reference-nd.gaussian_filter(reference,17),-35,35)
    wide_mask=nd.gaussian_filter(area.astype('f'),12)*ramp((h-4)/35)
    wide_mask*=ramp(nd.distance_transform_edt(~protect)/23)
    blend=wide_mask*hand*(.20+.80*feature)
    correction=(1-blend)*correction+blend*np.clip(broad_shape+.45*ridge-h,-240,240)
    correction[abs(correction)<.015]=0
    return h+correction,protect


def drainage(h,protect):
    """从海面向内计算最低溢流口，每一节点只指向先出队的下游。"""
    stride=3
    z=nd.gaussian_filter(h,1.2)[::stride,::stride].astype(float)
    blocked=nd.maximum_filter(protect,size=5)[::stride,::stride]
    # 独立岛屿和城镇保护区不会被用于布置新山溪。
    water=z<=0.1
    boundary=water & nd.binary_dilation(~water)
    seen=water.copy()|blocked
    parent=np.full(z.shape,-1,np.int32)
    height,width=z.shape
    queue=[(z[j,i],int(j),int(i)) for j,i in zip(*np.where(boundary))]
    heapq.heapify(queue)
    directions=[(1,0),(-1,0),(0,1),(0,-1),(1,1),(-1,1),(1,-1),(-1,-1)]
    while queue:
        level,j,i=heapq.heappop(queue)
        for dj,di in directions:
            r,c=j+dj,i+di
            if r<0 or c<0 or r>=height or c>=width or seen[r,c]:continue
            seen[r,c]=True
            parent[r,c]=j*width+i
            heapq.heappush(queue,(max(z[r,c],level+.03*np.hypot(dj,di)),r,c))
    return z,parent,stride*STEP


def follow_terrain(h,z,parent,res,seed):
    """跟随真实山谷；遇深盆地在盆底收束，避免为了贯通而切穿山脊。"""
    i,j=np.rint((np.asarray(seed)-(X0,Y0))/res).astype(int)
    chain=[]
    while True:
        chain.append([X0+i*res,Y0+j*res])
        node=parent[j,i]
        if node<0:break
        j,i=divmod(int(node),z.shape[1])
    if len(chain)<10:return None
    points=along(chain,8)
    points=nd.gaussian_filter1d(points,2.2,axis=0,mode='nearest')
    g=sample(h,points)
    # 地形在水面的竖向缓冲；近海出口自然收于零米。
    profile=nd.gaussian_filter1d(g,2.0,mode='nearest')-.45
    dist=np.r_[0,np.cumsum(np.linalg.norm(np.diff(points,axis=0),axis=1))]
    level=np.minimum.accumulate(profile+dist*.012)-dist*.012
    high=np.flatnonzero(g-level>5.0)
    sea=np.flatnonzero(level<.05)
    stop=min([len(g)-1]+([int(high[0])] if high.size else [])+([int(sea[0])] if sea.size else []))
    if high.size and stop==int(high[0]):
        start=max(0,stop-50);stop=start+int(np.argmin(g[start:stop+1]))
    if stop<65 or level[0]-level[stop]<40:return None
    return points[:stop+1],np.maximum(0,level[:stop+1]),dist[:stop+1]


def watercourses(h,protect):
    """保留三座原山溪源头，另在已调整山系中选取独立的汇水谷。"""
    z,parent,res=drainage(h,protect)
    originals=read(WIDE/'山溪.json')
    seeds=[(n,np.asarray(p[0][:2]),False) for n,p in zip(['雪脊溪','东台溪','松岚溪'],originals)]
    for n,x,y in [('西麓河',4300,10500),('北岭溪',6100,5600),('南坡溪',7100,15500)]:
        seeds.append((n,np.array([x,y]),True))
    rivers=[];used=[]
    for name,seed,new in seeds:
        best=None
        candidates=[seed]
        for r in ([180,480,900] if new else [100,240,450]):
            candidates.extend(seed+r*np.array([np.cos(a),np.sin(a)]) for a in np.arange(8)*np.pi/4)
        for s in candidates:
            if sample(h,s)<90:continue
            route=follow_terrain(h,z,parent,res,s)
            if route is None:continue
            p,lev,dist=route
            if used:
                d= cKDTree(np.vstack(used)).query(p)[0]
                hits=np.flatnonzero(d<45)
                if hits.size:
                    k=int(hits[0])
                    if k<90:continue
                    # 支流在近接前收进谷底小潭，避免两个独立水面交叉。
                    k=max(1,k-5);p,lev,dist=p[:k],lev[:k],dist[:k]
            score=min(dist[-1],6500)/140+min(lev[0]-lev[-1],1100)/65-np.linalg.norm(s-seed)/(85 if new else 16)
            if best is None or score>best[0]:best=score,p,lev,dist
        if best is None:
            if not new: raise ValueError('找不到原山溪的自然下坡: '+name)
            continue
        _,p,level,dist=best
        assert np.all(np.diff(level)<=.0001)
        used.append(p[::3]); rivers.append((name,p,level,dist))
    return rivers


def carve(h,rivers):
    """按流向切出浅河床和河岸；生成水面时沿真实三角形水陆交线裁切。"""
    out=h.copy(); masks=np.zeros(SHAPE,bool);meshes={};report=[]
    for name,p,level,dist in rivers:
        width=10.5+5.5*ramp(dist/1700)
        if level[-1]>1: width+=9.0*np.exp(-((dist-dist[-1]+15)/33)**2)
        pad=70
        ij=np.floor((p.min(axis=0)-pad-(X0,Y0))/STEP).astype(int)
        kl=np.ceil((p.max(axis=0)+pad-(X0,Y0))/STEP).astype(int)
        i0,j0=ij;i1,j1=kl
        yy,xx=np.mgrid[j0:j1+1,i0:i1+1]
        world=np.stack((X0+xx*STEP,Y0+yy*STEP),axis=-1)
        d0,k=cKDTree(p).query(world.reshape(-1,2));k=k.reshape(xx.shape)
        # 找到最近折线段和该段内的真实里程，避免按最近顶点产生水面台阶。
        best=np.full(xx.shape,np.inf)
        water=np.zeros(xx.shape);station=water.copy();half=water.copy();side=water.copy()
        for offset in (-1,0):
            a=np.clip(k+offset,0,len(p)-2);edge=p[a+1]-p[a];v=world-p[a]
            frac=np.clip((v*edge).sum(axis=2)/np.maximum((edge*edge).sum(axis=2),1e-8),0,1)
            dif=v-frac[...,None]*edge;d=np.linalg.norm(dif,axis=2);q=d<best
            best[q]=d[q]
            for field,values in [(water,level),(station,dist),(half,width)]:
                field[q]=(values[a]+frac*(values[a+1]-values[a]))[q]
            side[q]=np.sign((edge[...,0]*v[...,1]-edge[...,1]*v[...,0])[q])
        sl=np.s_[j0:j1+1,i0:i1+1];old=out[sl].copy()
        depth=1.15+.85*ramp(station/1700)
        # 河岸略高于溪面。外侧以原地表为准，水下出口接入海面。
        water=np.minimum(water,old+0.05+depth*np.maximum(0,1-(best/half)**2))
        # 在实际水面三角形上按中心线复测水位，而非只检查规划标高。
        gg=(p-(X0+i0*STEP,Y0+j0*STEP))/STEP
        ci,cj=np.floor(gg).astype(int).T
        uu,vv=(gg-np.floor(gg)).T
        def local_sample(field):
            """在局部水面或岸线场上按相同的三角剖分插值。"""
            a,b,c,d=field[cj,ci],field[cj,ci+1],field[cj+1,ci],field[cj+1,ci+1]
            return a+np.where(uu>=vv,uu*(b-a)+vv*(d-b),vv*(c-a)+uu*(d-c))
        # 岸侧截断及网格插值会在急弯产生局部逆坡，按实际水面再作小幅下游落差修正。
        for _ in range(10):
            up=np.diff(local_sample(water))
            if up.max()<=.001:break
            increments=nd.maximum_filter1d(np.where(up>0,up+.006,0),size=3)*1.3
            drop=np.r_[0,np.cumsum(increments)]
            water-=np.interp(station,dist,drop)
            level-=drop
        assert np.diff(local_sample(water)).max()<=.002,name
        cross=np.clip(best/half,0,1.65)
        shape=water+depth*(cross*cross-1)
        weight=1-ramp((best-half)/24)
        out[sl]=old+weight*np.clip(shape-old,-14,4)
        masks[sl]|=(best<half+4)
        wet=np.minimum(water-out[sl],(half*1.4-best)*.2)
        # 过零处沿地表三角形线性插值；岸缘与坡面在相同世界坐标相交。
        active=np.where((wet[:-1,:-1]>0)|(wet[:-1,1:]>0)|(wet[1:,:-1]>0)|(wet[1:,1:]>0))
        vertices=[];uv=[];faces=[];lookup={}
        def vertex(v):
            """复用顶面和岸线交点，保持流动 UV 的方向及连续性。"""
            key=tuple(np.rint(v[:2]*1000).astype(int))
            if key not in lookup:
                lookup[key]=len(vertices);vertices.append(v[:3].round(4).tolist());uv.append(v[4:6].round(5).tolist())
            return lookup[key]
        for j,i in zip(*active):
            ids=[(j,i),(j,i+1),(j+1,i+1),(j+1,i)]
            data=[np.array([X0+(i0+x)*STEP,Y0+(j0+y)*STEP,water[y,x],wet[y,x],.5+.5*side[y,x]*min(1,best[y,x]/half[y,x]),station[y,x]/12]) for y,x in ids]
            for face in ((0,2,1),(0,3,2)):
                ring=[]
                for n in range(3):
                    a,b=data[face[n]],data[face[(n+1)%3]]
                    if a[3]>=0:ring.append(a)
                    if (a[3]<0)!=(b[3]<0):ring.append(a+(b-a)*(a[3]/(a[3]-b[3])))
                for n in range(1,len(ring)-1):
                    tri=[vertex(v) for v in (ring[0],ring[n],ring[n+1])]
                    if len(set(tri))==3:faces.append(tri)
        actual=local_sample(water)
        wet_center=local_sample(wet)
        assert faces
        meshes[name]={'origin':vertices[0], 'vertices':vertices,'uv':uv,'faces':faces}
        report.append({'name':name,'length_m':round(dist[-1],2),'from_m':round(level[0],2),'to_m':round(level[-1],2),'max_rise_m':round(max(0,np.diff(level).max()),5),'faces':len(faces),'mesh_max_rise_m':round(float(max(0,np.diff(actual).max())),3),'mesh_dry_samples':int((wet_center<-.001).sum())})
    write('water.json',meshes)
    write('streams.json',{n:np.column_stack((p,l)).round(3).tolist() for n,p,l,s in rivers})
    return out,masks,report

def grades(h,line):
    """等距测量纵坡，涵盖连回原路的端点。"""
    p=along(line,8)
    return np.abs(np.diff(sample(h,p)))/np.maximum(1e-6,np.linalg.norm(np.diff(p,axis=0),axis=1))


def reroute(h,channel,old,fine=False):
    """在原路线附近按行进方向的坡度寻路；保留路口和桥头。"""
    line=np.array(old,dtype=float)
    extent=260 if np.max(grades(h,line))<.35 else 570
    if fine: extent=650
    res=10 if fine else 20
    stride=int(res/STEP)
    low=np.maximum([0,0],np.floor((line.min(axis=0)-extent-(X0,Y0))/res).astype(int))
    high=np.minimum([(SHAPE[1]-1)//stride,(SHAPE[0]-1)//stride],np.ceil((line.max(axis=0)+extent-(X0,Y0))/res).astype(int))
    size=high-low+1
    origin=np.array([X0,Y0])+low*res
    img=Image.new('L',tuple(map(int,size)),0)
    pixels=np.rint((line-origin)/res).astype(int)
    ImageDraw.Draw(img).line([tuple(v) for v in pixels],fill=255,width=1)
    dev=nd.distance_transform_edt(np.asarray(img)==0)*res
    ys,xs=low[1]*stride,low[0]*stride
    z=h[ys:high[1]*stride+1:stride,xs:high[0]*stride+1:stride]
    water=channel[ys:high[1]*stride+1:stride,xs:high[0]*stride+1:stride]
    gy,gx=np.gradient(z,res,res); terrain=np.hypot(gx,gy)
    valid=(dev<extent)&(z>0.25)
    # 原路直接连接的桥头、水边码头允许在端点的有限范围内连回。
    for i,j in pixels[[0,-1]]:
        valid[max(j-1,0):j+2,max(i-1,0):i+2]=True
    cost=1+1.6*(dev/extent)**2+.8*terrain+5*np.maximum(0,terrain-.65)**2+water*6
    ny,nx=z.shape;rows=[];cols=[];weights=[]
    indices=np.arange(nx*ny).reshape(ny,nx)
    directions=[(1,0),(0,1),(1,1),(-1,1),(2,1),(-2,1),(1,2),(-1,2)]
    if fine:directions += [(3,1),(-3,1),(1,3),(-1,3),(3,2),(-3,2),(2,3),(-2,3)]
    for di,dj in directions:
        ay=slice(max(0,-dj),min(ny,ny-dj));ax=slice(max(0,-di),min(nx,nx-di))
        by=slice(max(0,dj),min(ny,ny+dj));bx=slice(max(0,di),min(nx,nx+di))
        ok=valid[ay,ax]&valid[by,bx]
        length=res*np.hypot(di,dj)
        grade=np.abs(z[ay,ax]-z[by,bx])/length
        dist=length*(.5*(cost[ay,ax]+cost[by,bx])+2*grade+35*grade**2+100*np.maximum(grade-.18,0)**2)
        if fine:
            dist+=length*(320*np.maximum(grade-.15,0)**2+1250*np.maximum(grade-.30,0)**2)
        rows.append(indices[ay,ax][ok]);cols.append(indices[by,bx][ok]);weights.append(dist[ok])
    if fine:
        # 虚拟端点连接附近多个可行方向，避免最后一步强制沿陡坡法线接回路口。
        for endpoint,virtual in [(line[0],nx*ny),(line[-1],nx*ny+1)]:
            ij=np.rint((endpoint-origin)/res).astype(int)
            jj,ii=np.mgrid[max(0,ij[1]-4):min(ny,ij[1]+5),max(0,ij[0]-4):min(nx,ij[0]+5)]
            ok=valid[jj,ii];ii,jj=ii[ok],jj[ok]
            xy=origin+res*np.column_stack((ii,jj));dz=sample(h,endpoint)
            length=np.maximum(.001,np.linalg.norm(xy-endpoint,axis=1))
            grade=np.abs(sample(h,xy)-dz)/length
            rows.append(np.full(len(ii),virtual));cols.append(jj*nx+ii)
            weights.append(length*(1+35*grade**2+320*np.maximum(grade-.15,0)**2+1250*np.maximum(grade-.30,0)**2))
    graph=coo_matrix((np.concatenate(weights),(np.concatenate(rows),np.concatenate(cols))),shape=(nx*ny+2,nx*ny+2)).tocsr()
    start,end=[int(j*nx+i) for i,j in pixels[[0,-1]]]
    if fine:start,end=nx*ny,nx*ny+1
    dst,prev=dijkstra(graph,directed=False,indices=start,return_predecessors=True)
    if not np.isfinite(dst[end]):return line
    ids=[end]
    while ids[-1]!=start:ids.append(int(prev[ids[-1]]))
    path=origin+res*np.array([(a%nx,a//nx) for a in reversed(ids) if a<nx*ny])
    path=along(np.vstack((line[0],path,line[-1])),8)
    path=nd.gaussian_filter1d(path,1.2 if fine else 2,axis=0,mode='nearest')
    path[0],path[-1]=line[0],line[-1]
    a,b=grades(h,line),grades(h,path)
    score=lambda g:np.mean(g*g)+np.mean(np.maximum(g-.18,0)**2)*4+np.percentile(g,95)**2*.1
    if np.min(sample(h,path))<min(.15,np.min(sample(h,along(line,8))))-.10 or score(b)>=score(a)*.97:return line
    return path


def roads(h,channel):
    """按坡度重算山地路段；固定既有连接点，保留城内短路和跨水桥面。"""
    layout=WORK/'route_layout.json'
    paths=[np.asarray(p,dtype=float) for p in read(layout if layout.exists() else WIDE/'roads.json')]
    terminals=np.vstack([p[[0,-1]] for p in paths])
    result=[];changed=0;before=[];after=[];moved=[]
    for idx,p in enumerate(paths):
        if idx in (0,1,2,22) or len(p)<5:
            result.append(p.tolist());continue
        lock={0,len(p)-1}
        for t in terminals:
            d=np.linalg.norm(p-t,axis=1);k=int(d.argmin())
            if d[k]<2:lock.add(k)
        cumulative=np.r_[0,np.cumsum(np.linalg.norm(np.diff(p,axis=0),axis=1))]
        for d in np.arange(1400,cumulative[-1]-260,1400):
            k=int(np.argmin(np.abs(cumulative-d)));lock.add(k)
        segments=[];count=0;origgrade=grades(h,p)
        ordered=sorted(lock)
        for a,b in zip(ordered,ordered[1:]):
            seg=p[a:b+1]
            if cumulative[b]-cumulative[a]>140 and grades(h,seg).max()>.15:
                trial=reroute(h,channel,seg)
                if not np.array_equal(trial,seg):count+=1
            else:trial=seg
            segments.append(trial if not segments else trial[1:])
        final=np.vstack(segments)
        assert np.array_equal(final[0],p[0]) and np.array_equal(final[-1],p[-1])
        if count:
            changed+=1;before.extend(origgrade);after.extend(grades(h,final));moved.append(idx)
        result.append(final.round(2).tolist())
    result=final_bends(h,channel,refine_pass(h,channel,result))
    after=[float(v) for idx in moved for v in grades(h,result[idx])]
    write('roads.json',result)
    return {'changed_routes':changed,'indices':moved,'original_p95':round(float(np.percentile(before,95)),4),'new_p95':round(float(np.percentile(after,95)),4)}


def refine_pass(h,channel,paths):
    """在余下陡坡上细化回头弯，路口处同时比较多个接入方向。"""
    terminals=np.vstack([np.asarray(p)[[0,-1]] for p in paths])
    result=[]
    for idx,path in enumerate(paths):
        p=np.asarray(path)
        if idx in (0,1,2,22) or len(p)<5:
            result.append(p.tolist());continue
        cuts={0,len(p)-1}
        for t in terminals:
            d=np.linalg.norm(p-t,axis=1);k=int(d.argmin())
            if d[k]<2:cuts.add(k)
        segs=[]
        for a,b in zip(sorted(cuts),sorted(cuts)[1:]):
            if b<=a:continue
            v=along(p[a:b+1],8);slope=np.abs(np.diff(sample(h,v)))/np.maximum(.01,np.linalg.norm(np.diff(v,axis=0),axis=1))
            steep=nd.binary_dilation(slope>.32,iterations=19)
            groups,num=nd.label(steep)
            k=0
            for n in range(1,num+1):
                ids=np.where(groups==n)[0];l,r=ids[0],ids[-1]+1
                if l>k:segs.append(v[k:l])
                old=v[l:r+1]
                candidate=reroute(h,channel,old,True)
                if grades(h,candidate).max()>max(.32,grades(h,old).max()*1.02):candidate=old
                segs.append(candidate[:-1]);k=r
            segs.append(v[k:])
        v=np.vstack(segs);v=v[np.r_[True,np.linalg.norm(np.diff(v,axis=0),axis=1)>.01]]
        assert np.allclose(v[0],p[0]) and np.allclose(v[-1],p[-1])
        result.append(v.round(2).tolist())
    return result


def contour_bend(h,channel,original):
    """用少量长折返分摊高差，把中间控制点贴回对应的等高带。"""
    from shapely.geometry import LineString
    p=along(original,8);g=grades(h,p)
    if g.max()<.40 or len(p)<8:return p
    end=p[-1]-p[0];span=np.linalg.norm(end)
    if span<10:return p
    lateral=np.array([-end[1],end[0]])/span
    t=np.linspace(0,1,max(32,len(p)))
    base=along(original,span/len(t))
    arc=np.r_[0,np.cumsum(np.linalg.norm(np.diff(base,axis=0),axis=1))]
    base=np.column_stack([np.interp(t,arc/arc[-1],base[:,j]) for j in range(2)])
    start_z,last_z=sample(h,p[[0,-1]])
    def metric(path):
        slopes=grades(h,path);length=np.linalg.norm(np.diff(path,axis=0),axis=1).sum()
        return (np.percentile(slopes,95)+.6*slopes.max()+4*np.mean(np.maximum(slopes-.32,0))+
                .020*length/max(30,arc[-1]))
    best=p;score=metric(p)
    for side in (-1,1):
        for ampl in (50,100,180,300):
            for waves in (1,2):
                guess=base+side*ampl*np.sin(waves*np.pi*t)[:,None]*lateral
                trial=guess.copy()
                for _ in range(22):
                    loc=np.r_[0,np.cumsum(np.linalg.norm(np.diff(trial,axis=0),axis=1))]
                    target=start_z+(last_z-start_z)*loc/max(loc[-1],1)
                    grad=np.column_stack(((sample(h,trial+[3,0])-sample(h,trial-[3,0]))/6,
                                          (sample(h,trial+[0,3])-sample(h,trial-[0,3]))/6))
                    err=target-sample(h,trial);d=grad*(err/(.006+(grad*grad).sum(axis=1)))[:,None]
                    d*=np.minimum(1,9/np.maximum(np.linalg.norm(d,axis=1),1.e-6))[:,None]
                    trial+=d*.8
                    trial[1:-1]=.79*trial[1:-1]+.105*(trial[:-2]+trial[2:])
                    trial[0],trial[-1]=p[0],p[-1]
                if np.max(np.linalg.norm(trial-guess,axis=1))>150 or not LineString(trial).is_simple:continue
                trial=along(trial,6);elev=sample(h,trial)
                ij=np.rint((trial-(X0,Y0))/STEP).astype(int)
                if np.min(elev)<min(0.1,start_z,last_z) or channel[ij[:,1],ij[:,0]].any():continue
                s=metric(trial)
                if s<score and grades(h,trial).max()<min(g.max(),.65):
                    best,score=trial,s
    return best


def final_bends(h,channel,paths):
    """锁住路口，在剩余最陡的坡段设置真实折返点。"""
    from shapely.geometry import LineString
    terminals=np.vstack([np.asarray(p)[[0,-1]] for p in paths])
    result=[]
    for i,path in enumerate(paths):
        p=np.asarray(path)
        if i in (0,1,2,22) or grades(h,p).max()<.4:result.append(p.tolist());continue
        cuts={0,len(p)-1}
        for q in terminals:
            d=np.linalg.norm(p-q,axis=1);j=d.argmin()
            if d[j]<2:cuts.add(int(j))
        runs=[]
        for l,r in zip(sorted(cuts),sorted(cuts)[1:]):
            v=along(p[l:r+1],8);g=grades(h,v)
            # 用实际采样点编号，保持受影响坡段两端的原路连接。
            v=along(v,8);z=sample(h,v);slopes=abs(np.diff(z))/np.maximum(.01,np.linalg.norm(np.diff(v,axis=0),axis=1))
            group,n=nd.label(nd.binary_dilation(slopes>.41,iterations=9));k=0
            for j in range(1,n+1):
                ids=np.where(group==j)[0];a,b=ids[0],ids[-1]+1
                if a>k:runs.append(v[k:a])
                s=contour_bend(h,channel,v[a:b+1]);runs.append(s[:-1]);k=b
            runs.append(v[k:])
        route=np.vstack(runs);route=route[np.r_[True,np.linalg.norm(np.diff(route,axis=0),axis=1)>.01]]
        if LineString(p).is_simple and not LineString(route).is_simple:route=p
        result.append(route.round(2).tolist())
    return result


def main():
    """计算地形改变量并验证河床、纵坡与路网。"""
    current=np.fromfile(WORK/'current.f32',dtype='<f4').reshape(SHAPE)
    assert np.isfinite(current).all()
    clean,protected=soften(current,read(WORK/'scope.json'))
    courses=watercourses(clean,protected)
    final,channels,water_report=carve(clean,courses)
    assert np.isfinite(final).all()
    for (_,p,level,_),row in zip(courses,water_report):
        depth=level-sample(final,p)
        row['depth_min_m']=round(float(depth.min()),3)
        row['dry_samples']=int((depth<-.05).sum())
    delta=final-current
    delta.astype('<f4').tofile(WORK/'delta.f32')
    smooth_area=abs(clean-current)>.015
    rough=lambda z:np.mean(abs(nd.laplace(z)[smooth_area]))
    stats={'changed_samples':int(smooth_area.sum()),'smooth_max_m':round(float(abs(clean-current).max()),2),
           'rough_before':float(rough(current)),'rough_after':float(rough(clean)),
           'rivers':water_report,'roads':roads(final,channels)}
    write('stats.json',stats)
    print(json.dumps(stats,ensure_ascii=False),flush=True)


if __name__=='__main__':
    main()

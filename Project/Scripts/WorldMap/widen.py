"""拓宽大陆，保留城港与地牢，重建平滑低山、天柱山及周围道路。"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image
from build_height import smooth
import expanse
import routes


# 新旧网格共用 Y 和高程基准。X 起点向西延长 6400.00 米。
SAVED = Path(__file__).resolve().parents[2]/"Saved"
OLD, OUT = SAVED/"Continent30", SAVED/"WideWorld"
X0,Y0 = -10112.00,-1536.00
X = X0 + 10*np.arange(2561,dtype=np.float32)[None,:]
Y = expanse.Y
SHAPE = Y.size,X.size


def expand_x(x,y):
    """单调展宽每一纬带。港区、石桥、雪谷、地牢都保留原坐标。"""
    def hinge(t):
        """用抛物线过渡衔接等比例放大区域。"""
        t = np.maximum(t,0)
        return np.where(t<830,t*t/1660,t-415)

    west = -400+3640*smooth(220,4050,y)
    eastern = smooth(3980,7300,y)
    edge = 1.22*hinge(x-6530)
    alpine = 4140*smooth(6530,7100,x)+0.052*hinge(x-6870)
    extended = x-1.08*hinge(west-x)+edge*(1-eastern)+alpine*eastern
    south = smooth(17600,21750,y)
    return extended*(1-south)+(1.76*x-3800)*south


def sample(data,coords):
    """按变换后的各行重采样原高程或权重；超出旧图处使用海床边缘色。"""
    return np.asarray([np.interp(X[0],a,b).astype(np.float32) for a,b in zip(coords,data)])


def soften(data,radius,count=3):
    """三次可分离盒式卷积接近高斯平滑，扩大低山外缘但不改变大尺度走势。"""
    for _ in range(count):
        for axis in (0,1):
            view = data.T if axis else data
            padded = np.pad(view,((radius+1,radius),(0,0)),mode="edge")
            total = padded.cumsum(0,dtype=np.float64)
            v = ((total[2*radius+1:]-total[:-2*radius-1])/(2*radius+1)).astype(np.float32)
            data = v.T if axis else v
    return data


def shore(h):
    """以四格为采样步长，逐步寻找最近的海、河、湖边界像素。"""
    wet = h[::4,::4]<=0
    edge = (wet!=np.roll(wet,1,0))|(wet!=np.roll(wet,1,1))
    y,x = np.indices(wet.shape,dtype=np.float32)
    ny,nx = np.where(edge,y,-9999),np.where(edge,x,-9999)
    best = np.where(edge,0.,75.**2)
    for step in (64,32,16,8,4,2,1,1):
        for d in (0,1):
            for side in (-1,1):
                bx,by = np.roll(nx,step*side,d),np.roll(ny,step*side,d)
                dist = (bx-x)**2+(by-y)**2
                use = dist<best
                best[use],nx[use],ny[use] = dist[use],bx[use],by[use]
    metric = Image.fromarray(np.float32(np.sqrt(best)*40))
    distance = np.asarray(metric.resize(SHAPE[::-1],Image.Resampling.BILINEAR))
    return np.sign(h)*np.maximum(2,distance)


def eastern_hills(h,coast):
    """为东岸新展开的带状陆地重做圆缓起伏，避免原山被拉成长条。"""
    rng = np.random.default_rng(19)
    sl = np.s_[530:2380,1610:2220]
    x,y = X[:,1610:2220],Y[530:2380]
    hills = np.full(h[sl].shape,87.,np.float32)
    for i in range(13):
        theta = rng.uniform(0,2*np.pi)
        span = 2320 * 0.85**i
        q = (0.9*x*np.cos(theta)+y*np.sin(theta))*(2*np.pi/span)
        hills += np.sin(q+rng.uniform(0,2*np.pi))*(span/96.00)
    gentle = smooth(580,25,coast[sl])
    hills = np.maximum(18,hills)*(1-0.72*gentle)
    strength = smooth(6290,6810,x)*smooth(11830,11080,x)
    strength = strength*smooth(4200,6380,y)*smooth(22100,17400,y)*smooth(15,140,coast[sl])
    h[sl] += (hills-h[sl])*strength


def plan():
    """输出低山参考面，山脉变换器在此基础上绘制宽大的主峰和支脉。"""
    rows = expand_x(expanse.X,Y)
    assert (np.diff(rows,axis=1)>0).all()
    h = sample(np.load(OLD/"height.npy"),rows)
    np.save(OUT/"remapped.npy",h)
    coast = shore(h)
    np.save(OUT/"coast.npy",coast)
    lines = []
    for line in json.loads((OLD/"roads.json").read_text()):
        x,y = np.asarray(line).T
        lines.append(np.round(np.column_stack((expand_x(x,y),y)),2).tolist())
    (OUT/"provisional.json").write_text(json.dumps(lines,separators=(",",":")),encoding="utf-8")
    # 低峰两层卷积：坡脚保持海岸轮廓，山地去除原先狭长的尖柱和碎脊。
    local = smooth(410,650,np.hypot(X+50,Y+510))
    h += (soften(h,3)-h)*smooth(42,145,h)*local
    blurred = soften(h,10)
    h += (blurred-h)*smooth(48,156,np.maximum(blurred,h))*local*smooth(0,165,coast)
    # 旧天柱山仅作为低山基底，由新山脊生成器补全雪原和山系。
    reduction = smooth(4170,4920,X)*smooth(6550,8140,Y)*smooth(17700,15400,Y)
    h -= np.maximum(0,h-64)*0.76*reduction
    eastern_hills(h,coast)
    np.save(OUT/"provisional.npy",h)
    old = np.asarray(Image.open(OLD/"biome.png"))
    weight = np.stack([sample(old[:,:,i],rows) for i in range(4)],axis=-1)
    Image.fromarray(np.rint(weight).astype(np.uint8)).save(OUT/"biome_base.png")


def reserve_valley(h,raw):
    """用缓坡托起雪谷，保留整条盘山路、观景点、宿营地和雪谷祭坛的地面。"""
    sl = np.s_[1100:1970,1370:1820]
    x,y = X[:,1370:1820],Y[1100:1970]
    field,old = h[sl],raw[sl]
    # 环线范围更宽，谷外先过渡为松缓坡脚，再起山脊。
    axis = expanse.snow_axis(y)
    cross = np.abs(x-axis)
    basin = smooth(14330,13320,y)
    keep = 43+245*basin
    floor = 920-878*smooth(12754,16604,y)
    lateral = np.maximum(0,cross-keep)
    along = np.maximum(12004-y,np.maximum(0,y-16604))
    near = np.hypot(lateral,along)
    # 限制接近谷道的山体坡度，在原地面与新山之间形成缓接的地基。
    travel = smooth(650,0,near)
    allowed = 0.75*(np.sqrt(near**2+150**2)-150)
    foundation = np.clip(field,floor-allowed,floor+allowed)
    field += (foundation-field)*travel
    # 洞口往北的山脊包裹地牢屋顶，保证升降井及各侧室不透出地面。
    cover = 1015+0.37*(11994-y)
    rock = smooth(620,133,abs(x-6268))*smooth(11004,11404,y)*smooth(12004,11904,y)
    field += np.maximum(0,cover-field)*rock
    collar = smooth(310,0,near)
    # 中心谷地按实测地面复原；洞后及谷侧先平滑原有碎脊再融入新山。
    soft = soften(old,10)
    local = smooth(140,0,near)
    target = soft + (old-soft)*local
    field += (target-field)*collar
    # 雪谷在入口附近渐窄，给北端转角和旧山谷的垂直台阶修圆。
    bulge = 52 + 151*smooth(12055,12410,y)
    protected = 35 + basin*bulge
    rim = np.hypot(np.maximum(0,cross-protected),along)
    rim_blend = smooth(650,220,near)*smooth(0,105,rim)
    field += (soften(field,13)-field)*rim_blend
    # 岩门正面需要陡直断面以剔除网格，其余谷壁不复制这条折线。
    door = smooth(138,66,abs(x-6268))*smooth(215,75,abs(y-12004))
    field += (old-field)*door
    fixed = ((rim==0) | (door==1))
    field[fixed] = old[fixed]


def preserve(h,raw):
    """保护城港、桥台和地下城前庭，在建筑地坪外保留岩层覆盖厚度。"""
    city = smooth(1080,670,np.hypot(X+50,Y+510))
    bridge = smooth(470,210,np.hypot(X-3908,Y-10894))
    protect = np.maximum(city,bridge)
    h += (raw-h)*protect
    h[protect==1] = raw[protect==1]
    reserve_valley(h,raw)
    sl = np.s_[1020:1350,1380:1650]
    x,y = X[:,1380:1650],Y[1020:1350]
    val,old = h[sl],raw[sl]
    # 较短的垂直岩檐内沿用旧地表，向洞内延伸处仅限定地表最低高程。
    depth = x-5048
    cover = smooth(540,139,abs(y-10204))*smooth(0,100,depth)*smooth(940,570,depth)
    minimum = 197+0.16*np.clip(depth-100,0,550)
    val += np.maximum(0,minimum-val)*cover
    r = np.hypot(depth,y-10204)
    source = old + (soften(old,7)-old)*smooth(94,360,r)
    protect = smooth(790,95,r)
    val += (source-val)*protect
    val[r<=95] = old[r<=95]


def shore_plain(h,coast):
    """在山脉的东侧将海岸崖脚柔化成缓坡，保持原来的岸线位置。"""
    sl = np.s_[940:1980,2080:2450]
    old,d = h[sl],coast[sl]
    x,y = X[:,2080:2450],Y[940:1980]
    target = soften(old,10)*smooth(-15,152,d) + 5*smooth(175,33,d)*smooth(0,45,d)
    mask = smooth(10800,11140,x)*smooth(13870,13300,x)*smooth(8000,9360,y)*smooth(17980,16100,y)
    mask *= smooth(380,180,old)*smooth(0,40,d)
    old += (np.maximum(1.4,target)-old)*mask


def biome_weights(h):
    """以新高程和坡度重算岩石与岸沙，保持森林、沙漠的分区及港口周围的原色。"""
    mask = np.array(Image.open(OUT/"biome_base.png"))
    slope = np.hypot(*np.gradient(h,10))
    native = smooth(700,960,np.hypot(X+50,Y+510))
    rock = np.maximum(smooth(0.43,0.98,slope),smooth(240,760,h)*0.68)
    beach = smooth(6.30,1.42,h)*smooth(0.89,0.42,slope)
    weights = [mask[...,0]*smooth(530,242,h),mask[...,1]*smooth(820,550,h)*smooth(.96,.50,slope),
               rock*255,beach*255]
    for k,target in enumerate(weights):
        mask[...,k] = np.rint(mask[...,k]*(1-native)+target*native).astype(np.uint8)
    return Image.fromarray(mask)


def materials(h):
    """保存供宽版地图制作流程使用的生境遮罩。"""
    biome_weights(h).save(OUT/"biome.png")


def terrain():
    """合成新的主脉与山口，验证固定地标和地牢覆土后再提交高程。"""
    import ridges
    h = np.load(OUT/"provisional.npy")
    coast = np.load(OUT/"coast.npy")
    result = ridges.peaks(X,Y,h,coast)
    if result is not None:
        h = result
    h = np.asarray(h,dtype="<f4")
    shore_plain(h,coast)
    preserve(h,np.load(OUT/"remapped.npy"))
    import alpine_relief
    h = alpine_relief.apply(h)
    # 世界原点平移后，旧洞口只需增加 640 列，洞宽不变。
    cuts = np.loadtxt(OLD/"holes.txt",dtype=int)+[640,0,640,0]
    for high in (True,False):
        x,y,z = expanse.HIGH if high else expanse.LOW
        i,j = round((x-X0)/10),round((y-Y0)/10)
        roof = h[j-57:j+1,i-12:i+13][::-1] if high else h[j-12:j+13,i:i+58].T
        assert h[j,i]==z and roof[1:10,11:14].min()>z+20 and roof[10:].min()>z+36
    assert h.shape==SHAPE and np.isfinite(h).all()
    assert max(h[[0,-1]].max(),h[:,[0,-1]].max())<0
    np.savetxt(OUT/"holes.txt",cuts,fmt="%d")
    h.tofile(OUT/"height.bin")
    np.save(OUT/"height.npy",h)
    materials(h)
    print(f"主峰 {h.max():.2f} 米，陆地 {(h>0).sum()/10000:.2f} 平方公里",flush=True)


def network():
    """沿旧路网保留各地通道，湖东至地下城山脚一带按新山脉重新寻路。"""
    h = np.load(OUT/"height.npy")
    lines = json.loads((OUT/"provisional.json").read_text())
    # 将 A* 搜索限制在湖滨平原，避免山脚路口穿越新支脉。
    sl = np.s_[1050:1910,1250:1650]
    grade,cost = routes.travel_cost(h[sl]*0.5)
    cost[:3,:] = cost[-3:,:] = cost[:,:3] = cost[:,-3:] = np.inf
    width = cost.shape[1]
    origin = np.array([X0+12500,Y0+10500])
    costs = cost.ravel().tolist()

    def index(xy):
        """返回局部路网的网格下标。"""
        i,j = np.rint((np.asarray(xy)-origin)*0.1).astype(int)
        return int(j*width+i)

    def junction(x,y):
        """让多岔路口落在附近的平缓谷地。"""
        i,j = np.rint((np.array([x,y])-origin)*0.1).astype(int)
        c,r = np.meshgrid(np.arange(i-21,i+22),np.arange(j-21,j+22))
        value = cost[r,c]+0.00034*((r-j)**2+(c-i)**2)
        pos = int(value.argmin())
        return (origin+10*np.array([c.flat[pos],r.flat[pos]])).tolist()

    def connect(start,end):
        """保留道路端点，让路肩避开岸线与陡坡。"""
        path = np.array(routes.find_path(index(start),index(end),costs,width))
        xy = np.column_stack((path%width,path//width)).astype(float)
        xy[0],xy[-1] = (np.array([start,end])-origin)*0.1
        return np.round(routes.soften(xy,grade,cost)*10+origin,2).tolist()

    bridge,gate = lines[8][0],lines[8][-1]
    east,foot = lines[11][0],lines[11][-1]
    fork = junction(3958,11554)
    lines[8] = connect(bridge,gate)
    # 从桥东的山脚支路分出一条短路，与湖东驿道相连。
    branch = min(lines[8],key=lambda p:(p[0]-4338)**2+(p[1]-11014)**2)
    lines[9] = connect(branch,fork)
    lines[10] = connect(fork,east)
    lines[11] = connect(east,foot)
    lines[16] = connect(bridge,fork)
    (OUT/"roads.json").write_text(json.dumps(lines,separators=(",",":")),encoding="utf-8")


if __name__=="__main__":
    OUT.mkdir(exist_ok=True)
    if "--terrain" not in sys.argv and "--roads" not in sys.argv:
        plan()
    if "--plan" not in sys.argv and "--roads" not in sys.argv:
        terrain()
    if "--plan" not in sys.argv:
        network()

"""按原设计稿放大大陆腹地，保持白石城原位，在天柱山开辟雪谷与两处洞口。"""
import json
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image
from shapely import Polygon, contains_xy

from build_height import smooth, outline
import routes


# 世界坐标和标高均为米。数组行朝南，列朝东。
SAVED = Path(__file__).resolve().parents[2] / "Saved"
OLD, OUT = SAVED / "WorldBuild", SAVED / "Continent30"
X0, Y0, STEP = -3712.00, -1536.00, 10.00
X = X0 + STEP * np.arange(1537, dtype=np.float32)[None, :]
Y = Y0 + STEP * np.arange(3201, dtype=np.float32)[:, None]
SIZE = Y.size, X.size
BX, BY = 3908.00, 10894.00
HIGH, LOW = (6268.00, 12004.00, 920.00), (5048.00, 10204.00, 140.00)


def transform(points):
    """城市半岛保留原比例，在北谷以南逐渐展开大地。"""
    x, y = np.array(points, np.float32).T
    wide = np.maximum(smooth(100, 470, y), smooth(420, 860, abs(x + 50)))
    return np.column_stack(((x + 50) * (1 + 1.65 * wide) - 50,
                            y + 4.65 * np.maximum(0, y - 124) + 211*smooth(4800,5290,y)))


def warp_polygon(points):
    """先插入过渡带的采样点，防止城市周边海岸受长边远端缩放牵拉。"""
    pts = np.asarray(points)
    poly = []
    for a, b in zip(pts, np.roll(pts, -1, axis=0)):
        for t in np.linspace(0, 1, int(np.linalg.norm(b - a) / 70) + 1, endpoint=False):
            poly.append(a + t * (b - a))
    return Polygon(transform(poly)).simplify(2.00)


def waves(seed, span):
    """不同波长和方向的波形叠加为连续的地貌扰动。"""
    rng = np.random.default_rng(seed)
    z = np.zeros(SIZE, np.float32)
    for i in range(7):
        a = (i + rng.random()) * np.pi / 7
        k = math.tau * rng.uniform(0.72, 1.32) / span
        z += np.sin(X * (k * math.cos(a)) + Y * (k * math.sin(a)) + rng.uniform(0, math.tau))
    return np.tanh(z * 0.26)


def distance(poly, x, y, cap, pad=490):
    """按各段包围盒分块计算距离。闭合多边形内为正，折线始终返回正值。"""
    d2 = np.full(SIZE, cap**2, np.float32)
    closed = isinstance(poly, Polygon)
    ring = np.asarray(poly.exterior.coords if closed else poly, np.float32)
    for (a, b), (c, d) in zip(ring, ring[1:]):
        i, k = np.searchsorted(X[0], (min(a, c) - cap - pad, max(a, c) + cap + pad))
        j, l = np.searchsorted(Y[:, 0], (min(b, d) - cap - pad, max(b, d) + cap + pad))
        dx, dy = x[j:l, i:k] - a, y[j:l, i:k] - b
        u, v = c - a, d - b
        t = np.clip((dx*u + dy*v) / max(u*u + v*v, 1e-8), 0, 1)
        win = d2[j:l, i:k]
        np.minimum(win, (dx - u*t)**2 + (dy - v*t)**2, out=win)
    np.sqrt(d2, out=d2)
    if closed:
        d2[~contains_xy(poly, x, y)] *= -1
    return d2


def river_path(points):
    """由设计稿两岸的对应点推导河心，局部调整流向，让石桥垂直跨过河心。"""
    z = transform(points)
    ctrl = np.array([(z[4] + z[5]) / 2, (z[3] + z[7]) / 2,
                     [BX - 180, BY], [BX + 180, BY], (z[2] + z[8]) / 2,
                     (z[1] + z[9]) / 2, (z[0] + z[10]) / 2])
    # 圆滑河道转折，河口端点伸入海里。
    for _ in range(3):
        a, b = ctrl[:-1], ctrl[1:]
        ctrl = np.vstack((ctrl[:1], np.stack((0.86*a+0.14*b, 0.14*a+0.86*b), axis=1).reshape(-1, 2),
                          ctrl[-1:]))
    return ctrl


def snow_axis(y):
    """盘山路从死亡沙漠东缘向北盘旋，进入谷口后正对高处洞门。"""
    t = np.clip((y - 12804) / 3800, 0, 1)
    center = HIGH[0] - 1390 * smooth(0, 1, t)
    swing = 192 * np.sin(8 * np.pi * t) * smooth(0, 0.11, t) * smooth(1, 0.89, t)
    return center + swing + 52 * np.sin(np.pi * smooth(12104, 12804, y))


def mountains(h, texture, medium, fine):
    """塑造天柱山主峰、侧脊及贯穿雪线的可行走谷底。"""
    sl = np.s_[720:1900, 760:1230]
    x, y = X[:, 760:1230], Y[720:1900]
    m, n, r = medium[sl], fine[sl], texture[sl]
    part = h[sl]
    # 山核和卫峰错列，放射状沟壑从峰顶向外展开。取外包络避免山脊重叠抬升。
    peaks = [
        (6668,10944,2080,1840,3110), (6428,9874,1640,1430,2550),
        (6858,8894,1410,1260,2100), (7088,11634,1740,1030,2450),
        (6908,12634,1650,1010,1960), (6728,13774,1390,1050,2130),
        (6508,14914,1070,910,2150), (5848,11994,1280,1250,2190),
        (5618,12834,1250,1050,1910), (5458,13834,960,930,1730),
    ]
    for i, (cx, cy, height, rx, ry) in enumerate(peaks):
        u, v = (x-cx)/rx, (y-cy)/ry
        a = np.arctan2(v, u)
        d = np.hypot(u, v)
        flute = 0.090*np.sin(5*a+i) + 0.047*np.sin(9*a+2*d+3*i) + 0.026*np.sin(14*a+d)
        d *= 1 + flute + 0.095*m + 0.032*n
        shape = np.clip(1-d, 0, 1)
        raised = height*shape**1.27 + smooth(0, 0.25, shape)*(90*r + 42*m + 15*n)
        np.maximum(part, raised, out=part)

    # 平缓的雪盆由两侧山脊围合，谷道底角随海拔向外展开。
    center = snow_axis(y)
    descent = smooth(12754, 16604, y)
    floor = 920 - 878 * descent
    margin = np.abs(x-center)
    inner = 75 + 122*smooth(14304, 13404, y)
    floor = floor + (4*m + 1*n + 13*(margin / 245)**2)*smooth(23, 125, margin)
    blend = smooth(inner+380, inner, margin) * smooth(11744,11994,y) * smooth(16894,16604,y)
    part += (floor - part) * blend
    # 岩穴山脚前庭通过缓坡接入沙漠侧驿道。
    d = np.hypot((x-LOW[0])/760, (y-LOW[1])/550)
    part += (LOW[2] - part)*smooth(1,0.13,d)*smooth(LOW[0]+300,LOW[0]+30,x)


def opening(h, high):
    """校平洞前广场，让地表在洞檐后迅速升高，返回待删除的两个格子。"""
    x, y, z = HIGH if high else LOW
    i, j = int((x-X0)/STEP), int((y-Y0)/STEP)
    u, v = X[:,i-45:i+46]-x, Y[j-45:j+46]-y
    side, depth = (u, -v) if high else (v, u)
    patch = h[j-45:j+46,i-45:i+46]
    level = smooth(128,48,abs(side)) * smooth(-138,-54,depth)*smooth(100,20,depth)
    patch += (z-patch)*level
    # 岩檐中间净高 25.00 米，两侧的石壁逐渐过渡成天然高地。
    roof = z+25 + 0.22*depth + 2*np.sin(side*0.12)
    hall = 92*smooth(30,95,depth)
    factor = smooth(0,10,depth)*smooth(405,240,depth)*smooth(112+hall,33+hall,abs(side))
    patch += np.maximum(0,roof-patch)*factor
    return (i-1,j-1,i+1,j) if high else (i,j-1,i+1,j+1)


def port(h, masks=None):
    """北部旧地坪对齐原网格顶点，外层留渐变环接入大陆新地形。"""
    a, b = int((-1152-X0)/STEP), int((-896-Y0)/STEP)
    old = np.load(OLD/"height.npy")[::2,::2]
    box = np.s_[b:b+old.shape[0],a:a+old.shape[1]]
    s = smooth(720,410,abs(X[:,box[1]]+50))*smooth(530,75,Y[box[0]])
    if masks is None:
        h[box] = h[box]*(1-s)+old*s
    else:
        biome = np.asarray(Image.open(OLD/"biome.png"))[::2,::2]
        masks[box] = np.rint(masks[box]*(1-s[...,None])+biome*s[...,None]).astype(np.uint8)


def terrain():
    """生成独立高程及群系数据。世界边缘在海底，所有河湖使用同一海平面。"""
    points = {p["name"]:p["points"] for p in json.loads((OLD/"layout.json").read_text("utf-8-sig"))}
    lands = {k:warp_polygon(v) for k,v in points.items()}
    land = Polygon(lands["勇者大陆"].union(lands["海港城市-白石城"]).exterior)
    wx = 272*waves(21,2210)+138*waves(22,880)+51*waves(23,335)+12*waves(24,122)
    wy = 272*waves(25,2050)+138*waves(26,970)+51*waves(27,318)+12*waves(28,113)
    local = smooth(410,1280,np.hypot(X+50,Y+410))
    coast = distance(outline(land,330),X+local*wx,Y+local*wy,620)
    del local

    near_bridge = np.hypot(X-BX,Y-BY)
    bend = 0.32*smooth(130,470,near_bridge)
    rx, ry = X+wx*bend, Y+wy*bend
    lake = -distance(outline(lands["湖泊1"],225),rx,ry,450)
    stream = distance(river_path(points["河流1"]),rx,ry,580)
    broad, mid, fine = waves(29,2380), waves(30,610), waves(31,151)
    stream -= 46 + (14+11*mid)*smooth(120,360,near_bridge) + 87*smooth(1600,780,X)
    # 连通湖泊北口和主河，保留湾内浅滩。
    junction = distance([(3230,10980),(3278,11284),(3218,11704)],rx,ry,540)-114
    bank = np.minimum(lake,np.minimum(stream,junction))
    del rx,ry,bend,stream,junction,lake
    dry = np.minimum(coast,bank)

    mx,my = X+wx*0.36,Y+wy*0.36
    woods,plain = np.zeros(SIZE,np.float32),np.zeros(SIZE,np.float32)
    for name,poly in lands.items():
        if name.startswith(("森林","普通平原")):
            target = woods if name.startswith("森林") else plain
            np.maximum(target,smooth(-146,186,distance(poly,mx,my,190)),out=target)
    sand = smooth(-130,110,distance(lands["死亡沙漠"],mx,my,135))
    white = distance(lands["白石山"],mx,my,900)
    pillar = distance(lands["天柱山山脉"],mx,my,900)
    del mx,my,wx,wy
    h = 38 + 22*broad + 11*mid + 1.6*fine
    h += woods*(33 + 18*mid + 3*fine)
    h += plain*(14 + 4*broad + 1.2*mid - h)
    wind = (X + 0.34*Y + 163*broad + 41*mid)*math.tau/197
    dunes = (0.5+0.5*np.sin(wind+0.27*np.sin(wind)))**2
    h += sand * (13+8*mid)*dunes * smooth(65,220,bank)
    del plain,dunes,wind
    crag = (1-np.abs(waves(33,385)+0.12*fine))**2
    backbone = np.maximum(480*smooth(-300,680,white),770*smooth(-420,885,pillar))
    backbone *= 0.65 + broad*0.33 + mid*0.24 + 0.31*crag
    h += backbone + smooth(70,180,backbone)*(17*fine+5*waves(34,79))
    mountains(h,crag-0.35,mid,fine)
    del crag,backbone,white,pillar
    # 各区域平缓入水，桥面以下保留通航净空，桥台末端埋入岸坡。
    width = np.where(bank<coast, 160 + 138*smooth(60,180,h), 310 + mid*80)
    t = np.clip(dry/width,0,1)
    h = h*t*t*(3-2*t) + 0.070*width*t*(1-t)**2
    h += np.minimum(np.clip(coast*0.14,-58,0),np.clip(bank*0.13,-15,0))
    end = np.abs(Y-BY)
    bridge_grade = np.clip((end-47)*0.19,-8.50,20.00)
    h += (bridge_grade-h)*smooth(168,36,np.abs(X-BX))*smooth(252,105,end)
    port(h)
    holes = [opening(h,True),opening(h,False)]
    h = h.astype("<f4")
    assert np.isfinite(h).all() and h[[0,-1],:].max()<0 and h[:,[0,-1]].max()<0
    np.savetxt(OUT/"holes.txt",holes,fmt="%d")
    h.tofile(OUT/"height.bin")
    np.save(OUT/"height.npy",h)
    slope = np.hypot(*np.gradient(h,STEP))
    rock = np.maximum(smooth(0.46,1.04,slope+0.11*fine),0.79*smooth(210,630,h+50*mid))
    shore = smooth(6.40,1.50,h+0.51*fine)*smooth(0.84,0.42,slope)
    sand *= smooth(6,67,dry)*smooth(400,130,h)
    woods *= smooth(13,61,dry)*smooth(0.80,0.40,slope)*(1-sand)*smooth(690,410,h)
    masks = np.rint(255*np.stack((sand,woods,rock,shore),axis=-1)).astype(np.uint8)
    port(h,masks)
    Image.fromarray(masks).save(OUT/"biome.png")
    print(f"最高海拔 {h.max():.2f} 米，陆地 {(h>0).sum()*0.0001:.2f} 平方公里",flush=True)


# 东部平原与北森林由山脉分隔，从白石城东门沿海滨栈道前往。
PIER_A, PIER_B = (158, -586), (268, -256)


def roadways(h):
    """主驿道绕开水、陡崖与高山，入山支线沿已校平的盘山路和谷底展开。"""
    grade, cost = routes.travel_cost(h * 0.5)
    keys = {n:p for n,p in zip(routes.ANCHORS,transform(list(routes.ANCHORS.values())))}
    # 近城第一段复用既有林间小路，东部改走主峰以东的平原。
    old = json.loads((OLD/"roads.json").read_text("utf-8"))["白石城·北林"][:109]
    keys.update({"城后":old[-1], "滨道":PIER_B, "北桥头":(BX,BY-100), "南桥头":(BX,BY+100),
                 "山脚":(LOW[0]-60,LOW[1]), "盘山口":(4888,16604), "东部平原":(8658,8994),
                 "沙漠腹地":(4428,12604), "西岸":(2058,12644)})
    width = h.shape[1]
    nodes = {}
    for name,(x,y) in keys.items():
        i,j = int(round((x-X0)/STEP)), int(round((y-Y0)/STEP))
        if name not in {"城后","滨道","北桥头","南桥头","山脚","盘山口","白石城"}:
            c,r = np.meshgrid(np.arange(i-22,i+23),np.arange(j-22,j+23))
            loss = cost[r,c] + 0.00032*((c-i)**2+(r-j)**2)
            i,j = int(c.flat[loss.argmin()]),int(r.flat[loss.argmin()])
        assert np.isfinite(cost[j,i]), name
        nodes[name] = j*width+i
    result = [old, [[40,-582],[93,-582],PIER_A,PIER_B], [[BX,BY-100],[BX,BY+100]]]
    chains = [
        ["城后","北林","北沙原","北桥头","河口林","北林"],
        ["南桥头","山脚","沙漠腹地","湖东","盘山口","南沙原","湖滨平原","西林","南林"],
        ["南桥头","湖东","湖滨平原","西岸","西林"],
        ["滨道","东林","东部平原"],
    ]
    costs = cost.ravel().tolist()
    for chain in chains:
        for a,b in zip(chain,chain[1:]):
            print(a,b,flush=True)
            indices = np.array(routes.find_path(nodes[a],nodes[b],costs,width))
            points = np.column_stack((indices % width,indices // width)).astype(float)
            if a == "城后":
                points[0] = (np.asarray(old[-1])-[X0,Y0])/STEP
            xy = routes.soften(points,grade,cost)*STEP+[X0,Y0]
            result.append(np.round(xy,2).tolist())
    result.append([keys["山脚"],LOW[:2]])
    y = np.arange(16604,12003,-5)
    result.append([keys["盘山口"]] + np.round(np.column_stack((snow_axis(y),y)),2).tolist())
    # 围雪谷一周的散步环线，在南北两端与主路相交。
    angle = np.linspace(0,math.tau,361)
    hy = 12654+460*np.cos(angle)
    loop = np.column_stack((snow_axis(hy)+155*np.sin(angle),hy))
    result.append(np.round(loop,2).tolist())
    (OUT/"roads.json").write_text(json.dumps(result,separators=(",",":")),encoding="utf-8")
    return result


def structures(h):
    """为地编器导出连续桥面、白石城海滨栈道和天柱山的蓝金旗标。"""
    records = []

    def ground(x,y):
        """查询对角线剖分后的实际三角形地表，不随岸边陡坡抬高桥台。"""
        u,v = (x-X0)/STEP,(y-Y0)/STEP
        i,j = int(u),int(v)
        a,b = u-i,v-j
        return (float(h[j,i])*(1-max(a,b)) + float(h[j+1,i+1])*min(a,b)
                + float(h[j,i+1])*max(a-b,0) + float(h[j+1,i])*max(b-a,0))

    def place(zone,mesh,color,x,y,z,w,d,height,yaw=0,pitch=0,roll=0):
        """保存实例的用途、网格、颜色和米制世界变换。"""
        nums = x,y,z,w,d,height,yaw,pitch,roll
        records.append("\t".join([zone,mesh,color]+[f"{v:.5f}" for v in nums]))

    dx,dy = BX-routes.BRIDGE_X, BY-(routes.BEGIN+routes.END)/2

    def river(mesh,color,x,y,*args):
        """旧拱桥等比例平移，由新河床高程重新确定每座桥墩的高度。"""
        place("跨河石桥",mesh,color,x+dx,y+dy,*args)

    routes.bridges(river,lambda x,y:ground(x+dx,y+dy))
    east,north = np.subtract(PIER_B,PIER_A)
    total = math.hypot(east,north)
    yaw = math.degrees(math.atan2(north,east))
    a,b = east/total,north/total

    def timber(color,t,offset,base,length,width,height):
        """栈道顺岸延伸，两端埋入原岸坡，木桩底端深入海床。"""
        x,y = PIER_A[0]+t*a-offset*b,PIER_A[1]+t*b+offset*a
        if base is None:
            base = ground(x,y)-0.85
            height -= base
        place("海滨栈道","cube",color,x,y,base+height/2,length,width,height,yaw)

    wood,gold,rail = "725044","E3B34C","B68552"
    timber(wood,175,0,4.38,334,7.10,0.32)
    for i in range(404):
        timber(rail,15+i*0.80,0,4.68,0.78,6.94,0.03)
    for side in (-1,1):
        t = side*3.34
        timber(wood,177,t,4.05,310,0.35,0.41)
        timber(wood,177,t,5.04,294,0.13,0.10)
        timber(rail,177,t,5.60,294,0.23,0.14)
        for i in range(50):
            timber(wood,30+6*i,t,None,0.30,0.30,5.82)
            timber(rail,30+6*i,t,5.82,0.37,0.37,0.12)
            if i % 7 == 0:
                timber("43596A",30+6*i,t,5.94,0.15,0.15,1.44)
                timber(gold,30+6*i,t,7.38,0.34,0.34,0.46)
                timber("205687",30+6*i,t,7.84,0.49,0.49,0.12)

    def beacon(x,y,yaw,side):
        """蓝金旗面配菱形纹章，石塔的灯尖和横向伸出的旗帜便于远眺。"""
        z = ground(x,y)
        c,s = math.cos(math.radians(yaw)),math.sin(math.radians(yaw))

        def element(color,offset,base,w,d,size,mesh="cube",roll=0):
            """沿塔的横向依次布置旗帜和塔顶。"""
            place("天柱山路标",mesh,color,x-offset*s*side,y+offset*c*side,z+base+size/2,
                  w,d,size,yaw,0,roll)

        stone,trim,blue = "D6D3C5","F4EDDE","205687"
        element(stone,0,-1.50,2.66,2.66,2.20)
        element(trim,0,0.70,2.30,2.30,0.26)
        element(stone,0,0.96,1.52,1.52,9.08)
        element(trim,0,10.04,2.26,2.26,0.34)
        element(gold,0,10.38,1.22,1.22,1.48)
        element(blue,0,11.86,3.14,3.14,1.82,"cone")
        element(gold,0,13.68,0.40,0.40,0.62,"sphere")
        element(wood,1.94,9.26,0.18,3.61,0.16)
        element(blue,2.22,4.56,0.08,2.36,4.70)
        element(gold,2.22,6.78,0.12,1.01,1.01,roll=45)
        element(gold,2.22,4.62,0.12,2.38,0.18)

    for side in (-1,1):
        beacon(4998,LOW[1]+side*7.50,0,side)
        beacon(float(snow_axis(16520))+side*8.00,16520,-90,side)
    (OUT/"bridge.tsv").write_text("\n".join(records)+"\n",encoding="utf-8")


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    if "--roads" not in sys.argv and "--structures" not in sys.argv:
        terrain()
    field = np.load(OUT/"height.npy")
    if "--structures" not in sys.argv:
        roadways(field)
    structures(field)

"""山脚晶洞与雪谷星殿。两端都可从山门步行游览，由山腹中的双向升降台连接。"""

import json
import math
import random
from pathlib import Path


# 米制实例坐标。t 正方向入山，u 为横向，局部原点在洞口与高程网格交线。
OUT = Path(__file__).resolve().parents[2] / "Saved" / "Continent30"
SNOW = (6268.0, 12004.0, 920.0)
FOOT = (5048.0, 10204.0, 140.0)
# 室内配色，共用几何按实例上色。正号标记魔法发光装饰。
STONE, LIGHT, DEEP = "A7ACAE", "E5DFCB", "425169"
BLUE, GOLD, WOOD = "285473", "C69B52", "785848"
WARM, AQUA, LILAC = "+FFCE78", "+53DCFC", "+AD85ED"
VAULT, HALO, GEM, STAR = "星殿拱肋", "星环", "晶石", "星徽"
BOULDER = ("裂岩甲", "裂岩乙")
STONY = ("455165", "5E6778", "6C7485", "526372", "82808A")
TILES = ("B8B8B1", "B7B6AD", "AEB1AC", "BCC1BE")


def prototype():
    """创建共用的封闭石拱、星徽、棱晶和山岩，所有面朝外。"""
    models = {}
    rng = random.Random(78831)

    def save(name, verts, panels):
        """按 UE 顺时针正面约定三角化，每片以其体内参照点检查绕向。"""
        faces = []
        for polygon, interior in panels:
            for b, c in zip(polygon[1:], polygon[2:]):
                a = polygon[0]
                u = [m-n for m,n in zip(verts[b],verts[a])]
                v = [m-n for m,n in zip(verts[c],verts[a])]
                q = [m-n for m,n in zip(verts[a],interior)]
                facing = sum((u[i-2]*v[i-1]-u[i-1]*v[i-2])*q[i] for i in range(3))
                faces.append([a,c,b] if facing > 0 else [a,b,c])
        models[name] = {"verts": verts, "faces": faces}

    for name, half, r in [(VAULT, True, 0.90), (HALO, False, 0.971)]:
        verts, panels = [], []
        count = 36 if half else 72
        for j in range(count + int(half)):
            a = j * math.pi / 36
            for x, radius in ((-0.5,1),(-0.5,r),(0.5,r),(0.5,1)):
                verts.append([x, radius*math.cos(a), radius*math.sin(a)])
        for i in range(count):
            a = (i+0.5) * math.pi / 36
            center = (0, (1+r)*0.5*math.cos(a), (1+r)*0.5*math.sin(a))
            m, n = i*4, ((i+1)*4) % len(verts)
            for j in range(4):
                k = (j+1) % 4
                panels.append(([m+j,m+k,n+k,n+j],center))
            if half and i in (0, count-1):
                start = m if i == 0 else n
                panels.append((list(range(start, start+4)),center))
        save(name, verts, panels)

    # 垂直八芒星，菱形切面在两侧都能看到。
    verts = [[-0.5,0,0],[0.5,0,0]]
    for i in range(16):
        a = i*math.tau/16
        r = (1,0.23,0.58,0.23)[i%4]
        verts.append([0, r*math.cos(a), r*math.sin(a)])
    save(STAR, verts, [([j,2+i,2+(i+1)%16],(0,0,0)) for j in (0,1) for i in range(16)])

    for name in (GEM, *BOULDER):
        crystal = name == GEM
        n = 6 if crystal else 9
        rings = [(-0.33,0.50),(0.28,0.50)] if crystal else [
            (-0.39,0.32),(-0.17,0.47),(0.13,0.50),(0.37,0.34)]
        verts, panels = [[0,0,-0.5],[0,0,0.5]], []
        for z, radius in rings:
            for i in range(n):
                a = (i + (0 if crystal else rng.uniform(-0.18,0.18))) * math.tau / n
                r = radius if crystal else radius * rng.uniform(0.75,1.08)
                verts.append([r*math.cos(a), r*math.sin(a), z if crystal else z+rng.uniform(-0.05,0.05)])
        for i in range(n):
            m, k = 2+i, 2+(i+1)%n
            panels.append(([0,m,k], (0,0,0)))
            for _ in rings[1:]:
                panels.append(([m,k,k+n,m+n],(0,0,0)))
                m, k = m+n, k+n
            panels.append(([1,m,k],(0,0,0)))
        save(name, verts, panels)
    return models


def chamber(high, rows, lights, points):
    """构筑一个入口、带支路的地下城和一座升降台，避免隔墙穿过可行走入口。"""
    ox, oy, oz = SNOW if high else FOOT
    heading = -90 if high else 0
    area = "雪谷" if high else "山脚"
    key = "high" if high else "low"
    side = 1 if high else -1
    seed = random.Random(1748 if high else 7231)
    zone = area+"山门"
    white = "F4F9FF" if high else STONE
    soul = AQUA if high else LILAC
    tone = "D5E9FF" if high else "CEC9FE"
    # 地坪比整平面略高，走出室外不会被高程网格挡住。
    entrance = 0.14
    base = -9.94 if high else -5.26
    deep = base - 6.12

    def world(t, u, z):
        """局部入山方向变换到 UE 世界坐标。"""
        dx, dy = (u,-t) if high else (t,u)
        return [round(ox+dx,4),round(oy+dy,4),round(oz+z,4)]

    def part(mesh, color, t, u, z, sx, sy, sz, yaw=0, pitch=0, roll=0):
        """输出带原型、颜色、旋转和尺寸的实例。"""
        assert min(sx,sy,sz) > 0
        values = (*world(t,u,z),sx,sy,sz,heading+yaw,pitch,roll)
        rows.append("\t".join([zone,mesh,color,*(f"{k:.4f}" for k in values)]))

    def box(color, t, u, bottom, w, d, h, yaw=0):
        """从指定底面放置实体石块。"""
        part("cube",color,t,u,bottom+h/2,w,d,h,yaw)

    def disc(color, t, u, bottom, diameter, h):
        """圆柱形承台与装饰轮缘。"""
        part("cylinder",color,t,u,bottom+h/2,diameter,diameter,h)

    def point(t, u, z, color, lumen, reach):
        """同分区点光，单位为流明和米。"""
        lights.append([zone,*world(t,u,z),color,lumen,reach])

    def check(t,u,z):
        """记录可用短射线抽验的地面点。"""
        points["checks"].append(world(t,u,z))

    def gild(t,u,z,r,glow=False):
        """悬浮的双环星徽，同时标示山门、主厅和升降台。"""
        part(HALO, GOLD,t,u,z,0.10*r,r,r)
        part(HALO, soul,t,u,z,0.06*r,0.93*r,0.93*r)
        part(STAR, WARM if glow else GOLD,t,u,z,0.40*r,0.88*r,0.88*r)
        part(GEM, soul,t-r*0.23,u,z,0.30*r,0.30*r,0.57*r)

    def pillar(t, u, z, h, d=1.6, white_cap=False):
        """带基座、石节缝与镶金柱头的承重柱。"""
        box(DEEP,t,u,z-0.04,1.36*d,1.36*d,0.45)
        box(STONE,t,u,z+0.4,1.22*d,1.22*d,0.54)
        disc(GOLD,t,u,z+0.93,1.18*d,0.12)
        disc(LIGHT,t,u,z+1,d,h-1.64)
        for v in range(3,int(h-1),3):
            disc(STONE,t,u,z+v,1.015*d,0.06)
        disc(GOLD,t,u,z+h-0.69,1.10*d,0.17)
        box(white if white_cap else LIGHT,t,u,z+h-0.54,1.35*d,1.35*d,0.56)

    def arch(t,u,z,r,wall=5,crown=5,d=1.25, ornate=False):
        """双柱之间保留完整净高，拱肋不使用堵住拱门的凸包。"""
        for direction in (-1,1):
            pillar(t,u+direction*r*0.95,z,wall,d)
        part(VAULT, LIGHT,t,u,z+wall,d,r,crown)
        if ornate:
            part(VAULT, GOLD,t,u,z+wall,d*1.04,r*0.975,crown*0.975)
            part(VAULT, LIGHT,t,u,z+wall,d*1.10,r*0.960,crown*0.960)
            box(GOLD,t,u,z+wall+0.82*crown,d*1.18,d*0.55,crown*0.20)

    def lantern(t,u,z,color=WARM):
        """小石柱上的多面魔灯。"""
        box(STONE,t,u,z,0.9,0.9,0.32)
        box(DEEP,t,u,z+0.31,0.49,0.49,1.35)
        box(GOLD,t,u,z+1.65,0.71,0.71,0.13)
        part(GEM,color,t,u,z+2.22,0.45,0.45,0.92)
        part(HALO,GOLD,t,u,z+2.24,0.07,0.39,0.57)

    def geode(t,u,z,h, cool=True):
        """从共用岩基向外长出的彩色晶簇，少量发光切面勾出形状。"""
        part(seed.choice(BOULDER),DEEP,t,u,z,h*0.93,h*0.89,h*0.34,seed.uniform(0,360))
        colors = ("25819F","326EB2","52ACB9",AQUA) if cool else ("765FA7","696FBB","9270B3",LILAC)
        for i in range(8):
            a = i*math.tau/7
            size = h * (1 if not i else seed.uniform(0.37,0.70))
            r = 0 if not i else h*seed.uniform(0.19,0.27)
            tilt = 0 if not i else seed.uniform(12,26)
            part(GEM, colors[i%4], t+r*math.cos(a),u+r*math.sin(a),
                 z+0.39*size,size*0.28,size*0.27,size,math.degrees(a),-tilt)

    def floor(a,b,u,width,z,tiles=False,natural=False):
        """整块承重基面加薄石板，跨门槛时没有不规则碰撞缝。"""
        box(DEEP if tiles else (STONY[1] if natural else STONE),
            (a+b)/2,u,z-1.1,b-a,width,1.07 if tiles else 1.10)
        if tiles:
            nx, ny = math.ceil((b-a)/3.9), math.ceil(width/3.0)
            w, d = (b-a)/nx,width/ny
            for i in range(nx):
                for j in range(ny):
                    box(seed.choice(TILES),a+(i+0.5)*w,u-width/2+(j+0.5)*d,
                        z-0.04,w-0.012,d-0.012,0.04)

    def boundary(a,b,u,lo,hi,openings=(),cross=False,rock=False):
        """砌出有指定门洞的墙，门洞上方有实心过梁。"""
        cursor = a
        for pos,r,top in (*sorted(openings), (b,0,hi)):
            for left,right,base_z in ((cursor,pos-r,lo),(pos-r,pos+r,top)):
                if right <= left or hi <= base_z:
                    continue
                x = (left+right)/2
                t,v = (u,x) if cross else (x,u)
                width = right-left
                box(STONY[0] if rock else DEEP,t,v,base_z,
                    1.92 if cross else width,width if cross else 1.92,hi-base_z)
                if not rock and hi-base_z > 5:
                    for dz,depth,h,col in [(0.22,2.22,0.50,STONE),(2.45,2.08,0.11,GOLD),
                                            (2.62,2.10,0.14,STONE),(hi-base_z-1,2.30,0.58,STONE)]:
                        box(col,t,v,base_z+dz,depth if cross else width,width if cross else depth,h)
            cursor = pos+r

    def ceiling(a,b,u,width,z):
        """通长厚顶封住日光与门楣上方的空隙。"""
        box(DEEP,(a+b)/2,u,z,b-a+1.98,width+1.98,1.80)

    def band(a,b,u,z,col=GOLD):
        """导向镶线高差不足一厘米。"""
        box(col,(a+b)/2,u,z+0.001,b-a,0.10,0.008)

    def stairs(a,b,z0,z1,width):
        """踏步高 0.18 米，每七级设平台，左右灯列指向下方大厅。"""
        n = round((z0-z1)/0.18)
        lengths = [3.2 if j%7 == 0 else 0.67 for j in range(n)]
        scale = (b-a)/sum(lengths)
        cursor = a
        for j, length in enumerate(lengths):
            stop = cursor+length*scale
            z = z0 + (z1-z0)*j/n
            box(TILES[j%4],(cursor+stop)/2,0,z1-1,stop-cursor,width,z-z1+1)
            if j%7 == 0:
                for s in (-1,1):
                    lantern((cursor+stop)/2,s*(width/2-2.6),z)
                    band(cursor,stop,s*2.4,z)
            if j == n//2:
                check((cursor+stop)/2,0,z)
            cursor = stop
        for s in (-1,1):
            boundary(a,b,s*width/2,z1-1,z0+12)
        ceiling(a,b,0,width,z0+12)
        for t in range(a+6,b,16):
            z = z0+(z1-z0)*(t-a)/(b-a)
            point(t,0,z+6.2,"FFE3BB",9800,23)
            arch(t,0,z-1,width/2-0.65,6.50,5.3)

    # 巨拱覆盖高程图切去的两格斜坡。前廊和门洞始终跟随地表分区。
    floor(-38,0,0,42,entrance,True)
    floor(0,36,0,20,entrance,True)
    ceiling(-1,36,0,22,13)
    for s in (-1,1):
        box(STONE,17.5,s*10.1,-1,39,4.8,21)
        box(STONE,1,s*14,-1,8,9,25)
        for z,w,d,h,col in [(0,10,10,2,DEEP),(2,9.2,9.3,0.5,LIGHT),
                              (19,9.5,9.6,0.45,GOLD),(22,10,10,1,white),
                              (24,10.5,10,0.55,white)]:
            box(col,1,s*14,z,w,d,h)
        box(BLUE,-3.10,s*14,5,0.22,4.8,12.5)
        part(STAR,GOLD,-3.34,s*14,14,0.15,1.86,2.38)
        for k in (-1,1):
            box(GOLD,-3.24,s*14+k*2.14,5,0.08,0.13,12.4)
        for t in (-33,-23,-13):
            pillar(t,s*16,entrance,8,2.1,True)
            lantern(t,s*8,entrance,soul)
        box(white,-23,s*16,8.1,23,3.4,1.0)
        box(GOLD,-23,s*16,8.15,23.2,3.5,0.12)
        band(-37,-1,s*5.4,entrance)
        geode(-9,s*11,entrance,4.5,high)
    # 高处雪冠与双重星环组成雪谷神殿的远景轮廓。
    box(LIGHT,4,0,13.0,13.6,21,10.8)
    box(GOLD,4,0,22.72,14.15,22.1,0.28)
    box(white,4,0,23.0,14.1,23.0,1.1)
    for t in (-4,5,18,32):
        arch(t,0,entrance,8.5,6,7.10,1.85,t==-4)
    gild(-3.22,0,18.00,4.35,True)
    for s in (-1,1):
        disc(BLUE,0,s*14,24.54,6.8,1.24)
        part(GEM,soul,0,s*14,29,1.94,1.94,7.32)
        part(HALO,GOLD,0,s*14,29,0.58,2.45,4.36)
        for t in (9,24):
            lantern(t,s*5.65,entrance)
    for t in (8,25):
        point(t,0,7,"FFE1BF",10000,24)
    points[key] = world(-33,0,entrance)
    check(6,0,entrance)
    check(30,0,entrance)
    zone = "山腹"+area+"石阶"
    # 门洞之后的变宽处加封边，避免光泄漏。
    boundary(-10,10,36,-1,14,[(0,7.5,12)],True)
    stairs(36,96,entrance,base,18)

    def rough(a,b,u,r,z,h,doors=()):
        """洞壁以互相穿插的岩层包围；松动岩片、石笋和垂石避开门洞。"""
        for s in (-1,1):
            for t in range(a+3,b-1,7):
                if any(ds == s and abs(t-dt) < 13 for dt,ds in doors):
                    continue
                for i in range(4):
                    shape = seed.choice(BOULDER)
                    d = seed.uniform(3.2,7.2)
                    span = seed.uniform(8,16)
                    part(shape,seed.choice(STONY),t,u+s*(r-1.32),z+h*(i+0.46)*0.25,
                         span,d,h*0.44,seed.uniform(-13,13),seed.uniform(-8,8))
                if seed.random()<0.56:
                    geode(t,u+s*(r-4.7),z,seed.uniform(2.2,6.7),s*side>0)
                for _ in range(3):
                    size = seed.uniform(0.3,1.7)
                    part(seed.choice(BOULDER),seed.choice(STONY),
                         t+seed.uniform(-3,3),u+s*seed.uniform(r-8,r-3),z+size*0.13,
                         size,size*1.08,size*0.9,seed.uniform(0,360))
            for t in range(a+3,b-1,12):
                for _ in range(4):
                    v = s*seed.uniform(r*0.24,r*0.92)
                    size = min(h-5,seed.uniform(1.6,8.6))
                    part("cone",seed.choice(STONY),t+seed.uniform(-1,1),u+v,
                         z+h-size*0.44,1+size*0.38,1+size*0.38,size,roll=180)
                part(seed.choice(BOULDER),seed.choice(STONY),t,u+s*r*0.48,z+h,
                     26,r*1.38,h*0.23,seed.uniform(-9,9))

    def room(a,b,u,r,z,h,doors=(),front=True,back=True,rock=False,drop=0):
        """房间纵向门位在中心，横向门由里程与左右侧指定。"""
        floor(a,b,u,r*2,z-drop,not rock,rock)
        ceiling(a,b,u,2*r,z+h)
        for sign in (-1,1):
            openings = [(dt,6.4,z+10) for dt,side_id in doors if sign==side_id]
            boundary(a-0.98,b+0.98,u+sign*r,z-drop-1,z+h+1,openings,rock=rock)
        for pos,opened in ((a,front),(b,back)):
            openings = [(u,7,z+11)] if opened else ()
            boundary(u-r,u+r,pos,z-drop-1,z+h+1,openings,True,rock)
        if rock:
            rough(a,b,u,r,z-drop,h+drop,doors)

    def walkway(a,b,z):
        """主路上的短通道连接两室，拱券分节且中央通路连续。"""
        floor(a,b,0,16,z,True)
        ceiling(a,b,0,16,z+11.8)
        for s in (-1,1):
            band(a,b,3.46*s,z)
            boundary(a,b,8*s,z-1,z+12)
        for t in range(a+3,b,11):
            arch(t,0,z,7,5.2,6,1)
            for s in (-1,1):
                lantern(t+1.35,s*6.01,z)
        for t in range(a+7,b,16):
            point(t,0,z+5.8,"FFEDCD",10800,23)

    def chest(t,u,z):
        """雕花宝匣为遗迹陈设，锁芯用蓝色晶石标记。"""
        box(WOOD,t,u,z,1.35,2.08,1.02)
        part("cylinder",BLUE,t,u,z+1.02,1.31,0.73,2.06,roll=90)
        for s in (-1,1):
            box(GOLD,t,u+s*0.78,z,1.39,0.11,1.02)
            part("cylinder",GOLD,t,u+s*0.78,z+1.02,1.37,0.76,0.11,roll=90)
        box(GOLD,t-0.71,u,z+0.76,0.10,0.36,0.34)
        part(GEM,AQUA,t-0.78,u,z+0.87,0.10,0.11,0.18)

    def altar(t,u,z):
        """星盘祭坛保留可拾阶而上的环形台面。"""
        for i in range(6):
            disc((DEEP,LIGHT,STONE)[i%3],t,u,z+i*0.16,13-i,0.16)
        part(HALO,GOLD,t,u,z+0.962,0.008,3.9,3.9,pitch=90)
        box(DEEP,t,u,z+0.96,1.4,2.4,0.82)
        box(GOLD,t,u,z+1.78,1.65,2.6,0.15)
        part(GEM,soul,t,u,z+3.65,0.81,0.81,2.60)
        part(HALO,GOLD,t,u,z+3.66,0.10,1.47,1.47)
        for d in (-1,1):
            lantern(t,u+d*2.8,z+0.96)

    def mural(t,u,z):
        """挂幡顶部的悬杆、纵向金线和光星图。"""
        box(GOLD,t,u,z+8,0.16,3.65,0.18)
        box(BLUE,t,u,z,0.09,3.05,8)
        for v in (-1.3,1.3):
            box(GOLD,t,u+v,z,0.12,0.08,8)
        box(GOLD,t,u,z+0.3,0.13,3.14,0.25)
        part(STAR,GOLD,t,u,z+5.55,0.52,1.20,1.50)

    # 在主厅两侧分别连接秘藏室和另一端回到主路的走廊。
    zone = "山腹"+area+("星辰大殿" if high else "月辉岩厅")
    room(96,194,0,32,base,29,[(142,1),(142,-1)],rock=not high)
    for s in (-1,1):
        for offset,col in ((3.60,GOLD),(3.86,BLUE)):
            band(96,194,offset*s,base,col)
    for t in (102,117,132,152,171,188):
        if high:
            arch(t,0,base,15.6,16.6,12.1,2.4,True)
            for s in (-1,1):
                pillar(t,29.5*s,base,16,1.88)
                part(VAULT,STONE,t,s*22.15,base+16,1.98,7.70,6.68)
                mural(t-1.45,14.8*s,base+6.6)
        else:
            for s in (-1,1):
                v = 13.5*s
                part(seed.choice(BOULDER),STONY[1],t,v,base+1.1,9,7,6)
                geode(t,v,base+1.82,seed.uniform(7,13),s*side>0)
        for s in (-1,1):
            lantern(t,s*8.8,base,WARM if high else AQUA)
            point(t,s*10.7,base+10.0,"FFE6C9" if high else (tone if s<0 else "BDDEFB"),25400,39)
    if high:
        # 三重天球仪悬于十字路口上方，地面的太阳纹饰可以直接走过。
        for s in (-1,1):
            part(HALO,GOLD,142,0,base+14,0.29,7.5,7.5,60*s,20*s)
        gild(142,0,base+14,6.6,True)
        part(HALO,GOLD,142,0,base+0.019,0.014,7.68,7.68,pitch=90)
        part(STAR,BLUE,142,0,base+0.024,0.016,6.90,6.90,pitch=90)
        for i in range(12):
            a = math.tau*i/12
            part("sphere",WARM,142+6.58*math.cos(a),6.58*math.sin(a),base+14,0.48,0.48,0.48)
    else:
        for s in (-1,1):
            t = 142+s*17
            for k in range(17):
                x = t+seed.uniform(-6,6)
                y = s*seed.uniform(18.0,24.0)
                h = seed.uniform(0.4,2.6)
                disc(LIGHT,x,y,base,0.18*h,h)
                part("sphere",AQUA if k%3 else LILAC,x,y,base+h,0.91*h,0.91*h,0.45*h)
    gild(192.6,0,base+17,3.6)
    check(113,0,base)
    check(142,28,base)
    check(175,0,base)

    zone = "山腹"+area+"古桥"
    walkway(194,222,base)
    # 地下泉湖为桥下独立景观；连续栏墙防止玩家误入不可返回的水池。
    room(222,314,0,33,base,29,rock=True,drop=12)
    box("226983",268,0,base-11.90,90,63,0.60)
    floor(222,314,0,14,base,True)
    for s in (-1,1):
        box(DEEP,268,s*6.68,base,92,0.64,1.22)
        box(LIGHT,268,s*6.68,base+1.22,92,0.76,0.24)
        band(222,314,s*3.42,base)
        for t in (222,240,258,276,294,312):
            box(STONE,t,s*6.50,base-12,1.92,1.18,13.62)
            lantern(t,s*6.54,base+1.60,WARM)
            if t < 312:
                part(VAULT,STONE,t+9,s*6.46,base-9,1.05,9.6,8.3,90)
                geode(t+8,s*17,base-12,seed.uniform(11,20),s<0)
        for t in (238,288):
            point(t,s*19,base+1,"85D8FF" if s<0 else "C0A6FF",42000,50)
        for k in range(40):
            # 小面积水纹和悬浮萤光种子。
            t, v = seed.uniform(225,310),s*seed.uniform(9,23)
            part("sphere","64B7C9",t,v,base-11.31,seed.uniform(0.4,3.8),0.26,0.06)
            d = seed.uniform(0.04,0.15)
            part("sphere",soul,t,v,base+seed.uniform(-6,6),d,d,d)
    for t in (231,251,271,291,307):
        point(t,0,base+7, "FFDEB6",15000,31)
    check(267,0,base)

    zone = "山腹"+area+"遗址"
    room(314,394,0,32,base,24,[(352,side)],rock=high)
    for t in (320,335,368,386):
        for s in (-1,1):
            # 保存中央步道，两侧以倒伏的柱身、断柱与水晶讲述遗迹历史。
            if (t==335 and s>0) or (t==368 and s<0):
                disc(STONE,t,12*s,base,2.70,3.24)
                part("cylinder",LIGHT,t+4,15*s,base+1.15,2.02,2.02,7.20,35*s,90)
                for j in range(5):
                    part(BOULDER[0],STONE,t+seed.uniform(-1,6),s*seed.uniform(8,13),base+0.1,
                         0.96,0.86,seed.uniform(0.36,1.1),seed.uniform(0,360))
            else:
                pillar(t,s*12,base,15.6,2.5)
                geode(t,s*18.8,base,4.8,s>0)
            lantern(t,s*6.2,base)
        point(t,0,base+8.5,"FFE9CD",24600,38)
    for s in (-1,1):
        band(314,394,s*3.42,base)
        point(352,s*16,base+9,tone,25200,36)
    altar(352,-side*15,base)
    check(352,0,base)
    arch(388,0,base,7.6,5.4,6.1,1.5,True)
    gild(393,0,base+16,3.40,True)

    zone = "山腹"+area+"支路"
    for t,sign,edge in [(142,side,64),(352,side,64),(142,-side,55)]:
        # 连桥由两端房间的门洞进入，地板严格相接。
        u0,u1 = sorted((sign*32,sign*edge))
        floor(t-7.4,t+7.4,(u0+u1)/2,u1-u0,base,True)
        for pos in (t-7.4,t+7.4):
            boundary(u0,u1,pos,base-1,base+12,(),True)
        ceiling(t-7.4,t+7.4,(u0+u1)/2,u1-u0,base+11.65)
        for u in (u0+4,u1-4):
            part(VAULT,STONE,t,u,base+5.1,1.30,6.90,6.45,90)
            for dt in (-6.20,6.20):
                pillar(t+dt,u,base,5.12,1.10)
                lantern(t+dt*0.76,u,base)
        point(t,(u0+u1)/2,base+7,"FFDEAD",17800,32)
        check(t,(u0+u1)/2,base)

    # 回廊跨过地下泉湖的侧后方，矮门、内龛与古代立碑串起另一路线。
    far = side*75
    room(130,364,far,11,base,15,[(142,-side),(352,-side)],False,False)
    for t in range(155,347,15):
        arch(t,far,base,9.5,7.8,6.4,1.7)
        lantern(t,far+side*6.75,base)
        if t%2:
            geode(t+5,far-side*7,base,seed.uniform(2.2,4.35),high)
        else:
            box(STONE,t+6,far-side*7,base,4.3,1.94,0.91)
            box(BLUE,t+6,far-side*7,base+0.91,2.14,1.16,5.15)
            part(STAR,GOLD,t+6,far-side*6.37,base+3.64,0.12,1.02,1.72,90)
    for t in range(142,359,22):
        point(t,far,base+7.2,"FFDFBC",19400,34)
    for t in (142,242,352):
        check(t,far,base)

    zone = "山腹"+area+("月轮书库" if high else "秘藏室")
    secret = -side*76
    room(119,169,secret,21,base,17,[(142,side)],False,False)
    altar(151,secret,base)
    chest(135,secret,base)
    chest(134,secret-side*4,base)
    for position in (-1,1):
        for t in (127,157):
            u = secret+position*16
            if high:
                # 木架和藏书，单侧开口朝室内。
                box(WOOD,t,u+position*0.55,base,9.2,0.10,6.8)
                for p in (-4.5,0,4.5):
                    box(WOOD,t+p,u,base,0.14,1.22,6.8)
                for j in range(7):
                    box(WOOD,t,u,base+0.9*j,9.2,1.22,0.13)
                    for k in range(28):
                        if seed.random() < 0.84:
                            box(seed.choice((BLUE,DEEP,"975B4F","62867A","BD9851")),
                                t+(k-13.5)*0.31,u,base+0.9*j+0.13,0.24,0.79,seed.uniform(0.4,0.72))
            else:
                geode(t,u,base,7,position>0)
                chest(t,u-position*5,base)
            point(t,u-position*7,base+6.5,"FFE4B9",16000,31)
    check(142,secret,base)

    zone = "山腹"+area+"升降台"
    stairs(394,434,base,deep,18)
    room(434,502,0,25,deep,28,back=False)
    for t in (438,452,484,498):
        arch(t,0,deep,21,14.3,12.2,2.3,True)
        for s in (-1,1):
            lantern(t,s*10,deep,soul)
    lift = 470
    for sign in (-1,1):
        band(434,463,sign*3.6,deep,AQUA)
        for t in (452,479):
            point(t,sign*10,deep+9.8,tone,28500,40)
        for t in (465,482):
            geode(t,sign*15,deep,8.15,high)
        for t in range(439,460,4):
            box(soul,t,sign*0.70,deep+0.003,1.72,0.15,0.008,-sign*55)
    for i,d in enumerate((17.6,16.6,15.6)):
        disc((STONE,LIGHT,BLUE)[i],lift,0,deep+i*0.16,d,0.16)
    for d,col in ((7.10,AQUA),(6.25,GOLD),(2.25,GOLD)):
        part(HALO,col,lift,0,deep+0.492,0.014,d,d,pitch=90)
    part(STAR,AQUA,lift,0,deep+0.491,0.014,1.92,1.92,pitch=90)
    for i in range(12):
        a = i*math.tau/12
        box(GOLD,lift+5.95*math.cos(a),5.95*math.sin(a),deep+0.48,0.68,0.09,0.012,30*i)
    arch(480,0,deep,8.5,9.8,8.0,1.8,True)
    # 悬在平台后缘的金色 K，不遮住角色或站立点。
    part("cylinder",BLUE,lift+4.1,0,deep+5.4,3.18,3.18,0.18,pitch=90)
    part(HALO,AQUA,lift+4,0,deep+5.4,0.15,1.65,1.65)
    box(WARM,lift+3.96,-0.51,deep+4.52,0.17,0.18,1.78)
    for s in (-1,1):
        part("cube",WARM,lift+3.96,0.06,deep+5.41+s*0.43,0.17,1.38,0.18,roll=-s*38)
    gild(493,0,deep+12.4,9.10,True)
    point(lift,0,deep+9,"FFDEB0",17800,26)
    check(442,0,deep)
    check(lift,0,deep+0.50)
    points["lift_"+key] = world(lift,0,deep+0.50)


def build():
    """生成山腹建筑、照明、升降台与游戏验证点，均与地表共享世界坐标。"""
    rows, lights, points = [], [], {"checks":[]}
    shapes = prototype()
    for high in (False,True):
        chamber(high, rows, lights, points)
    OUT.mkdir(exist_ok=True,parents=True)
    (OUT/"dungeon.tsv").write_text("\n".join(rows)+"\n",encoding="utf-8-sig")
    for name, obj in (("meshes",shapes),("lights",lights),("dpoints",points)):
        (OUT/(name+".json")).write_text(json.dumps(obj,ensure_ascii=False),encoding="utf-8")
    print(f"山腹实例 {len(rows)}，自制原型 {len(shapes)}，灯具 {len(lights)}")
    print({k:v for k,v in points.items() if k != "checks"})


if __name__ == "__main__":
    build()

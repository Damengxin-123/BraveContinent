"""雪谷环线的观星亭、星徽祭坛和宿营地。所有景物位于现有道路之外。"""

import json
import math
import random

import numpy as np
from shapely import LineString, Point

from dungeon import AQUA, BLUE, DEEP, GEM, GOLD, HALO, LIGHT, OUT, STAR, STONE, VAULT, WARM, WOOD
from wilds import PINE, sample


def build():
    """依三个路口及其切线架设台地，台阶从环道路肩连续上升。"""
    routes = json.loads((OUT/"roads.json").read_text("utf-8"))
    h = np.load(OUT/"height.npy")
    ring, main = np.array(routes[-1]),np.array(routes[-2])
    paths = [LineString(ring),LineString(main)]
    rand = random.Random(2318)
    rows, protected = [], []
    snow, russet = "F7FBFF", "B3503C"

    def xyz(t,u,z=0):
        """把以路口为原点的坐标转为地图世界坐标。"""
        return (ox+vx*t-vy*u,oy+vy*t+vx*u,z)

    def ground(t,u):
        """在实际三角形表面上求高程。"""
        return float(sample(h,*xyz(t,u)[:2])[0])

    def piece(model,c,t,u,z,w,d,a,angle=0,pitch=0,roll=0):
        """按当前地点的旋转角度导出景物实例。"""
        assert min(w,d,a) > 0
        values = (*xyz(t,u,z),w,d,a,angle+yaw,pitch,roll)
        rows.append("\t".join([zone,model,c,*(f"{v:.4f}" for v in values)]))

    def block(c,t,u,z,w,d,a,angle=0):
        """使用底部标高安放矩形石块。"""
        piece("cube",c,t,u,z+a/2,w,d,a,angle)

    def drum(c,t,u,z,d,a):
        """水平圆形台面与圆柱。"""
        piece("cylinder",c,t,u,z+a/2,d,d,a)

    def star(t,u,z,r):
        """金色切面星徽，内镶冰蓝水晶。"""
        piece(HALO,GOLD,t,u,z,r*0.15,r,r)
        piece(STAR,GOLD,t,u,z,r*0.36,r*0.87,r*0.87)
        piece(GEM,AQUA,t-r*0.19,u,z,r*0.20,r*0.20,r*0.37)

    def lamp(t,u,z):
        """与门内同色的步道魔灯。"""
        drum(STONE,t,u,z-0.25,0.74,0.54)
        drum(BLUE,t,u,z+0.27,0.33,1.46)
        drum(GOLD,t,u,z+1.70,0.61,0.13)
        piece(GEM,WARM,t,u,z+2.20,0.38,0.38,0.72)

    def crystal(t,u,z,size):
        """把寒晶埋入雪岩，形成带有少量发光内芯的晶簇。"""
        piece("裂岩甲","849AAD",t,u,z,size*1.10,size*0.83,size*0.46)
        for i in range(6):
            phi,sc = i*1.257,size if i==0 else size*rand.uniform(0.45,0.79)
            r = 0 if i==0 else size*0.23
            piece(GEM,("4281C2","63BAC6",AQUA)[i%3],t+r*math.cos(phi),u+r*math.sin(phi),
                  z+0.38*sc,sc*0.28,sc*0.28,sc,math.degrees(phi),0 if not i else -20)

    def pillar(t,u,f,tall,d):
        """带柱础、金环和雪白檐垫的圆柱。"""
        block(DEEP,t,u,f,1.44*d,1.44*d,0.33)
        drum(GOLD,t,u,f+0.33,1.16*d,0.24)
        drum(LIGHT,t,u,f+0.57,d,tall-1.08)
        drum(GOLD,t,u,f+tall-0.54,1.13*d,0.19)
        block(snow,t,u,f+tall-0.36,1.38*d,1.38*d,0.36)

    def rail(t,u,length,rotate=False):
        """带金属横杆和端柱的临边护栏。"""
        direction = 90 if rotate else 0
        for color,z,w,dz in ((LIGHT,0,0.40,0.31),(GOLD,0.64,0.10,0.06),
                              (DEEP,1.02,0.30,0.14),(snow,1.16,0.31,0.05)):
            block(color,t,u,level+z,length,w,dz,direction)
        for offset in np.linspace(-length/2,length/2,math.ceil(length/2.5)+1):
            x,y = (t,u+offset) if rotate else (t+offset,u)
            block(STONE,x,y,level,0.35,0.35,1.32)
            block(snow,x,y,level+1.32,0.45,0.45,0.12)

    for zone,k,side,extra in (("雪谷星徽祭坛",199,-1,0.55),("雪谷观星亭",96,1,4.60),
                               ("雪谷营地",308,1,0.34)):
        ox,oy = ring[k]
        dx,dy = ring[k+1]-ring[k-1]
        vx,vy = side*dy/math.hypot(dx,dy),-side*dx/math.hypot(dx,dy)
        yaw = math.degrees(math.atan2(vy,vx))
        protected += [xyz(31,0)[:2],xyz(12,0)[:2]]
        # 完整实心台地，踏步最初四米渐入斜坡，末端与石板齐平。
        samples = [ground(t,u) for t in range(21,46,3) for u in range(-13,14,2)]
        start = ground(6,0)+0.06
        level = max(max(samples),start)+extra
        bottom = min(samples)-0.6
        block(DEEP,33,0,bottom,24,26,level-bottom-0.10)
        block(STONE,33,0,level-0.4,24.18,26.18,0.36)
        for a in range(10):
            for b in range(10):
                block(rand.choice(("B0B7BA","B8BFBD","C1C4BC")),22.2+2.4*a,-11.7+2.6*b,
                      level-0.08,2.384,2.584,0.08)
        n = math.ceil((level-start)/0.17)
        for j in range(n):
            t = 6+(j+0.5)*15/n
            z = start+(level-start)*j/n
            block(STONE if j%2 else LIGHT,t,0,start-3.2,15/n,6.8,z-start+3.2)
            for v in (-1,1):
                block(DEEP,t,3.4*v,z-0.1,15/n,0.34,0.4)
                if j in (0,n//2,n-1):
                    lamp(t,3.4*v,z+0.25)
        for s in (-1,1):
            rail(33,s*12.56,22.9)
            rail(21.54,s*8.15,8.15,True)
            crystal(14,s*8,ground(14,s*8),rand.uniform(2.8,4.4))
            # 路口的蓝金旗带与双星灯指向可上行的台阶。
            z = ground(8,s*5)
            drum(DEEP,8,s*5,z-0.25,0.17,6.26)
            block(GOLD,8,s*5.68,z+5.63,0.11,1.64,0.12)
            block(BLUE,8,s*5.68,z+3.10,0.08,1.21,2.54)
            block(GOLD,8,s*5.68,z+3.26,0.09,1.22,0.12)
            star(7.90,s*5.68,z+4.63,0.46)
        rail(44.45,0,24.84,True)
        if k==199:
            # 可登上的圆台与通透遗迹。星徽悬在头顶，柱廊中轴可步行穿过。
            for i in range(5):
                drum(STONE if i%2 else LIGHT,35,0,level+i*0.16,11-i,0.16)
            piece(HALO,GOLD,35,0,level+0.80,0.02,3.29,3.29,pitch=90)
            for t in (27,40):
                for s in (-1,1):
                    pillar(t,7.18*s,level,6.98,1.48)
                piece(VAULT,LIGHT,t,0,level+6.96,1.66,7.59,6.28)
                piece(VAULT,GOLD,t,0,level+6.96,1.70,7.35,6.09)
                piece(VAULT,LIGHT,t,0,level+6.96,1.74,7.22,5.97)
            star(35,0,level+7.52,3.65)
            for s in (-1,1):
                crystal(36,s*8.72,level,4.13)
                piece(HALO,BLUE,35,0,level+7.52,0.21,4.20,4.20,64*s,17*s)
        elif k==96:
            # 观星亭为敞开的八柱屋顶，铜制星镜架在观景平台外缘。
            for i in range(8):
                a = (i+0.5)*math.tau/8
                pillar(33+8*math.cos(a),8*math.sin(a),level,7.65,1.03)
            drum(LIGHT,33,0,level+7.62,18.16,0.52)
            drum(GOLD,33,0,level+8.14,18.40,0.15)
            piece("cone",BLUE,33,0,level+9.85,18.85,18.85,3.20)
            piece("cone",snow,33,0,level+10.61,11.14,11.14,2.08)
            star(33,0,level+12.52,1.08)
            for s in (-1,1):
                piece("/Game/项目内容/玩家住宅/陈设/长凳","",31,s*5,level,1,1,1)
            # 留出平台正中及檐下的远眺位置。
            drum(DEEP,41.55,4.1,level,1.46,0.21)
            drum(GOLD,41.55,4.1,level+0.20,0.44,1.42)
            for offset,d,span,col in [(-0.73,0.23,0.64,GOLD),(0,0.47,1.38,BLUE),
                                      (0.67,0.55,0.22,GOLD),(0.79,0.43,0.04,AQUA)]:
                piece("cylinder",col,41.55+offset*0.94,4.1,level+1.72+offset*0.34,d,d,span,pitch=-70)
        else:
            # 两顶开口帐篷，中央石砌火塘与低矮搁物长凳。
            cargo = "/Game/外部资产/地编资产/美术资产/单体静态网格体/城防与港务/货物/"
            for s in (-1,1):
                t,u = 38,s*6.50
                for sign in (-1,1):
                    for j in range(10):
                        color = LIGHT if j in (1,8) else (BLUE if s<0 else russet)
                        piece("cube",color,t-3.42+0.76*j,u+sign*1.63,level+2.17,0.76,5.44,0.085,roll=sign*53.1)
                block(WOOD,t,u,level+4.25,8.4,0.18,0.18)
                block(WOOD,t+3.56,u,level,0.20,0.20,4.28)
                piece("/Game/项目内容/玩家住宅/陈设/长凳","",29,s*3.3,level,1,1,1)
                for j in range(3):
                    piece(cargo+"木货箱","",31+j%2*1.28,s*8.7,level+(j//2)*0.82,1,1,1)
                piece(cargo+"货桶","",31,s*7.40,level,1,1,1)
                lamp(33,s*5.6,level)
            for i in range(12):
                a = i*math.tau/12
                piece("裂岩乙",STONE,30+math.cos(a),math.sin(a),level+0.17,0.62,0.63,0.44,30*i)
                piece(GEM,"+FFA936" if i%2 else WARM,30+0.36*math.cos(a),0.36*math.sin(a),
                      level+0.59,0.24,0.28,rand.uniform(0.38,0.93),i*30,24)
            for angle in (0,54,114):
                piece("cylinder",WOOD,30,0,level+0.27,0.26,0.26,1.44,angle,90)
        print(zone, "入口机位",*[round(float(a),2) for a in xyz(-3,0,ground(-3,0)+2.3)],
              "朝向",round(yaw,2),"上仰",8 if k!=308 else 1,
              "平台",*[round(float(a),2) for a in xyz(24,0,level)])

    # 谷内原有野外资产在此范围为空。松树、寒晶与路灯在道路外分簇排布。
    zone = "雪谷路标"
    ox,oy,vx,vy,yaw = 0,0,1,0,0
    placed = []

    def clear(x,y,space=9.0):
        """检查与路面、入口、景点台地和已放置物的间距。"""
        return (min(path.distance(Point(x,y)) for path in paths) >= space
                and all(math.hypot(px-x,py-y)>29 for px,py in protected)
                and all(math.hypot(px-x,py-y)>6.1 for px,py in placed)
                and y>12053)

    for path,step in ((ring,8),(main[(main[:,1]<13200)&(main[:,1]>12065)],10)):
        for i in range(1,len(path)-1,step):
            a,b = path[i+1]-path[i-1]
            normal = np.array((b,-a))/math.hypot(a,b)
            sign = (-1 if i//step%2 else 1)
            x,y = path[i]+sign*normal*8.7
            if clear(x,y,7.2):
                lamp(x,y,ground(x,y))
                placed.append((x,y))
            x,y = path[i]-sign*normal*rand.uniform(20,38)
            if not clear(x,y,14):
                continue
            if rand.random()<0.64:
                crystal(x,y,ground(x,y),rand.uniform(2.2,7.4))
                placed.append((x,y))
            for _ in range(rand.randrange(2,6)):
                tx,ty = x+rand.uniform(-14,14),y+rand.uniform(-14,14)
                if clear(tx,ty,12):
                    size = rand.uniform(0.88,1.77)
                    piece(PINE,"",tx,ty,ground(tx,ty)-0.28,size,size,size,rand.uniform(0,360))
                    placed.append((tx,ty))
    (OUT/"alpine.tsv").write_text("\n".join(rows)+"\n",encoding="utf-8-sig")
    print("雪谷实例",len(rows))


if __name__ == "__main__":
    build()

"""海岛渔村、泊位、航标与自然岸线。只根据各岛的正式高程布置，绝不跨海连路。"""

import heapq
import json
import math
from collections import defaultdict
from pathlib import Path

import numpy as np
from shapely import LineString, Point
from shapely.ops import unary_union
from shapely.prepared import prep


# 世界坐标和原型尺寸均以米计，与地形使用同一世界原点。
PROJECT = Path(__file__).resolve().parents[2]
OUT = PROJECT / "Saved" / "Islands"
SCENE = "/Game/项目内容/"
CITY = "/Game/外部资产/地编资产/美术资产/单体静态网格体/"
TREE = "/Game/外部资产/待整理资产/Stylized_PBR_Nature/Foliage/Assets/"
ROCK = "/Game/Orasot_Bundle/Stylized_Landscape_5_Bioms/"
BOOK = PROJECT.parent / "美术资源/建筑组件/街坊住宅/住宅装配.json"
STONE, IVORY, GREY = "CDCBC1","EBE4CF","8396A2"
BLUE, SEA, GOLD = "355D82","5399A1","D3A353"
WOOD, TIMBER, IRON = "755445","AF865D","415B63"


def clamp(x,low,high):
    """将数值限制在闭区间内。"""
    return np.minimum(np.maximum(x,low),high)


class Island:
    """单个岛屿的高程查询、通行网络、保护范围与导出实例。"""

    def __init__(self, spec, index, data, houses):
        """解析地形信息并选择可复现的岛屿布景种子。"""
        self.name, self.group = spec["name"], spec["group"]
        self.x0, self.y0, self.step = (spec[key] for key in ("x0","y0","step"))
        self.h = np.fromfile(OUT/spec["file"],dtype="<f4").reshape((spec["ny"],spec["nx"]))
        self.index = index
        self.rng = np.random.default_rng(1908+index+{"右湾":70,"左上":170,"左下":270}[self.group])
        self.houses, self.rows, self.far, self.paths = houses,*data
        self.turn = 0
        self.sites, self.local_paths, self.landmarks = [], [], []
        self.stop = None
        self.ox,self.oy,self.yaw = self.x0,self.y0,0
        self.zone = "海岸"

    def z(self,x,y):
        """按真实地表对角线插值，岛图外为海底。"""
        u = (np.asarray(x)-self.x0)/self.step
        v = (np.asarray(y)-self.y0)/self.step
        i = clamp(np.floor(u).astype(int),0,self.h.shape[1]-2)
        j = clamp(np.floor(v).astype(int),0,self.h.shape[0]-2)
        a,b = clamp(u-i,0,1),clamp(v-j,0,1)
        return (self.h[j,i]*(1-np.maximum(a,b)) + self.h[j+1,i+1]*np.minimum(a,b)
                + self.h[j+1,i]*np.maximum(b-a,0) + self.h[j,i+1]*np.maximum(a-b,0))

    def frame(self,x,y,yaw,zone):
        """将接下来放置的小景物对齐至栈桥或步道方向。"""
        self.ox,self.oy,self.yaw,self.zone = x,y,yaw,zone
        self.cos,self.sin = math.cos(math.radians(yaw)),math.sin(math.radians(yaw))

    def xy(self,t,u):
        """返回以 t 为纵向、u 为横向的世界点。"""
        return (self.ox+self.cos*t-self.sin*u,self.oy+self.sin*t+self.cos*u)

    def ground(self,t,u):
        """查询当前局部坐标的地面标高。"""
        return self.z(*self.xy(t,u))

    def record(self,far,mesh,color,x,y,z,w,d,h,yaw=0,pitch=0,roll=0):
        """按空间格分组，让大岛能够局部加载。"""
        assert min(w,d,h)>0
        ix,iy = math.floor((x-self.x0)/480),math.floor((y-self.y0)/480)
        label = ("远岛" if far else "岛")+self.name
        label += ("·草丛" if self.zone=="草丛" and not far else "") + f"·{ix+1}·{iy+1}"
        values = (x,y,z,w,d,h,yaw,pitch,roll)
        (self.far if far else self.rows).append("\t".join([label,mesh,color,*(f"{n:.4f}" for n in values)]))

    def mesh(self,m,c,t,u,z,w,d,h,yaw=0,pitch=0,roll=0,far=False):
        """放置建筑、船只或陈设，保留没有指定颜色的原始材质。"""
        self.record(far,m,c,*self.xy(t,u),z,w,d,h,self.yaw+yaw,pitch,roll)

    def box(self,c,t,u,z,w,d,h,yaw=0):
        """按底面而非中心指定高度。"""
        self.mesh("cube",c,t,u,z+h/2,w,d,h,yaw)

    def drum(self,c,t,u,z,d,h):
        """柱、井与塔身的水平截面。"""
        self.mesh("cylinder",c,t,u,z+h/2,d,d,h)

    def keep(self,t,u,r):
        """为建筑及玩法路线保留树石净空。"""
        self.sites.append((*self.xy(t,u),r))

    def path(self,pts):
        """仅输出陆上路线，船泊和海上栈桥不作为地形涂绘的一部分。"""
        line = np.asarray(pts,float)
        if len(line)<2 or np.linalg.norm(line[-1]-line[0]) < 1:
            return
        cleaned = LineString(line).simplify(1.0,preserve_topology=False)
        xy = [[round(x,2),round(y,2)] for x,y in cleaned.coords]
        self.paths.append(xy)
        self.local_paths.append(cleaned)

    def harbor(self,mainland):
        """沿所有海岸评估水深、背风方向、道路纵坡和村舍地基的平整度。"""
        h = self.h
        water = h<=0
        shore = ~water & (np.roll(water,1,0)|np.roll(water,-1,0)|np.roll(water,1,1)|np.roll(water,-1,1))
        j,i = np.where(shore)
        if len(j)==0:
            return None
        pick = max(1,len(j)//750)
        x,y = self.x0+i[::pick]*self.step,self.y0+j[::pick]*self.step
        best = None
        for yaw in range(0,360,15):
            c,s = math.cos(math.radians(yaw)),math.sin(math.radians(yaw))
            def profile(t,u=0):
                """评价该航向上的坡面、水深和地面起伏。"""
                return self.z(x+c*t-s*u,y+s*t+c*u)
            # 初始高程边界偏差最多一个网格，检查湾内船只和岸上回转空间。
            dry = (profile(12)>0.12) & (profile(34)>1) & (profile(53)>1)
            deep = (profile(-28,7)<-1.3)&(profile(-22,7)<-0.9)&(profile(-37,7)<-1.25)
            z32, z57 = profile(32), profile(57)
            gentle = abs(z57-z32)/25+abs(z32-profile(8))/24
            houses = np.zeros_like(x,dtype=float)
            for a in (29,48,67):
                for b in (-12,12):
                    levels = np.stack([profile(a+ta,b+uu) for ta in (-5,5) for uu in (-4.3,4.3)])
                    houses += np.minimum(5, levels.max(axis=0)-levels.min(axis=0)) + (levels.min(axis=0)<0.7)*8
            # 朝最近大陆方向的码头抵近距离较短。水深和村址平整度优先。
            dx,dy = mainland[0]-x,mainland[1]-y
            lee = -(c*dx+s*dy)/np.maximum(1,np.hypot(dx,dy))
            score = -0.63*houses-12*gentle-0.12*abs(z32-4)+2.50*lee-35*(~deep)-75*(~dry)
            n = int(np.argmax(score))
            if best is None or score[n]>best[0]:
                best = (score[n],x[n],y[n],yaw)
        _,x,y,yaw = best
        # 精确求设计中心线上 z=0 的交点。
        c,s = math.cos(math.radians(yaw)),math.sin(math.radians(yaw))
        ts = np.linspace(-20,15,141)
        shore = self.z(x+c*ts,y+s*ts)
        crossing = np.flatnonzero((shore[1:]>=0)&(shore[:-1]<0))
        if crossing.size:
            t = ts[crossing[np.argmin(abs(ts[crossing]))]]
            x,y=x+c*t,y+s*t
        return float(x),float(y),yaw

    def lantern(self,t,u,z):
        """小石基、黑铁杆与海蓝包角的暖灯。"""
        self.drum(GREY,t,u,z,0.62,0.19)
        self.drum(IRON,t,u,z+0.17,0.14,2.3)
        self.drum(BLUE,t,u,z+2.46,0.51,0.15)
        self.mesh("sphere","FFE3AC",t,u,z+2.81,0.37,0.37,0.53)
        self.mesh("cone",BLUE,t,u,z+3.13,0.62,0.62,0.33)

    def net(self,t,u,z):
        """在晾网架上拉起可辨认的菱形绳网，加挂木制浮子。"""
        for s in (-1,1):
            self.drum(WOOD,t,u+2.04*s,z,0.15,2.92)
        self.box(TIMBER,t,u,z+2.43,0.14,4.29,0.16)
        for j in range(17):
            center=-2+j*0.25
            for sign in (-1,1):
                length=min(1.40,(2-center) if sign>0 else (center+2))
                if length<0.09: continue
                self.mesh("cube","718E83",t,u+center+sign*length/2,z+2.45-length/2,
                          0.029,length*1.414,0.027,roll=sign*45)
                if j%3==0 and sign<0:
                    self.mesh("sphere",TIMBER,t,u+center,z+2.42,0.13,0.20,0.13)
        self.keep(t,u,4.2)

    def jetty(self,large):
        """把岛上道路接入实心码头，桩脚落在海底，帆船系在外端。"""
        deck = 1.53
        self.keep(-16,0,27)
        for j in range(144):
            t = 7.28-j*0.31
            self.box(TIMBER if j%5 else "9A7459",t,0,deck-0.16,0.30,4.25,0.16)
        self.box(WOOD,-14.86,0,deck-0.50,44.65,3.87,0.35)
        for t in np.arange(-36,8,5.2):
            for s in (-1,1):
                bottom = float(self.ground(t,s*1.95))-0.45
                self.drum(WOOD,t,s*1.95,min(deck-0.38,bottom),0.31,max(0.62,deck+0.32-bottom))
        # 铺设随坡斜桥，岸上端与自然道路相接。
        last=deck
        for n in range(8,21):
            z=deck*(20-n)/13+(float(self.ground(n,0))+0.05)*(n-7)/13
            self.mesh("cube",TIMBER,n-0.5,0,(z+last)/2-0.14,math.hypot(z-last,1)+0.03,4.25,0.29,
                      pitch=math.degrees(math.atan2(z-last,1)))
            last=z
        self.path([self.xy(t,0) for t in range(19,76,2)])
        for t in (-36,-15,3):
            self.lantern(t,-1.75,deck)
        for t,u in ((-29,-1.08),(-6,1.03)):
            self.mesh(CITY+"城防与港务/货物/货桶","",t,u,deck,1,1,1)
        for t in (-31,-30):
            self.mesh(CITY+"城防与港务/货物/木货箱","",t,-0.93,deck,1,1,1)
        for t,u,sc in [(-27,5.55,1.06)]+([(-15,-5.31,0.86)] if large and self.ground(-15,-5.31)<-1.1 else []):
            for name in "船体 船楼 甲板 船舷 帆具 五金 索具 门窗 货物".split():
                self.mesh(SCENE+"美术资产/单体静态网格体/船只/船只静态部件_"+name,"",t,u,0,sc,sc,sc,0 if u>0 else 180)
        self.landmarks.append(("泊位",*self.xy(-24,0),deck))

    def cottage(self,t,u,rot,style):
        """复用既有海港民居；石台地基包住四角，进门的石阶接回渔村主街。"""
        sc=1.0
        z = max(float(self.ground(t+dt,u+du)) for dt in (-4.8,4.8) for du in (-4.6,4.6))+0.04
        low = min(float(self.ground(t+dt,u+du)) for dt in (-4.8,4.8) for du in (-4.6,4.6))-0.35
        if low<0.55 or z-low>3.3:
            return False
        self.box(STONE,t,u,low,9.75,9.5,z-low)
        c,s = math.cos(math.radians(rot)),math.sin(math.radians(rot))
        for item in self.houses[style]:
            x,y,dz=item["p"]
            self.mesh(CITY+"街坊住宅/"+item["mesh"],"",t+sc*(c*x+s*y),u+sc*(s*x-c*y),z+sc*dz,
                      sc,sc,sc,rot-item["yaw"])
        # 住宅清单的正面为局部 +Y，石阶越靠主路越低。
        a,b = -s,c
        for n in range(10):
            off = 4.92+n*0.47
            tx,uy = t+a*off,u+b*off
            surf=float(self.ground(tx,uy))
            top=max(surf+0.06,z-n*0.16)
            self.box(STONE,tx,uy,surf-0.46,2.05,0.51,top-surf+0.46,rot)
        self.path([self.xy(t+a*9.4,u+b*9.4),self.xy(t+a*12,u+b*12),self.xy(t,0)])
        self.keep(t,u,8.0)
        self.mesh("cube","E0D9C8",t,u,z+2.45,6.50,6.65,4.90,rot,far=True)
        self.mesh("cube","877B70" if style!="海青瓦单层民居" else "637E83",t,u,z+5.00,6.82,6.93,0.59,rot,far=True)
        return True

    def village(self,major):
        """渔村沿一条朝海的小路展开，保留院地晾网和搬货空间。"""
        self.jetty(major)
        count=0
        for idx,(t,side) in enumerate(((32,-1),(32,1),(48,1),(56,-1),(69,1),(73,-1))[:6 if major else 2]):
            u=side*(13.3 if idx%3 else 15.2)
            if self.cottage(t,u,180 if side>0 else 0,("海青瓦单层民居","米墙红瓦民居","青瓦石砌民居")[idx%3]):
                count+=1
        for s in (-1,1):
            self.net(24,s*8,self.ground(24,s*8)+0.04)
        t,u = 21,-4.2
        z=float(self.ground(t,u))
        for n in range(4):
            self.mesh(CITY+"城防与港务/货物/木货箱","",t+n%2*1.1,u,z+n//2*0.82,1,1,1)
        if major:
            t,u=42,-6.6
            z=self.ground(t,u)
            self.drum(GREY,t,u,z-0.40,2.70,0.74)
            self.drum(IVORY,t,u,z+0.33,2.25,0.70)
            self.drum("428A9A",t,u,z+1.03,1.71,0.04)
            for v in (-1.12,1.12): self.box(WOOD,t,u+v,z+0.98,0.17,0.17,2.17)
            self.box(BLUE,t,u,z+3.11,2.42,2.91,0.18)
            self.keep(t,u,3.7)
        for t in (20,39,62):
            for s in (-1,1): self.lantern(t,s*3.9,self.ground(t,s*3.9))
        # 面朝海港落在街道中轴，远离房屋、灯杆与栈桥边缘。
        self.stop = (*self.xy(47,0),float(self.ground(47,0)),(self.yaw+180)%360)
        print(self.name,"渔家",count, "泊位",self.landmarks[-1])

    def way(self,start):
        """寻找干燥且坡度可行的登高小道。用坡度代价避免在崖体上画路。"""
        skip = max(1,round(11/self.step))
        h=self.h[::skip,::skip]
        n,m=h.shape
        d=self.step*skip
        good = h>0.52
        j,i = np.where(good)
        x=self.x0+i*d
        y=self.y0+j*d
        for xx,yy,r in self.sites:
            good[j,i] &= ((xx-x)**2+(yy-y)**2>(r+1)**2)
        j,i=np.where(good)
        if len(i)<18:return None
        a = int(np.argmin((self.x0+i*d-start[0])**2+(self.y0+j*d-start[1])**2))
        si,sj=int(i[a]),int(j[a])
        score=np.full((n,m),np.inf)
        parent=np.full((n,m),-1,dtype=np.int32)
        score[sj,si]=0
        q=[(0.,sj,si)]
        moves=((0,1),(0,-1),(1,0),(-1,0),(1,1),(-1,1),(1,-1),(-1,-1))
        for_root=max(330.0,min(1250.0,np.sqrt(np.count_nonzero(good))*d*1.28))
        while q:
            cost,rr,cc=heapq.heappop(q)
            if cost>score[rr,cc]+1e-6:continue
            for dr,dc in moves:
                r,c=rr+dr,cc+dc
                if r<0 or c<0 or r>=n or c>=m or not good[r,c]:continue
                if dr and dc and not (good[r,cc] and good[rr,c]):continue
                length=d*(1.41421356 if dr and dc else 1.)
                incline=abs(float(h[r,c]-h[rr,cc]))/length
                if incline>0.40:continue
                nc=cost+length*(1+incline**2*18)
                if nc<score[r,c] and nc<for_root*2.1:
                    score[r,c]=nc
                    parent[r,c]=rr*m+cc
                    heapq.heappush(q,(nc,r,c))
        z,gy,gx=h,*np.gradient(h,d)
        grade=np.hypot(gx,gy)
        r=for_root*0.5
        distance=np.hypot(i-si,j-sj)*d
        rank = z[j,i]-grade[j,i]*100 - abs(distance-r)*(0.04 if self.index else 0.07)
        rank -= np.maximum(0,grade[j,i]-0.18)*270 + (z[j,i]<3.5)*100
        rank[~np.isfinite(score[j,i])|(distance<min(75,for_root/5))]=-np.inf
        if not np.isfinite(rank.max()): return None
        k=rank.argmax()
        yidx,xidx=int(j[k]),int(i[k])
        indices=[]
        while parent[yidx,xidx]>=0:
            indices.append((xidx,yidx))
            yidx,xidx=divmod(int(parent[yidx,xidx]),m)
        indices.append((si,sj))
        path=np.array(indices[::-1])*d+[self.x0,self.y0]
        if np.linalg.norm(path[0]-start)<30:
            path=np.vstack((start,path))
        self.path(path)
        return path

    def podium(self,r):
        """建造向下包住地形的石台地和从来路接入的连续矮阶。"""
        samples=[float(self.ground(r*math.cos(i*math.tau/16),r*math.sin(i*math.tau/16))) for i in range(16)]
        floor=max(max(samples),self.ground(0,0))+0.11
        bottom=min(min(samples),self.ground(0,0))-0.5
        self.drum(STONE,0,0,bottom,2*r,floor-bottom)
        self.drum(IVORY,0,0,floor-0.16,2*r+0.16,0.16)
        for i in range(28):
            t=-r+0.12-(i+0.5)*0.48
            g=self.ground(t,0)
            top=max(g+0.06,floor-0.17*i)
            if i>4 and top<=g+0.061:break
            self.box(STONE if i%2 else IVORY,t,0,min(g,top)-1.1,0.49,2.75,top-min(g,top)+1.1)
        self.keep(0,0,r+3)
        return floor

    def tower(self):
        """绕塔外阶通向真实观景廊。登塔动线在平面内错开屋顶和栏杆。"""
        floor=self.podium(7)
        for col,d,z,h in [(GREY,5.65,0,0.50),(IVORY,4.43,0.50,8.35),
                           (SEA,4.47,3.4,1.4),(IVORY,4.56,6.81,0.24),(GREY,4.95,8.62,0.39),
                           (IVORY,4.66,9.0,0.26),(GOLD,4.51,11.90,0.18),(BLUE,5.08,12.08,0.26)]:
            self.drum(col,0,0,floor+z,d,h)
        for i in range(8):
            a=i*math.tau/8
            self.drum(IRON,math.cos(a)*1.94,math.sin(a)*1.94,floor+9.26,0.13,2.64)
        self.mesh("sphere","FFDC82",0,0,floor+10.58,1.7,1.7,2.05)
        for z in (9.55,10.4,11.62): self.drum(GOLD,0,0,floor+z,2.22,0.07)
        self.mesh("cone",BLUE,0,0,floor+13.42,5.32,5.32,2.18)
        self.drum(GOLD,0,0,floor+14.4,0.14,1.10)
        self.box(BLUE,-2.21,0,floor+0.6,0.12,1.12,2.21)
        for i in range(69):
            angle=180+i*5.08
            a=math.radians(angle)
            r=4.10
            z=floor+min(i,50)*0.17
            # 最后约四分之一圈为平缓观景廊，不会覆盖登塔的最后几级踏步。
            self.box(STONE,r*math.cos(a),r*math.sin(a),z-0.35,2.48,0.56,0.35,angle)
            self.box(IVORY,r*math.cos(a),r*math.sin(a),z-0.055,2.55,0.56,0.055,angle)
            if i%3==0 or i==68:
                self.drum(IRON,5.16*math.cos(a),5.16*math.sin(a),z,0.12,1.13)
            self.box(GREY,5.16*math.cos(a),5.16*math.sin(a),z+1.05,0.12,0.55,0.08,angle)
            if i%6==0:
                self.box(GREY,3.16*math.cos(a),3.16*math.sin(a),floor,0.68,0.68,max(0.30,z-floor))
        for diameter,h,zb,col in [(4.16,8.56,0,IVORY),(4.24,1.37,3.40,SEA),(4.80,0.44,8.56,GREY),(2.59,2.5,9.1,"FFC86D")]:
            self.mesh("cylinder",col,0,0,floor+zb+h/2,diameter,diameter,h,far=True)
        self.mesh("cone",BLUE,0,0,floor+13.40,5.10,5.10,2.03,far=True)
        self.landmarks.append(("灯塔瞭望廊",*self.xy(4.10*math.cos(1.60),4.10*math.sin(1.60)),floor+8.5))

    def outlook(self,camp):
        """在主岛的高处设防风石座、望海亭或小型帆布营地，四周保持开放。"""
        floor=self.podium(5.8)
        for s in (-1,1):
            self.mesh(SCENE+"玩家住宅/陈设/长凳","",0,s*3.4,floor,1,1,1,0 if s<0 else 180)
        if camp:
            for s in (-1,1):
                for j in range(6):
                    self.mesh("cube",IVORY if j%4==0 else BLUE,-1.62+0.66*j,s*1.29,
                              floor+1.54,0.66,3.99,0.08,roll=s*50)
            self.box(WOOD,0,0,floor+3.02,4.35,0.12,0.15)
            self.box(WOOD,1.98,0,floor,0.14,0.14,3.03)
        else:
            for i in range(6):
                a=i*math.tau/6+math.pi/6
                t,u=3.05*math.cos(a),3.05*math.sin(a)
                self.drum(STONE,t,u,floor,0.72,0.35)
                self.drum(IVORY,t,u,floor+0.31,0.43,3.65)
                self.drum(GOLD,t,u,floor+3.91,0.65,0.17)
            self.drum(IVORY,0,0,floor+4.04,7.79,0.30)
            self.mesh("cone",BLUE,0,0,floor+5.19,8.16,8.16,1.8)
            self.drum(GOLD,0,0,floor+5.96,0.12,0.72)
        self.lantern(-4,1.9,floor)
        self.landmarks.append(("避风营" if camp else "望海亭",*self.xy(-2.5,0),floor))

    def coast(self):
        """沿低矮岩岸聚集碎岩，在背风丘陵形成有林窗的海岸林，避免处处满种。"""
        mean={"右湾":16.3,"左上":19.5,"左下":18.5}[self.group]
        span_x=(self.h.shape[1]-1)*self.step
        span_y=(self.h.shape[0]-1)*self.step
        trails=prep(unary_union([r.buffer(5.1) for r in self.local_paths])) if self.local_paths else None
        keys=defaultdict(list)
        occupied=defaultdict(list)
        rnd=self.rng

        def clear(x,y,rad=0):
            """对路径、村舍与相邻树石进行局部面积净空检查。"""
            if any((x-a)**2+(y-b)**2<(r+rad)**2 for a,b,r in self.sites):
                return False
            if trails and trails.intersects(Point(x,y)):
                return False
            ix,iy=math.floor(x/10),math.floor(y/10)
            for di in (-1,0,1):
                for dj in (-1,0,1):
                    for a,b,r in occupied.get((ix+di,iy+dj),()):
                        if (x-a)**2+(y-b)**2 < (r+rad)**2:
                            return False
            return True

        def plant(x,y,r):
            """登记有体积的景物，避免树干穿过石块。"""
            occupied[(math.floor(x/10),math.floor(y/10))].append((x,y,r))

        def candidates(res):
            """抖动采样形成疏密自然的点位。"""
            x,y=np.meshgrid(np.arange(res/2,span_x,res),np.arange(res/2,span_y,res))
            x=self.x0+x.ravel()+rnd.uniform(-0.39,0.39,x.size)*res
            y=self.y0+y.ravel()+rnd.uniform(-0.39,0.39,y.size)*res
            z=self.z(x,y)
            g=np.hypot(self.z(x+2,y)-self.z(x-2,y),self.z(x,y+2)-self.z(x,y-2))/4
            return x,y,z,g

        A=float(rnd.random())*1200
        x,y,z,g=candidates(mean)
        # 路边靠海处留出视野，林木集中在背风坡与较大丘陵。
        cloud=(0.52*np.sin(x/77 +0.5*np.sin(y/47)+A)+0.48*np.sin(y/109+np.cos(x/67)))
        fold=(np.sin(x/43-y/78+1.37*np.cos(y/92)) + np.cos(y/71+x/151))*0.5
        density=np.clip(0.46+0.45*cloud+0.26*fold,0.008,0.92)
        safe=(z>3.5)&(g<0.60)&(rnd.random(len(z))<density*clamp((z-3.5)/7,0,1))
        self.zone="岛林"
        for i in np.flatnonzero(safe):
            tx,ty,tz,grade=(v[i] for v in (x,y,z,g))
            if not clear(tx,ty,2.6):
                continue
            pine=(rnd.random()<{"右湾":0.36,"左上":0.80,"左下":0.19}[self.group]+grade*0.26)
            model=rnd.choice(("SM_Pine_Tree_1","SM_Pine_Tree_2") if pine else
                             ("SM_Common_Tree_01","SM_Common_Tree_03","SM_Common_Tree_07"))
            scale=rnd.uniform(0.82,1.54)*(0.82 if self.group=="左上" else 1)
            self.record(False,TREE+model,"",tx,ty,tz-0.15-grade*.47,scale,scale,scale,
                        rnd.uniform(0,360),rnd.uniform(0,3.5))
            keys[(int(tx//31),int(ty//31),int(tz//12))].append((tx,ty,tz,scale,pine))
            plant(tx,ty,2.7)

        x,y,z,g=candidates(15)
        stony=(0.06+0.30*(g>0.44)+0.34*((z>-1.2)&(z<2.40)))*(
            1+0.53*np.sin(x/85+np.sin(y/176)))
        self.zone="岸石"
        for i in np.flatnonzero((z>-1.85)&(rnd.random(len(z))<stony)):
            tx,ty,tz,grade=(v[i] for v in (x,y,z,g))
            if not clear(tx,ty,2.4):
                continue
            if self.group=="左下":
                path=ROCK+"Biom_Desert/StaticMeshes/"+("SM_Rock_4" if i%3 else "SM_Rock_2")
                sc=rnd.uniform(0.44,1.11)
            else:
                path=ROCK+"Biom_Desert/StaticMeshes/"+("SM_Gray_Rock_1" if i%3 else "SM_Gray_Rock_2")
                sc=rnd.uniform(0.83,2.8)
            if grade>0.50 or tz<1:
                sc*=1.42
            self.record(False,path,"",tx,ty,tz-0.08*sc,sc,sc*rnd.uniform(0.77,1.05),sc*rnd.uniform(0.76,1.43),
                        rnd.uniform(0,360),rnd.uniform(-6,6))
            plant(tx,ty,2.65)

        x,y,z,g=candidates(11.5)
        self.zone="草丛"
        wild=0.19+0.114*np.cos(x/36+np.sin(y/23))+0.05*np.sin(y/14)
        for i in np.flatnonzero((z>1.9)&(g<0.44)&(rnd.random(len(x))<wild)):
            tx,ty,tz=x[i],y[i],z[i]
            if not clear(tx,ty,0.3):
                continue
            flower=self.group=="左下" and math.sin(ty/51+tx/88)>.02
            model=ROCK+"Biom_Green/StaticMeshes/SM_Flower_1" if flower else TREE+"SM_Bush"
            sc=rnd.uniform(0.58,1.23)
            self.record(False,model,"",tx,ty,tz-0.05,sc,sc,sc,rnd.uniform(0,360))

        # 每个远景树冠群的落点取现有一株，避免海蚀湾和山沟中出现漂浮轮廓。
        self.zone="远林"
        for trees in keys.values():
            arr=np.array(trees)
            center=arr[:,:2].mean(axis=0)
            tx,ty,tz,sc,pine=trees[np.linalg.norm(arr[:,:2]-center,axis=1).argmin()]
            col=rnd.choice(("345F52","416B57","315A4A") if pine else ("487546","547D45","608748"))
            spread=min(30,(4.2 if pine else 5.4)*sc*len(trees)**0.50)
            self.record(True,"松冠" if pine else "树冠",col,tx,ty,tz+0.78*sc,spread,spread,
                        sc*(7.3 if pine else 6.2),rnd.uniform(0,360))

    def furnish(self,mainland):
        """按群岛排序区分主渔港、灯塔、避风营与保留原貌的礁屿。"""
        density=self.h.max()
        human=self.index==0 or (self.group=="右湾" and self.index==1)
        if human and density>4.5:
            harbor=self.harbor(mainland)
            if harbor:
                x,y,yaw=harbor
                self.frame(x,y,yaw,"港口")
                if self.group=="右湾":
                    self.village(self.index==0)
                    start=self.xy(74,0)
                else:
                    start=self.xy(11,0)
                p=self.way(start)
                if p is not None and len(p)>1:
                    x,y=p[-1]
                    dx,dy=p[-1]-p[-2]
                    self.frame(x,y,math.degrees(math.atan2(dy,dx)),"观景")
                    if self.group=="右湾" and self.index==1:
                        self.tower()
                    else:
                        self.outlook(self.group=="左上")
                    if self.stop is None:
                        # 选择接近终点的缓坡；沿等高线前进的小路本身也可能具有较陡横坡。
                        candidates = p[max(0,len(p)-20):max(1,len(p)-2)]
                        def stability(a):
                            """优先安全的横坡，同时保留到高处观景点的视线。"""
                            x,y=a
                            gradient=np.hypot(self.z(x+1,y)-self.z(x-1,y),self.z(x,y+1)-self.z(x,y-1))/2
                            return gradient * 380 + 0.04*np.linalg.norm(a-p[-1])
                        anchor = min(candidates,key=stability)
                        aim = p[-1]-anchor
                        self.stop = (*anchor, float(self.z(*anchor)), math.degrees(math.atan2(aim[1],aim[0])))
                    for i in range(10,len(p)-3,22):
                        dx,dy=p[i+1]-p[i-1]
                        dist=math.hypot(dx,dy)
                        if dist>0:
                            self.frame(*p[i],math.degrees(math.atan2(dy,dx)),"路标")
                            self.lantern(0,-3,self.ground(0,-3))
                            self.keep(0,-3,1.1)
                print(self.name,"观景点",self.landmarks[-1:] if self.landmarks else "无",flush=True)
        if self.stop is None:
            # 小岛保留自然岸线，优先从面朝海湾、没有陡坡的一片草地进入。
            h=self.h
            gy,gx=np.gradient(h,self.step)
            threshold=min(18.0,max(4.0,float(h.max())*0.40))
            ix,iy=np.meshgrid(self.x0+np.arange(h.shape[1])*self.step,self.y0+np.arange(h.shape[0])*self.step)
            dist=np.hypot(mainland[0]-ix,mainland[1]-iy)
            face=(-gx*(mainland[0]-ix)-gy*(mainland[1]-iy))/np.maximum(dist,1)
            slope=np.hypot(gx,gy)
            score=-abs(h-threshold)*0.72-slope*130+face*16-0.005*(dist-dist.min())
            margin = self.z(ix+4,iy+4).clip(0,2)*self.z(ix-4,iy-4).clip(0,2)
            score[(h<2.8)|(margin<3.9)]=-1e10
            j,i=np.unravel_index(np.argmax(score),h.shape)
            x,y,z=float(ix[j,i]),float(iy[j,i]),float(h[j,i])
            self.stop=(x,y,z,math.degrees(math.atan2(mainland[1]-y,mainland[0]-x)))
        # 保留传送净空。林带原本的分布密度不因落点改变。
        self.sites.append((*self.stop[:2],5.4))
        self.coast()


def main():
    """核对所有资产包名，把岛屿近景、远景与陆上步道分别写入本次工作目录。"""
    manifest=json.loads((OUT/"islands.json").read_text(encoding="utf-8-sig"))
    houses=json.loads(BOOK.read_text(encoding="utf-8-sig"))
    by=defaultdict(list)
    for item in manifest["items"]:
        by[item["group"]].append(item)
    wide=np.load(PROJECT/"Saved/WideWorld/height.npy",mmap_mode="r")
    j,i=np.where(wide[::15,::15]>0.20)
    shore=np.stack((-10112+i*150,-1536+j*150),axis=1)
    data=([],[],[])
    stops=[]
    for group in ("右湾","左上","左下"):
        items = by[group]
        for index,item in enumerate(sorted(items,key=lambda s:s["order"])):
            isle=Island(item,index,data,houses)
            center=[isle.x0+(isle.h.shape[1]-1)*isle.step/2,isle.y0+(isle.h.shape[0]-1)*isle.step/2]
            mainland=shore[np.square(shore-center).sum(1).argmin()]
            isle.furnish(mainland)
            x,y,z,yaw=isle.stop
            stops.append({"name":isle.name,"x":round(float(x),2),"y":round(float(y),2),
                          "z":round(float(z),2),"yaw":round(float(yaw),2)})
    paths={row.split("\t",3)[1] for rows in data[:2] for row in rows}
    for path in paths:
        if path.startswith("/Game/") and not (PROJECT/"Content"/(path[6:]+".uasset")).is_file():
            raise FileNotFoundError(path)
    for file,rows in zip(("life","farlife"),data):
        (OUT/(file+".tsv")).write_text("\n".join(rows)+"\n",encoding="utf-8-sig")
    (OUT/"trails.json").write_text(json.dumps(data[2],ensure_ascii=False,separators=(",",":")),encoding="utf-8")
    (OUT/"stops.json").write_text(json.dumps(stops,ensure_ascii=False,indent=2),encoding="utf-8")
    print("近景、远景、步道路段数",*(len(x) for x in data),flush=True)


if __name__=="__main__":
    main()

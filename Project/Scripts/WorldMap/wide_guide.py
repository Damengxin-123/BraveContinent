"""拓宽大陆的游览地图。位置、海拔、地貌、道路均取自最终游戏数据。"""

import json
import math
from functools import lru_cache

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from wide_atlas import OUT, X0, Y0, DX, DY, fade
from widen import expand_x


# 白色用于大陆驿道，朱红用于上山路，琥珀色用于雪谷散步线。
DARK, WHITE, LIGHT, GOLD, RED = "#123447","#fffaeb","#aed8dd","#ffce68","#fe6142"


@lru_cache()
def font(size,bold=True):
    """共用 Windows 中文字体。"""
    return ImageFont.truetype("C:/Windows/Fonts/msyh"+("bd" if bold else "")+".ttc",size)


def text(d,xy,value,color=WHITE,size=25,anchor="lm",bold=True):
    """绘制中文标题、表格或居中标签。"""
    d.text(xy,value,fill=color,font=font(size,bold),anchor=anchor)


def basemap(h):
    """由游戏色层加山体晕渲，滨海水色按实际水深变化。"""
    colors = Image.open(OUT/"continent.png").convert("RGB").transform(
        (2561,3201),Image.Transform.EXTENT,(-0.8,-0.64,4096.8,4096.64),Image.Resampling.BICUBIC)
    bg = Image.new("RGB",colors.size)
    for j in range(0,len(h),160):
        a,b = max(0,j-2),min(j+162,len(h))
        height = h[a:b,:]
        dy,dx = np.gradient(height,10)
        relief = np.clip((0.56*dx+0.40*dy+0.71)/np.sqrt(1+dx**2+dy**2),0,1)
        land = np.asarray(colors.crop((0,a,2561,b)),dtype="f")
        land = land*0.90 + np.array((21,25,28),"f")
        land *= (0.51+relief[...,None]*0.72)
        land += (1-relief[...,None])*np.array((-4,3,23),"f")
        shore = fade(height,-58,0)**3
        water = [23,79,103] + shore[...,None]*[50,104,90]
        water += fade(height,-1.8,0)[...,None]*[126,53,38]
        image = np.where(height[...,None]>0,land,water)
        bg.paste(Image.fromarray(image[j-a:j-a+160].clip(0,255).astype("uint8")),(0,j))
    return bg


def panel(source,roads,bounds,size,small):
    """正投影地形、道路与地图标记。"""
    x,y,w,h = bounds
    a,b = (x-X0)/10+0.5,(y-Y0)/10+0.5
    im = source.transform(size,Image.Transform.EXTENT,(a,b,a+w/10,b+h/10),Image.Resampling.BICUBIC)

    def at(xx,yy):
        """北朝上，游戏世界坐标 Y 指向南。"""
        return round((xx-x)*size[0]/w),round((yy-y)*size[1]/h)

    d = ImageDraw.Draw(im)
    for outline in (True,False):
        for n,line in enumerate(roads):
            c = GOLD if n==len(roads)-1 else RED if n==len(roads)-2 else WHITE
            thickness = (3 if small else 4)+(2 if c != WHITE else 0)
            d.line([at(*xy) for xy in line],DARK if outline else c,thickness+4*outline,joint="curve")
    return im,d,at


def tag(d,loc,offset,title,main=False):
    """引线末端对应实际地标，返回标注占地用于避让峰值。"""
    x,y = loc
    u,v = x+offset[0],y+offset[1]
    col = GOLD if main else WHITE
    width = int(font(27).getlength(title))+26
    start = u if offset[0]>=0 else u-width
    d.line((x,y,u,v),DARK,6)
    d.line((x,y,u,v),col,2)
    d.ellipse((x-8,y-8,x+8,y+8),col,DARK,2)
    d.rounded_rectangle((start,v-25,start+width,v+25),8,DARK,outline=col,width=1)
    text(d,(start+13,v-2),title,col,27)
    return (min(start,x)-12,min(y,v-25)-12,max(start+width,x)+12,max(y,v+25)+12)


def ruler(d,x,y,pixels,meters):
    """宽度与地图横向米制比例一致。"""
    d.rounded_rectangle((x-20,y-51,x+pixels+20,y+16),8,DARK)
    for k,c in enumerate((WHITE,GOLD,WHITE,GOLD)):
        d.rectangle((x+round(pixels*k/4),y-2,x+round(pixels*(k+1)/4),y+2),fill=c)
    text(d,(x+pixels//2,y-26),f"{meters:.2f} 米",WHITE,22,"mm",False)


def label_summits(d,at,h,highest,blocked):
    """标记远离主峰且互相间隔至少 1500.00 米的可辨识雪峰。"""
    selected = [highest]
    # 在峰顶周围一百米内找不到更高的顶点，排除肩坡和细微起伏。
    nearby = h.copy()
    for k in (1,2,3,4):
        for axis in (0,1):
            nearby = np.maximum(nearby,np.maximum(np.roll(nearby,-k,axis),np.roll(nearby,k,axis)))
    seeds = np.argwhere((nearby==h) & (h>1050))
    for j,i in sorted(seeds,key=lambda p:-h[tuple(p)]):
        p = (X0+10*i,Y0+10*j)
        if min(math.dist(p,u) for u in selected)<1500:
            continue
        x,y = at(*p)
        label = f"{h[j,i]:.2f}"
        w = round(font(21).getlength(label))+10
        for dx,dy in ((14,0),(-w-14,0),(-w//2,-30),(-w//2,30)):
            rect = (min(x-8,x+dx),min(y-9,y+dy-17),max(x+8,x+dx+w),max(y+8,y+dy+17))
            x1,y1,x2,y2 = rect
            if x1<20 or y1<20 or x2>1080 or y2>900:
                continue
            if any(x2>=a and x1<=c and y2>=b and y1<=e for a,b,c,e in blocked):
                continue
            d.polygon([(x,y-8),(x-8,y+6),(x+8,y+6)],fill=WHITE,outline=DARK,width=2)
            d.text((x+dx+5,y+dy),label,anchor="lm",fill=WHITE,font=font(21),stroke_fill=DARK,stroke_width=3)
            selected.append(p)
            blocked.append((x1-14,y1-14,x2+14,y2+14))
            break
        if len(selected)==5:
            break
    return selected


def build():
    """拼合全境、天柱山放大图和主要地点的高程表。"""
    h = np.load(OUT/"height.npy")
    summit_y,summit_x = np.unravel_index(np.argmax(h),h.shape)
    main = (X0+summit_x*10,Y0+summit_y*10)
    roads = json.loads((OUT/"roads.json").read_text(encoding="utf-8-sig"))
    source = basemap(h)
    page = Image.new("RGB",(2460,1710),"#0B2739")
    d = ImageDraw.Draw(page)
    text(d,(46,64),"勇者大陆",WHITE,54)
    text(d,(307,69),"山海与驿道",LIGHT,32)
    for px,title,col in [(682,"大陆驿道",WHITE),(908,"盘山路",RED),(1090,"雪谷环线",GOLD)]:
        d.line((px,70,px+47,70),col,6)
        text(d,(px+60,69),title,WHITE,24)
    text(d,(1310,67),"天柱山",GOLD,44)
    text(d,(1482,69),"雪谷与两处地下城入口",LIGHT,29)
    text(d,(2408,69),"▲  峰顶海拔（米）",WHITE,23,"rm")

    # 左侧全图与右侧局部图均为真实横纵比例。
    zoom = (1388,8404,11000,9240)
    im,ink,at = panel(source,roads,(X0,Y0,DX,DY),(1232,1540),True)
    x,y,w,a = zoom
    ink.rectangle((*at(x,y),*at(x+w,y+a)),outline=GOLD,width=2)
    for title,p,offset in [
        ("白石城",(-50,-550),(-39,4)),("东林",(5488,1964),(68,-22)),
        ("白石山",(-805,3420),(-39,34)),("北林",(1148,4114),(26,24)),
        ("东部平原",(8658,8994),(-30,-76)),("河口林",(1908,8934),(-74,18)),
        ("死亡沙漠",(3228,7284),(43,-40)),("天柱山",main,(51,47)),
        ("西林",(1168,16934),(-60,-35)),("湖滨平原",(2628,16604),(-12,102)),
        ("南林",(4028,25974),(65,39))]:
        point = p if title=="天柱山" else (float(expand_x(*p)),p[1])
        tag(ink,at(*point),offset,title,title in ("白石城","天柱山"))
    ink.polygon([(1163,44),(1146,95),(1163,84)],WHITE)
    ink.polygon([(1163,44),(1180,95),(1163,84)],GOLD)
    text(ink,(1163,120),"北",WHITE,23,"mm")
    ruler(ink,57,1470,round(5000*1232/DX),5000)
    page.paste(im,(46,124))

    im,ink,at = panel(source,roads,zoom,(1100,924),False)
    blocked = []
    for name,p,anchor in [
        ("跨河石桥",(3908,10894),(-53,64)),("山脚入口",(5048,10204),(46,-70)),
        ("主峰",main,(42,-61)),("雪谷入口",(6268,12004),(-54,-20)),
        ("雪谷环线",roads[-1][90],(64,26)),("盘山路口",(4888,16604),(54,29))]:
        blocked.append(tag(ink,at(*p),anchor,name,name.endswith("入口") or name=="主峰"))
    blocked.append((822,815,1083,894))
    peaks = label_summits(ink,at,h,main,blocked)
    ruler(ink,845,872,200,2000)
    page.paste(im,(1310,124))
    d.rectangle((1309,123,2410,1048),outline=GOLD,width=2)

    text(d,(1310,1102),"地标坐标",WHITE,32)
    text(d,(2408,1102),"原点与游戏关卡一致  ·  单位米",LIGHT,24,"rm",False)
    cols = [1337,1846,2114,2384]
    # 广场取地形平台标高，桥面取桥梁设计标高，山路和峰顶取最终高程。
    start_x,start_y = roads[-2][0]
    start_z = h[round((start_y-Y0)/10),round((start_x-X0)/10)]
    rows = [["地点","X  向东","Y  向南","Z  海拔"]]
    for name,x,y,z in [
        ("白石城广场",-50,-550,6.0),("跨河石桥",3908,10894,7.40),
        ("山脚入口",5048,10204,140.0),("盘山路口",start_x,start_y,start_z),
        ("雪谷入口",6268,12004,920.0),("主峰",*main,h[summit_y,summit_x])]:
        rows.append([name,*(f"{float(k):.2f}".replace("-","−") for k in (x,y,z))])
    for n,row in enumerate(rows):
        v = 1143+n*61
        bg = "#214A5B" if n==0 else "#15374B" if n%2 else "#173D51"
        d.rectangle((1310,v,2409,v+59),fill=bg)
        for j,title in enumerate(row):
            text(d,(cols[j],v+30),title,GOLD if n==0 else WHITE,24,"lm" if j==0 else "rm",n==0 or j==0)
    for road,name,x in ((roads[-2],"盘山路",1310),(roads[-1],"雪谷环线",1880)):
        length = np.linalg.norm(np.diff(road,axis=0),axis=1).sum()
        text(d,(x,1624),f"{name}平面长  {length:.2f} 米",WHITE,25)
    page.save(OUT/"大陆路线图.png")
    page.resize((1476,1026),Image.Resampling.LANCZOS).save(OUT/"guide-preview.png")
    print("地图标注山峰", [(int(x),int(y)) for x,y in peaks])


if __name__=="__main__":
    build()

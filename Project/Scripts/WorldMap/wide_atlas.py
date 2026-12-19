"""为拓宽后的网格地形生成地貌色层、水深和独立的驿道距离场。"""

import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from highland_colors import fade


# 世界坐标单位为米，网格数据落在顶点上，贴图数据落在像素中心。
OUT = Path(__file__).resolve().parents[2] / "Saved" / "WideWorld"
X0, Y0, DX, DY = -10112.00, -1536.00, 25600.00, 32000.00
N = 4096


def texture(heights=None, zones=None, riverbanks=None, destination=None):
    """按脊谷、坡度和海拔绘制山地。沿用旧地形的海水深度编码。"""
    repaint = heights is not None
    if heights is None:
        heights = np.load(OUT/"height.npy")
    if zones is None:
        zones = Image.open(OUT/"biome.png").split()
    assert heights.shape == (3201,2561) and zones[0].size == (2561,3201)
    rng = np.random.default_rng(9740)
    src = (0.5,0.5,2560.5,3200.5)
    topo = Image.fromarray(heights).resize((N,N),Image.Resampling.BICUBIC,src)
    bands = [m.resize((N,N),Image.Resampling.BILINEAR,src) for m in zones]
    depth = np.clip(204 + heights*6.375,0,255).astype(np.uint8)
    alpha = Image.fromarray(depth).resize((N,N),Image.Resampling.BILINEAR,src)
    # 非循环斑块按世界距离采样，不因贴图的横纵拉伸变成等宽条纹。
    patches = []
    for w,d in ((290,290),(80,80),(27,27),(11,11),(46,112),(152,63)):
        pix = rng.integers(0,256,(round(DY/d),round(DX/w)),dtype=np.uint8)
        patches.append(Image.fromarray(pix).resize((N,N),Image.Resampling.BICUBIC))
    vein_source = np.asarray(patches[2])
    out = Image.new("RGB", (N,N))
    layers = Image.new("RGBA", (N,N)) if repaint else None
    for top in range(0,N,128):
        # 为梯度和曲率保留邻行，分段计算不产生色缝。
        low, hi = max(top-3,0),min(top+131,N)
        area = (0,low,N,hi)
        h = np.asarray(topo.crop(area))
        sand, woods, rock, beach = (np.asarray(p.crop(area),"f")/255 for p in bands)
        macro, lens, tuft, chip, fold, fold_y = (
            (np.asarray(p.crop(area),"f")-127.5)/127.5 for p in patches)
        gy,gx = np.gradient(h,DY/N,DX/N)
        grade = np.hypot(gx,gy)
        up = 1/np.sqrt(1+grade*grade)
        curvature = np.gradient(gx*up,DX/N,axis=1)+np.gradient(gy*up,DY/N,axis=0)
        valley = np.tanh(40*curvature)
        # 顺着每个坡面的落水线延长纹理。避免大块雪面上出现环形斑点。
        rr,cc = np.nonzero((grade>0.36) & (h>180))
        u = gx[rr,cc]/grade[rr,cc]*(N/DX)
        v = gy[rr,cc]/grade[rr,cc]*(N/DY)
        tracers = np.zeros_like(u)
        for dist in range(-85,86,10):
            ix = np.rint(cc+u*dist).astype(int).clip(0,N-1)
            iy = np.rint(low+rr+v*dist).astype(int).clip(0,N-1)
            tracers += (vein_source[iy,ix].astype("f")-127.5)/1000
        striae = np.zeros_like(h)
        striae[rr,cc] = tracers*fade(grade[rr,cc],0.36,0.7)
        colors = np.empty((*h.shape,3),"f")

        def tint(amount,paint):
            """覆盖一层按地点变化的 sRGB 手绘底色。"""
            colors[:] += (np.asarray(paint,dtype="f")-colors) * amount[...,None]

        colors[:] = (106,155,69)
        tint(0.43+0.40*macro, (184,195,90))
        tint(woods*0.91, (52,115,71))
        tint(sand, (233,184,113))
        # 林木围拢山麓并向山谷延伸，山脊的干草和风化石保留暖色。
        altitude = h + 86*macro + 38*lens - 21*valley
        waist = fade(altitude,125,360) * (1-0.72*sand)
        tint(waist, (102,142,90))
        cool = fade(altitude+100*valley+130*fold_y,224,555)
        tint(waist*cool, (54,99,83))
        cliff = fade(grade + 0.11*striae-0.13*valley,0.49,1.11)
        exposed = np.maximum(cliff, np.maximum(rock*(1-0.80*waist),fade(altitude,638,878)))
        tint(exposed, (153,143,130))
        tint(exposed*fade(altitude,525,1260)*0.86, (89,101,122))
        # 岩缝沿局部褶皱被打断，避免沿等高线反复画出平行色带。
        gash = fold*0.64+fold_y*0.48+lens*0.26+tuft*0.12+chip*0.04
        crack = (1-fade(np.abs(gash),0.04,0.22))*fade(lens+tuft,-0.65,0.35)
        warm = fade(fold_y+0.44*macro-0.36*valley,-0.06,0.64)
        tint(exposed*warm*0.32,(181,157,133))
        tint(exposed*crack*0.17,(61,73,94))
        tint(beach, (229,206,157))
        # 雪线的中心仍是 800.00 米。沟谷保雪，陡面和凸脊露出深浅相间的岩石。
        climate = h + 50*macro + 26*lens + 14*tuft + 62*gy*up + 37*valley
        snow = fade(climate,741,859)
        scoured = grade + 0.14*macro + 0.06*lens + 0.18*striae - 0.56*valley + 0.09*crack
        melt = 0.92*fade(scoured,0.65,1.10)
        snow *= 1-melt
        if repaint:
            # 河床与贴水岸坡铺湿砾，近水缓坡从湿土渐变到草地。
            bank = np.asarray(riverbanks.crop(area), dtype="f")/255
            gravel = fade(bank,.18,.78)
            green_bank = fade(bank,.025,.28)*(1-gravel)*(1-sand*.72)*(1-fade(altitude,600,850))
            tint(green_bank*.50,(91,142,94))
            tint(gravel*.83,(115,129,117))
            snow *= 1-gravel*.85
            # 减弱历史沙区在高坡上的残留，只让平缓、低海拔的干地和海岸出沙。
            earth = np.maximum.reduce((sand*(1-fade(grade,.25,.65)), beach, gravel))
            soil_weight = earth*(1-snow)
            stone_weight = (1-snow-soil_weight)*exposed
            grass_weight = np.maximum(0,1-snow-soil_weight-stone_weight)
            weights = np.stack((grass_weight,stone_weight,snow,soil_weight),axis=-1)
            pixels = np.rint(np.clip(weights,0,1)*255).astype(np.uint8)
            layers.paste(Image.fromarray(pixels[top-low:top-low+128]),(0,top))
        tint(snow,(224,236,248))
        tint(snow*fade(gx*up+0.55*valley,-0.35,0.81)*0.32,(170,202,227))
        variation = macro*4 + lens*2 + tuft*5 + chip*4
        variation += exposed*(fold*5 - striae*10 + tuft*4 + chip*3 - 10*valley)
        colors += (variation*(1-snow*0.78))[...,None]
        native = np.clip(colors[top-low:top-low+128],0,255).astype("uint8")
        out.paste(Image.fromarray(native),(0,top))
    if repaint:
        destination = destination or OUT
        out.save(destination/"地貌底色.png")
        layers.save(destination/"地表分层.png")
    else:
        out.putalpha(alpha)
        out.save(OUT/"continent.png")


def repaint_surface():
    """按主地图已核验的最终高度和河面网格生成地表专用底色及分层纹理。"""
    from widen import biome_weights
    source = OUT.parent/"TerrainGradeWork"
    h = np.fromfile(source/"current.f32",dtype="<f4").reshape(3201,2561)
    h += np.fromfile(source/"delta.f32",dtype="<f4").reshape(h.shape)
    if not np.isfinite(h).all():
        raise ValueError("地表高程含无效值")
    bank = Image.new("L",(N,N))
    draw = ImageDraw.Draw(bank)
    streams = json.loads((source/"water.json").read_text(encoding="utf-8"))
    for mesh in streams.values():
        xy = (np.asarray(mesh["vertices"])[:,:2]-(X0,Y0))*[N/DX,N/DY]
        points = [tuple(p) for p in xy]
        for tri in mesh["faces"]:
            draw.polygon([points[i] for i in tri],fill=255)
    bank = bank.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.GaussianBlur(1.65))
    zones = tuple(p.filter(ImageFilter.GaussianBlur(2.0)) for p in biome_weights(h).split())
    texture(h,zones,bank)


def repaint_native_waterbanks():
    """仅在旧水路、新河湖及河床调整带内更新湿岸材质。"""
    from widen import biome_weights
    job=OUT.parent/"NativeWaters"
    data=json.loads((job/"network.json").read_text(encoding="utf8"))
    delta=np.fromfile(job/"delta.f32",dtype="<f4").reshape(3201,2561)
    height=np.fromfile(job/"current.f32",dtype="<f4").reshape(delta.shape)+delta
    wet=Image.new("L",(N,N));draw=ImageDraw.Draw(wet)
    def pixel(p):
        """世界米制坐标转图谱像素。"""
        return ((p[0]-X0)*N/DX,(p[1]-Y0)*N/DY)
    for ring in list(data["shapes"].values())+[l["polygon"] for l in data["lakes"].values()]:
        draw.polygon([pixel(p) for p in ring],fill=255)
    area=wet.copy();old=json.loads((OUT.parent/"TerrainGradeWork"/"water.json").read_text(encoding="utf8"))
    draw=ImageDraw.Draw(area)
    for mesh in old.values():
        pts=[pixel(p) for p in mesh["vertices"]]
        for face in mesh["faces"]:draw.polygon([pts[i] for i in face],fill=255)
    from PIL import ImageChops
    shifted=Image.fromarray((abs(delta)>.002).astype(np.uint8)*255).resize((N,N),Image.Resampling.BILINEAR)
    area=ImageChops.lighter(area,shifted).filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.GaussianBlur(1.8))
    bank=wet.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.GaussianBlur(1.65))
    zones=tuple(b.filter(ImageFilter.GaussianBlur(2.0)) for b in biome_weights(height).split())
    texture(height,zones,bank,job)
    for name in ("地貌底色.png","地表分层.png"):
        with Image.open(job/name) as new, Image.open(OUT/name) as old:
            blended=Image.composite(new,old,area)
        blended.save(OUT/name)


def roads():
    """用非等距像素的实际米制尺寸建造道路中心线距离场，最大编码距离为 18.00 米。"""
    size = 8192
    field = np.full((size,size),255,dtype=np.uint8)
    step = np.array((DX,DY))/size
    for path in json.loads((OUT/"roads.json").read_text(encoding="utf-8-sig")):
        points = np.asarray(path)-(X0,Y0)
        for a,b in zip(points,points[1:]):
            lo = np.floor((np.minimum(a,b)-19)/step).clip(0,size).astype(int)
            hi = np.ceil((np.maximum(a,b)+19)/step).clip(0,size).astype(int)
            x = ((np.arange(lo[0],hi[0])+0.5)*step[0]-a[0])[None,:]
            y = ((np.arange(lo[1],hi[1])+0.5)*step[1]-a[1])[:,None]
            vx,vy = b-a
            p = np.clip((x*vx+y*vy)/max(1e-8,vx*vx+vy*vy),0,1)
            meters = np.hypot(x-p*vx,y-p*vy)
            cell = field[lo[1]:hi[1],lo[0]:hi[0]]
            distance = np.rint(np.minimum(18,meters)*(255/18)).astype(np.uint8)
            np.minimum(cell,distance,out=cell)
    Image.fromarray(field).save(OUT/"roads.png")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("target",nargs="?",choices=("land","roads","repaint","waterbanks"))
    target = parser.parse_args().target
    if target == "waterbanks":
        repaint_native_waterbanks()
    if target == "repaint":
        repaint_surface()
    if target in (None,"land"):
        texture()
    if target in (None,"roads"):
        roads()

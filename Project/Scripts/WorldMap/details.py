"""导出白石城、跨河石桥及大陆植被和岩石的米制实例清单。"""

from collections import Counter
from pathlib import Path

import numpy as np
from PIL import Image

import routes
import town


# 读取同一份网格高程，避免分块边缘和临水岸坡悬空。
PROJECT = Path(__file__).resolve().parents[2]
WORK = PROJECT / "Saved" / "WorldBuild"
NATURE = "/Game/外部资产/待整理资产/Stylized_PBR_Nature/Foliage/Assets/"
BIOMES = "/Game/Orasot_Bundle/Stylized_Landscape_5_Bioms/"
GREEN = BIOMES + "Biom_Green/StaticMeshes/"
SAND = BIOMES + "Biom_Desert/StaticMeshes/"


def clearance(obstacle):
    """逐圈扩张障碍网格，取不超过直线距离的保守间隔，远处截断。"""
    dist = np.where(obstacle, 0, 50).astype(np.uint8)
    ring = obstacle
    for step in range(1, 10):
        for axis in (0, 1):
            ring = ring | np.roll(ring, 1, axis) | np.roll(ring, -1, axis)
        dist[(dist == 50) & ring] = step * 5
    return dist


def sample_height(h, x, y):
    """沿网格左上至右下的对角线分成两个三角形插值，可同时采样多个点。"""
    u = (np.asarray(x) + 1152.00) * 0.20
    v = (np.asarray(y) + 896.00) * 0.20
    i, j = u.astype(int).clip(0, h.shape[1]-2), v.astype(int).clip(0, h.shape[0]-2)
    a, b = u-i, v-j
    return (h[j,i] * (1 - np.maximum(a,b)) + h[j+1,i+1] * np.minimum(a,b)
            + h[j+1,i] * np.maximum(b-a,0) + h[j,i+1] * np.maximum(a-b,0))


def reserved(x, y):
    """避开海港、街区、桥面桥台与沿途站点。"""
    town_core = (np.abs(x + 50) < 122) & (np.abs(y + 550) < 136)
    port = (np.abs(x + 50) < 60) & (y < -680)
    bridge = (np.abs(x - routes.BRIDGE_X) < 15) & (y > routes.BEGIN-18) & (y < routes.END+18)
    clear = town_core | port | bridge
    for px, py in routes.ANCHORS.values():
        clear |= (x-px)**2 + (y-py)**2 < 20**2
    return clear


def wilderness(write, h):
    """按地形和生境布置成片森林、稀疏丘陵树林、岸边棕榈与零星灌丛。"""
    rng = np.random.default_rng(3618)
    mask = np.asarray(Image.open(WORK / "biome.png"), dtype=np.float32) / 255.0
    road = Image.open(WORK / "roads.png").resize((1024, 1280), Image.Resampling.BOX)
    road_space = clearance(np.asarray(road) > 0)
    water_space = clearance(h <= 0.7)
    sy, sx = np.gradient(h, 5.0)

    def field(x, y, size):
        """连续的疏密斑块，给森林留出自然林窗与草地。"""
        lattice = rng.random((int(6400 / size)+3, int(5120 / size)+3))
        u, v = (x+1152)/size, (y+896)/size
        i, j = u.astype(int), v.astype(int)
        a, b = u-i, v-j
        return ((1-a)*((1-b)*lattice[j,i]+b*lattice[j+1,i])
                + a*((1-b)*lattice[j,i+1]+b*lattice[j+1,i+1]))

    def stamp(group, model, x, y, z, scale, spin, tilt=0):
        """按地形扇区划分实例，供世界分区加载和局部编辑。"""
        place = f"{group}{int((x+1152)//640)+1:02d}-{int((y+896)//640)+1:02d}"
        write(place, model, "", x, y, z, scale, scale, scale, spin, tilt)

    # 抖动采样保留树干间距，极低的林外权重使平原保持开阔。
    x, y = np.meshgrid(np.arange(-1145, 3965, 8), np.arange(-889, 5499, 8))
    x = x.ravel() + rng.uniform(-2.9, 2.9, x.size)
    y = y.ravel() + rng.uniform(-2.9, 2.9, y.size)
    i, j = np.rint((x+1152)/5).astype(int), np.rint((y+896)/5).astype(int)
    ri, rj = ((x+1152)/5).astype(int), ((y+896)/5).astype(int)
    desert, woods, rock, coast = mask[j, i].T
    z = sample_height(h, x, y)
    slope = np.hypot(sx[j,i], sy[j,i])
    roads, shore = road_space[rj,ri], water_space[j,i]
    safe = ~reserved(x,y)
    groves = 0.68 * field(x, y, 128) + 0.32 * field(x, y, 43)
    density = np.clip((groves - 0.32) * 4.3, 0, 1) ** 1.5
    pine = np.clip(0.1 + (z-18)/110 + 0.82*(field(x, y, 363)-0.4), 0, 1)
    foot = (z > 25) & (z < 102) & (rock < 0.4)
    palm = (shore < 45) & (desert > 0.34) & (z < 13)
    trees = (safe & (roads >= 9) & (shore >= 7) & (z > 1.4) & (slope < 0.66)
             & (rock < 0.58) & (z < 157) & ((desert < 0.30) | palm))
    weights = trees * density * (woods + 0.016 + 0.115*foot + 0.46*palm)

    def pick(n, w):
        """按地点权重抽样，每个候选点最多取一次。"""
        return rng.choice(len(x), min(n, np.count_nonzero(w)), replace=False, p=w/w.sum())

    broad = ("SM_Common_Tree_01", "SM_Common_Tree_03", "SM_Common_Tree_07")
    conifer = ("SM_Pine_Tree_1", "SM_Pine_Tree_2")
    trunks = pick(25000, weights)
    for k in trunks:
        if palm[k]:
            model = SAND + "SM_PalmTree"
            size = rng.uniform(0.7, 1.25)
        else:
            species = conifer if rng.random() < pine[k] else broad
            model = NATURE + species[rng.integers(len(species))]
            size = rng.uniform(1.20, 1.90) + woods[k] * 0.07
        stamp("林木", model, x[k], y[k], z[k]-0.15-0.54*slope[k], size, rng.uniform(0, 360))
    stand = np.zeros(h.shape, dtype=bool)
    stand[j[trunks], i[trunks]] = True
    trunk_dist = clearance(stand)[j,i]

    # 岩群在崖壁和水边较密，沙原采用暖色风化岩，避开道路和树干。
    rock_sites = safe & (roads > 15) & (z > -0.5) & (trunk_dist > 7.0)
    geology = (0.008 + 0.7*rock + 0.16*desert + 0.62*(shore < 22))
    outcrops = pick(4700, rock_sites * geology * np.clip(field(x,y,82)-0.30,0,1)**2)
    for k in outcrops:
        if desert[k] > 0.40:
            model, size = SAND + "SM_Rock_2", rng.uniform(0.24, 1.00)
        else:
            model, size = SAND + "SM_Gray_Rock_1", rng.uniform(0.65, 3.65)
            if rock[k] > 0.50 and trunk_dist[k] > 19 and roads[k] > 22:
                size *= 2.4
        spin = np.degrees(np.arctan2(sy[j[k],i[k]], sx[j[k],i[k]])) + rng.uniform(-15, 15)
        stamp("山石", model, x[k], y[k], z[k]-0.02*size, size, spin,
              np.degrees(np.arctan(slope[k])))

    # 临路草甸和花丛分组生成，项目中的短距剔除只用于草丛。
    small = (safe & (roads > 5) & (shore > 8) & (z > 1.4) & (slope < 0.36)
             & (rock < 0.45) & (trunk_dist > 2))
    small[outcrops] = False
    meadow = small * (0.16 + woods*0.25 + (roads < 26)*2.8) * (1 - desert*0.94)
    patches = pick(11500, meadow * (0.01 + density))
    spots = np.repeat(patches, rng.integers(1,5,len(patches)))
    dx, dy = x[spots] + rng.uniform(-1.50,1.50,len(spots)), y[spots] + rng.uniform(-1.50,1.50,len(spots))
    dz = sample_height(h,dx,dy)
    flowers = field(x[patches], y[patches], 81)
    flower_set = set(patches[flowers > 0.57])
    for k, tx, ty, tz in zip(spots, dx, dy, dz):
        spin = np.degrees(np.arctan2(sy[j[k],i[k]], sx[j[k],i[k]]))
        tilt = np.degrees(np.arctan(slope[k]))
        if desert[k] > 0.40:
            model = SAND + "SM_Bush_Yellow"
        elif k in flower_set:
            model = GREEN + "SM_Flower_1"
        else:
            model = NATURE + "SM_Bush"
        stamp("草丛", model, tx, ty, tz-0.05, rng.uniform(0.55,1.24), spin, tilt)


def build():
    """合并城镇、桥梁、植被实例，核对网格路径后写出带 BOM 的 UTF-8 清单。"""
    h = np.load(WORK / "height.npy")
    counts = Counter()
    assets = set()
    rows = []

    def ground(x, y):
        """城镇及桥梁的单点高程查询。"""
        return float(sample_height(h, x, y))

    def write(zone, mesh, tint, x, y, z, sx, sy, sz, yaw=0, pitch=0, roll=0):
        """保留小石板接缝和对齐精度，避免小部件在量化时重叠。"""
        if mesh.startswith("/Game/") and mesh not in assets:
            path = PROJECT / "Content" / (mesh[6:] + ".uasset")
            if not path.is_file():
                raise FileNotFoundError(path)
            assets.add(mesh)
        counts[zone[:2]] += 1
        values = (x, y, z, sx, sy, sz, yaw, pitch, roll)
        rows.append("\t".join([zone, mesh, tint, *(f"{n:.5f}" for n in values)]))

    def city(mesh, tint, x, y, *args, **kw):
        """按用途分组，成套住宅和公建保持在同一街区内。"""
        if y < -680:
            zone = "海港"
        elif "街坊住宅" in mesh:
            zone = "西街" if x < -50 else "东街"
        elif "市政厅预览" in mesh or "建筑群精修" in mesh:
            zone = "公建"
        elif abs(y+550) <= 22 and abs(x+50) <= 17:
            zone = "广场"
        elif y > -442 or abs(x+50) > 105:
            zone = "城墙"
        else:
            zone = "街道"
        write("白石城" + zone, mesh, tint, x, y, *args, **kw)

    def bridge(*args, **kw):
        """独立分组，便于在关卡中定位跨河桥。"""
        write("跨河石桥", *args, **kw)

    town.town(city, ground)
    routes.bridges(bridge, ground)
    wilderness(write, h)
    (WORK / "details.tsv").write_text("\n".join(rows) + "\n", encoding="utf-8-sig")
    print(dict(counts), "静态资产", len(assets), "合计", len(rows))


if __name__ == "__main__":
    build()

"""按白石城实测平地铺设海港街区。所有位置和尺寸以米计，朝海方向为 -Y。"""

import json
import math
import random
from pathlib import Path


def town(add, ground):
    """生成静态景观实例，保留原建筑、树木、船只和灯具的材质。"""
    city = "/Game/外部资产/地编资产/美术资产/单体静态网格体/"
    scene = "/Game/项目内容/"
    registry = Path(__file__).resolve().parents[3] / "美术资源/建筑组件/街坊住宅/住宅装配.json"
    homes = json.loads(registry.read_text(encoding="utf-8"))
    rng = random.Random(338)
    stone, trim, slate = "D6D3C5", "F4EDDE", "8395A2"
    blue, sky, gold = "205687", "32BAD5", "E3B34C"
    wood, lightwood, iron = "725044", "B68552", "43596A"
    paving = ("C4C6C0", "D0D0C7", "C9CCC9")
    cx, cy = -50.0, -550.0
    floor = ground(cx, cy) + 0.12

    def height(x, y):
        """把街区相对坐标换算为世界坐标后采样高程。"""
        return float(ground(cx + x, cy + y))

    def part(shape, color, x, y, z, w, d, h, yaw=0, pitch=0, roll=0):
        """提交实例，Z 表示世界标高，原生资产的尺寸参数表示缩放。"""
        add(shape, color, x + cx, y + cy, z, w, d, h, yaw, pitch, roll)

    def box(color, x, y, base, w, d, h, yaw=0):
        """从底面标高向上放置墙段、铺面或陈设。"""
        part("cube", color, x, y, base + h / 2, w, d, h, yaw)

    def drum(color, x, y, base, d, h):
        """用一层水平圆柱构筑圆形基座、柱或水面。"""
        part("cylinder", color, x, y, base + h / 2, d, d, h)

    def prefab(path, x, y, z, yaw=0, size=1.0):
        """复用已入库的静态网格体。"""
        part(path, "", x, y, z, size, size, size, yaw)

    def house(x, y, yaw, red=False):
        """按住宅构件清单复原联排住宅，翻转源文件的 Y 轴与旋转方向。"""
        name = "双户红陶米墙联排" if red else "双户青瓦石墙联排"
        a = math.radians(yaw)
        c, s = math.cos(a), math.sin(a)
        for item in homes[name]:
            dx, dy, dz = item["p"]
            prefab(city + "街坊住宅/" + item["mesh"],
                   x + c * dx + s * dy, y + s * dx - c * dy,
                   floor + dz, yaw - item["yaw"])

    def pave(x, y, w, d, detailed=False):
        """铺浅色石路，主轴及广场用错缝石板，连续路基承担碰撞。"""
        box(slate if detailed else paving[0], x, y, floor - 0.38,
            w, d, 0.352 if detailed else 0.38)
        if detailed:
            n = max(1, round(d))
            for j in range(n):
                left = -w / 2 - (j % 2)
                while left < w / 2:
                    a, b = max(left, -w / 2), min(w / 2, left + 2)
                    box(rng.choice(paving), x + (a + b) / 2, y - d / 2 + (j + 0.5) * d / n,
                        floor - 0.037, b - a - 0.018, d / n - 0.018, 0.037)
                    left += 2

    def light(x, y, base):
        """用带有金属罩和水晶材质的原有庭院灯形成连续灯列。"""
        drum(slate, x, y, base, 0.86, 0.22)
        prefab(scene + "玩家住宅/陈设/庭院灯", x - 0.78, y - 0.78, base + 0.20, size=1.56)

    def tree(x, y, red=False, planter=True):
        """原项目小乔木，树池内使用白石压边和矮灌木。"""
        z = height(x, y)
        if planter:
            drum(stone, x, y, z, 2.10, 0.50)
            drum(trim, x, y, z + 0.42, 2.24, 0.14)
            drum("58965B", x, y, z + 0.56, 1.97, 0.06)
            z += 0.58
            for i in range(10):
                angle = i * math.tau / 10
                bx, by = x + 0.72 * math.cos(angle), y + 0.72 * math.sin(angle)
                part("sphere", "58965B", bx, by, z + 0.08, 0.55, 0.55, 0.31)
                part("sphere", ("FD8880", trim, gold)[i % 3], bx, by, z + 0.21, 0.16, 0.16, 0.13)
        model = "红枫树_原形" if red else "梧桐树_窄冠"
        prefab(scene + "环境/可砍伐树木/模型/" + model, x, y, z - 0.03,
               rng.uniform(0, 360), rng.uniform(0.60, 0.76))

    def pennant(x, y, z, side):
        """蓝金悬幡，双面太阳徽记与金色横杆。"""
        drum(slate, x, y, z, 0.60, 0.35)
        drum(iron, x, y, z + 0.30, 0.11, 5.7)
        part("sphere", gold, x, y, z + 6.00, 0.22, 0.22, 0.22)
        x += side * 0.72
        box(gold, x, y, z + 5.58, 1.62, 0.08, 0.09)
        box(blue, x, y, z + 3.35, 1.16, 0.06, 2.23)
        box(gold, x, y, z + 3.42, 1.16, 0.08, 0.10)
        for offset in (-0.46, 0.46):
            box(gold, x + offset, y, z + 3.56, 0.04, 0.08, 2.02)
        for rot in range(0, 180, 45):
            part("cube", gold, x, y, z + 4.56, 0.72, 0.08, 0.047, pitch=rot)
        part("sphere", gold, x, y, z + 4.56, 0.30, 0.14, 0.30)

    def cargo(x, y, z):
        """单箱、叠箱和木桶组成小型货堆。"""
        stock = city + "城防与港务/货物/"
        for dx, dz in [(0, 0), (0.03, 0.82), (1.14, 0)]:
            prefab(stock + "木货箱", x + dx, y, z + dz, rng.uniform(-5, 5))
        prefab(stock + "货桶", x - 1.02, y + 0.19, z)

    def stall(side, y, color):
        """主街两侧的条纹棚铺和果蔬陈列台。"""
        x = side * 11.8
        for dx in (-1.30, 1.30):
            for dy in (-2.1, 2.1):
                box(wood, x + dx, y + dy, floor, 0.10, 0.10, 2.60 + 0.16 * side * dx)
        box(wood, x - side, y, floor, 0.82, 4.00, 0.90)
        box(lightwood, x - side, y, floor + 0.90, 0.97, 4.1, 0.08)
        for j in range(9):
            fabric = color if j % 2 == 0 else trim
            sy = y + (j - 4) * 0.51
            part("cube", fabric, x, sy, floor + 2.60, 3.27, 0.51, 0.046, pitch=side * 9)
            box(fabric, x - side * 1.60, sy, floor + 2.07, 0.05, 0.51, 0.27)
        for j in range(5):
            fruit = (gold, "FD8880", "58965B")[j % 3]
            tray = y - 1.52 + j * 0.76
            box(wood, x - side, tray, floor + 0.98, 0.64, 0.70, 0.13)
            for col in range(3):
                for row in range(4):
                    part("sphere", fruit, x - side + (col - 1) * 0.17, tray + row * 0.15 - 0.23,
                         floor + 1.16, 0.16, 0.15, 0.16)

    # 中央广场、主路和两侧公共建筑，台阶朝向喷泉。
    pave(0, 0, 32, 42, True)
    pave(0, -75.5, 16, 109, True)
    pave(0, 77.5, 16, 113, True)
    prefab(city + "市政厅预览/市政厅", -38.90, 0, floor, -90)
    prefab(city + "建筑群精修/海滨图书馆", 39.68, 0, floor, 90)
    prefab(city + "建筑群精修/西岸冒险者公会", -52, -57, floor, -90)
    prefab(city + "建筑群精修/东岸商人公会", 52, -57, floor, 90)

    for side in (-1, 1):
        for y in (-82, -32, 32, 82):
            pave(side * 49, y, 82, 8)
        for y in (-57, 57):
            pave(side * 22, y, 5, 42)
        pave(side * 59, 0, 7, 56)
        pave(side * 52, 57, 55, 6)
        for idx, y in enumerate((-97, -66, -46, 47, 66, 97)):
            house(side * 13, y, side * 90, idx == (1 if side < 0 else 4))
        for y in (-18, 0, 18):
            house(side * 68, y, side * 90)
        for y in (-66, -47, 47, 66):
            house(side * 89, y, side * 90)
        for j, x in enumerate((35, 53, 71)):
            house(side * x, 47, 0, j == 2)
            house(side * x, 67, 180, j == 0)
            house(side * x, -92, 0, j == 1)
            house(side * x, 92, 180, j == 2)
        for y in (-116, -78, -38, -18, 18, 38, 78, 102):
            pennant(side * (7.2 if abs(y) > 20 else 8.1), y, floor, -side)
        for y in (-109, -95, -65, -45, -24, 24, 47, 65, 97, 114):
            light(side * 6.55, y, floor)
        for y in (-103, -88, -56, -15, 15, 57, 88, 106):
            tree(side * (7.0 if abs(y) > 20 else 10.4), y, abs(y) == 88)
        for y in (-59, -40, -18, 0, 18, 39, 58, 77):
            tree(side * 98, y, planter=False)
        for x in (30, 47, 64, 81):
            tree(side * x, -99, planter=False)
            tree(side * x, 100, planter=False)
        for y in (-10, 10):
            stall(side, y, blue if side * y > 0 else "CB6748")
        for y in (-5, 5):
            prefab(scene + "玩家住宅/陈设/长凳", side * 9, y - 1.0, floor, 90)

    # 双层白石喷泉。内外花瓣形水纹环绕浮空双锥水晶。
    for dz, d, h, color in [(0, 10, 0.08, slate), (0.08, 9.55, 0.08, stone),
                             (0.16, 8.20, 0.08, trim), (0.24, 7.52, 0.24, sky),
                             (0.48, 1.4, 0.70, trim), (1.18, 2.9, 0.15, stone),
                             (1.33, 3.15, 0.12, trim), (1.45, 2.80, 0.03, sky),
                             (1.48, 0.74, 0.63, slate), (2.11, 1.05, 0.13, gold)]:
        drum(color, 0, 0, floor + dz, d, h)
    for i in range(40):
        a = i * math.tau / 40
        x, y = math.cos(a), math.sin(a)
        for color, w, h, z in [(stone, 0.31, 0.36, 0.24), (trim, 0.41, 0.12, 0.60)]:
            box(color, x * 3.78, y * 3.78, floor + z, w, 0.595, h, 9 * i)
        if i % 5 == 0:
            for j in range(11):
                t = j / 10
                r = 1.43 + 1.20 * t
                z = 1.45 + 1.15 * t - 2.12 * t * t
                angle = math.degrees(math.atan2(1.15 - 4.24 * t, 1.20))
                part("sphere", "9BE6EF", r*x, r*y, floor + z, 0.40, 0.09, 0.09, 9*i, angle)
    for i, sign in enumerate((-1, 1)):
        part("cone", sky, 0, 0, floor + 3.48 + sign * 0.49, 1.08, 1.08, 0.98,
             roll=180 * (1 - i))
    drum(gold, 0, 0, floor + 3.45, 1.10, 0.06)

    # 内陆城门和两翼围墙止于海岸步道，侧边预留街巷通路。
    for side in (-1, 1):
        for x in range(12, 109, 6):
            h = height(side*x, 112)
            box(stone, side*x, 112, h - 2, 6, 2.5, 8)
            box(trim, side*x, 112, h + 6, 6, 2.8, 0.32)
            for dx in (-2, 0, 2):
                box(stone, side*x + dx, 112, h + 6.31, 1.2, 1.75, 0.8)
        for y in range(-87, 110, 6):
            if min(abs(y - 32), abs(y + 32)) < 5:
                continue
            h = height(side*110, y)
            box(stone, side*110, y, h - 2, 2.5, 6, 7)
            box(trim, side*110, y, h + 5, 2.8, 6, 0.28)
        for x, y in ((9, 112), (110, 112), (110, -87)):
            x *= side
            h = height(x, y)
            drum(stone, x, y, h - 3, 8, 14)
            drum(trim, x, y, h + 10.8, 9, 0.65)
            part("cone", blue, x, y, h + 13.08, 9.28, 9.28, 3.32)
            drum(gold, x, y, h + 14.5, 0.28, 1.12)
    box(stone, 0, 112, floor + 6.4, 14, 2.82, 2.20)
    box(trim, 0, 112, floor + 8.6, 14, 3.12, 0.34)

    # 码头斜坡以横断面最高点贴地，保证边缘不埋入岸坡。
    pier = 1.68
    def road_level(y):
        """主路从海岸过渡到码头时保持堤顶连续。"""
        return max(pier, max(height(x, y) for x in (-6, 0, 6)) + 0.12)

    for y in range(-210, -130, 2):
        lo, hi = road_level(y), road_level(y + 2)
        z = (lo + hi) / 2
        angle = math.degrees(math.atan2(hi - lo, 2))
        part("cube", paving[0], 0, y + 1, z - 0.22,
             math.hypot(2, hi - lo) + 0.04, 12, 0.44, 90, angle)
        box(slate, 0, y + 1, -5, 11.98, 2, min(lo, hi) + 4.78)
        if y % 16 == 0:
            for side in (-1, 1):
                light(side * 5.25, y + 1, z)
                if y > -180:
                    tree(side * 9, y, planter=False)
    box(slate, 0, -215, -10, 91.96, 10, 10 + pier - 0.20)
    box(stone, 0, -215, pier - 0.20, 92, 10, 0.20)
    for x in (-36, -18, 16, 34):
        cargo(x, -211.1, pier)
        light(x + 3, -211.1, pier)
    for x in (-26, 0, 26):
        box(wood, x, -239, pier - 0.48, 4.62, 38, 0.38)
        for j in range(100):
            box(lightwood, x, -220 - (j + 0.5) * 0.38, pier - 0.11, 4.68, 0.37, 0.11)
        for side in (-1, 1):
            for j in range(7):
                drum(wood, x + side*2.27, -221-j*6, -17, 0.30, 19.1)
        light(x, -257, pier)
    for x, y, yaw, size in [(-32,-233,90,1.16),(-20.7,-247,-90,1.00),
                            (6.3,-244,90,1.26),(31.1,-232,90,0.95),
                            (89,-296,-34,1.40),(-156,-274,18,1.23)]:
        for key in "船体 船楼 甲板 船舷 帆具 五金 索具 主帆 前帆 后帆 门窗 魔力装置 货物".split():
            prefab(scene + "美术资产/单体静态网格体/船只/船只静态部件_" + key, x, y, 0, yaw, size)

    # 港堤东端的蓝白灯塔与八柱灯室。
    x, y = 42, -215
    for base, d, h, color in [(0,7,1,slate),(1,5.8,12,trim),(5,5.84,2,blue),
                               (13,7,0.55,slate),(13.55,4.8,2.35,gold),(15.9,6,0.45,trim)]:
        drum(color, x, y, pier + base, d, h)
    for j in range(8):
        a = j * math.tau / 8
        drum(iron, x + 2.44*math.cos(a), y + 2.44*math.sin(a), pier + 13.55, 0.19, 2.35)
    part("cone", blue, x, y, pier + 17.35, 6.70, 6.70, 2)
    part("sphere", gold, x, y, pier + 18.42, 0.40, 0.40, 0.40)

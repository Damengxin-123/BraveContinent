"""在白石城两翼、海滨和双峰谷口补种树林，保留中央广场到海港的视线。"""

import json

import numpy as np
from PIL import Image

from details import WORK, clearance, sample_height


def build():
    """给每片林地设定株数和生长方向，按距离、坡度与海拔拒绝不合适的点。"""
    rng = np.random.default_rng(819)
    terrain = np.load(WORK / "height.npy")
    dy, dx = np.gradient(terrain, 5.0)
    slope = np.hypot(dx, dy)
    road = Image.open(WORK / "roads.png").resize((1024, 1280), Image.Resampling.BOX)
    spacing = clearance(np.asarray(road) > 0)
    # 城市地坪和树池另由街区负责。野外景物按各自尺寸留出净空。
    occupied = []
    with (WORK / "details.tsv").open(encoding="utf-8-sig") as src:
        for line in src:
            row = line.split("\t")
            if row[0][:2] not in ("林木", "山石", "草丛"):
                continue
            x, y, scale = float(row[3]), float(row[4]), float(row[6])
            if -420 < x < 335 and -800 < y < 65:
                radius = {"林木": 6.0, "山石": 1.65*scale+1.5, "草丛": 1.4}[row[0][:2]]
                occupied.append((x, y, radius))
    out = []
    broad = ("SM_Common_Tree_01", "SM_Common_Tree_03", "SM_Common_Tree_07")
    pines = ("SM_Pine_Tree_1", "SM_Pine_Tree_2")
    # 相对喷泉的水平偏移、椭圆林地的两个半轴尺度和两侧各自的目标株数。
    belts = [
        (53, -126, 15, 6, 13), (99, -113, 10, 9, 16),
        (150, -77, 15, 18, 41), (173, -13, 24, 16, 44),
        (154, 64, 19, 22, 50), (98, 156, 25, 18, 45),
        (56, 190, 17, 27, 41), (65, 295, 23, 45, 50),
        (181, 170, 33, 40, 32), (55, 426, 25, 43, 29),
        (241, 246, 35, 47, 20),
    ]
    # 追加点与原树、石块共同参与净空检查。每轮只访问已填充的数据。
    cap = len(occupied) + 2*sum(b[-1] for b in belts)
    px, py, radii = np.empty((3, cap))
    taken = len(occupied)
    if taken:
        px[:taken], py[:taken], radii[:taken] = np.array(occupied).T
    for side in (-1, 1):
        for ex, ey, ax, ay, limit in belts:
            center_y = ey + (0 if ey < -90 else rng.uniform(-10, 10))
            added = 0
            for _ in range(limit * 90):
                u, v = side * rng.normal(ex, ax), rng.normal(center_y, ay)
                if abs(u) > 325 or abs(u) < (29 if v < 150 else 11) or not -158 < v < 555:
                    continue
                if abs(u) < 125 and -108 < v < 128:
                    continue
                if abs(u) < 144 and min(abs(v-32), abs(v+32)) < 7:
                    continue
                x, y = u-50, v-550
                i, j = int((x+1152)/5), int((y+896)/5)
                grade = float(np.max(slope[j:j+2,i:i+2]))
                if spacing[j,i] < 10 or grade > 0.69:
                    continue
                z = float(sample_height(terrain,x,y))
                if not 3.0 < z < 92.0:
                    continue
                size = rng.uniform(0.68, 0.97) if v < -95 else rng.uniform(0.98, 1.56)
                gap = 3.5 + 1.5 * size
                near = (px[:taken]-x)**2 + (py[:taken]-y)**2
                if np.any(near < np.maximum(gap, radii[:taken])**2):
                    continue
                pine_rate = 0.03 if v < 100 else min(0.70, 0.18+z*0.008)
                models = pines if rng.random() < pine_rate else broad
                key = models[rng.integers(len(models))]
                px[taken], py[taken], radii[taken] = x, y, gap
                taken += 1
                out.append([key, round(x,2), round(y,2), round(z-0.18-grade*0.62,2),
                            round(size,2), round(rng.uniform(0,360),2)])
                added += 1
                if added >= limit:
                    break
    assert 650 <= len(out) <= 900
    (WORK / "grove.json").write_text(json.dumps(out), encoding="utf-8")
    print("新增林木", len(out))


if __name__ == "__main__":
    build()

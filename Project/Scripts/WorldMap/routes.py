"""按实际高程铺设大陆驿路，输出道路遮罩，并为场景构建器提供跨河石桥。"""
import heapq
import json
import math
from pathlib import Path


# 石桥沿设计图 Y 轴，桥头压入滩地，陆路从桥面以外的两座桥台引入。
WORK = Path(__file__).resolve().parents[2] / "Saved" / "WorldBuild"
BRIDGE_X, BRIDGE_Z = 1443.00, 7.40
BEGIN, END = 1938.00, 2121.00
ANCHORS = {
    "白石城": (-50, -420), "北林": (408, 824), "河口林": (684, 1687),
    "北沙原": (1184, 1395), "北桥头": (BRIDGE_X, 1929),
    "南桥头": (BRIDGE_X, 2129), "湖东": (1550, 2530), "沙漠腹地": (1978, 2379),
    "南沙原": (1580, 3320), "湖滨平原": (960, 3040), "西林": (403, 3104),
    "南林": (1503, 4704), "东部平原": (2923, 2080), "东林": (2073, 444),
}
# 共用节点确保环线与支路连接，跨水只经过已建桥面。
CHAINS = [
    ["白石城", "北林", "北沙原", "北桥头"],
    ["北林", "河口林", "北桥头"],
    ["南桥头", "湖东", "湖滨平原", "西林", "南林", "东部平原", "东林"],
    ["南桥头", "沙漠腹地", "南沙原", "湖滨平原"],
]


def travel_cost(h):
    """用前后差分同时约束纵坡和横坡，对陡壁、水面及紧贴浅滩的路线加罚。"""
    import numpy as np

    dz = [np.maximum(abs(h - np.roll(h, -1, a)), abs(h - np.roll(h, 1, a))) / 5
          for a in (0, 1)]
    grade = np.hypot(*dz)
    margin = np.maximum.reduce([np.roll(grade, d, axis) for axis in (0, 1) for d in (-1, 0, 1)])
    cost = 1 + 2.75 * grade**2 + 22 * np.maximum(0, margin - 0.31)**2
    cost += 0.30 * np.maximum(0, 5 - h)**2
    cost[(h <= 1.00) | (grade >= 0.74) | (margin >= 0.91)] = np.inf
    return grade, cost


def find_path(start, goal, costs, width):
    """用 A* 寻路。斜向长步同时核对经过的两个网格，避免跨越不可走的坡面。"""
    tx, ty = goal % width, goal // width
    offsets = [(dy * width + dx, math.hypot(dx, dy) / 4,
                (dy // 2) * width + dx // 2 if abs(dx) + abs(dy) > 2 else 0)
               for dx in range(-2, 3) for dy in range(-2, 3) if math.gcd(dx, dy) == 1]
    best, prev = {start: 0.0}, {}
    frontier = [(0.0, start, 0.0)]
    while frontier:
        _, here, dist = heapq.heappop(frontier)
        if dist > best[here]:
            continue
        if here == goal:
            path = [here]
            while path[-1] != start:
                path.append(prev[path[-1]])
            return path[::-1]
        for offset, length, cross in offsets:
            nxt = here + offset
            total = dist + length * (costs[here] + costs[nxt] + costs[here + cross] + costs[nxt - cross])
            if total < best.get(nxt, math.inf):
                dx, dy = abs(tx - nxt % width), abs(ty - nxt // width)
                estimate = math.hypot(dx, dy)
                best[nxt], prev[nxt] = total, here
                heapq.heappush(frontier, (total + estimate, nxt, total))
    raise ValueError("没有可步行路线，请核对端点和山口")


def soften(points, grade, cost):
    """多次圆顺路线，锁住交汇点，并在陡坡和狭窄山口限制平滑幅度。"""
    import numpy as np

    # 各段先按等弧长细分，让山路与长直路采用相同的弯道半径。
    dist = np.insert(np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=1)), 0, 0)
    s = np.linspace(0, dist[-1], int(dist[-1]) + 2)
    route = np.column_stack([np.interp(s, dist, axis) for axis in points.T])
    for _ in range(72):
        trial = route.copy()
        trial[1:-1] = (route[:-2] + 2 * route[1:-1] + route[2:]) / 4
        x, y = np.rint(trial).astype(int).T
        safe = np.isfinite(cost[y, x]) & (grade[y, x] <= 0.55)
        route[safe] = trial[safe]
    return route


def networks(h):
    """在目标区域寻找平缓路口，按路网生成连续米制中心线。"""
    import numpy as np

    grade, cost = travel_cost(h)
    flat = cost.ravel().tolist()
    width = h.shape[1]
    nodes = {}
    for name, (x, y) in ANCHORS.items():
        col, row = round((x + 1152) / 5), round((y + 896) / 5)
        if name != "白石城" and not name.endswith("桥头"):
            # 在设计目标周围选平缓落点，避免路口落在坡脊。
            c, r = np.meshgrid(np.arange(col - 12, col + 13), np.arange(row - 12, row + 13))
            score = cost[r, c] + 0.001 * ((c - col)**2 + (r - row)**2)
            col, row = int(c.flat[score.argmin()]), int(r.flat[score.argmin()])
        nodes[name] = row * width + col
        assert math.isfinite(flat[nodes[name]]), name
    lines = {}
    for chain in CHAINS:
        for src, dst in zip(chain, chain[1:]):
            print(src, dst, flush=True)
            path = np.array(find_path(nodes[src], nodes[dst], flat, width))
            coords = np.column_stack((path % width, path // width)).astype(float)
            if src == "白石城":
                coords[0] = (np.array(ANCHORS[src]) + [1152, 896]) / 5
            coords = soften(coords, grade, cost)
            lines[src + "·" + dst] = np.round(coords * 5 - [1152, 896], 2).tolist()
    lines["石桥"] = [ANCHORS["北桥头"], ANCHORS["南桥头"]]
    return lines


def rasterize(lines):
    """按米制距离画圆头路段，用像素中心采样保留非正方形投影下的路宽。"""
    import numpy as np

    size = 4096
    xs = -1152 + (np.arange(size) + 0.5) * (5120 / size)
    ys = -896 + (np.arange(size) + 0.5) * (6400 / size)
    out = np.zeros((size, size), np.uint8)
    for line in lines.values():
        for (ax, ay), (bx, by) in zip(line, line[1:]):
            cols = np.searchsorted(xs, (min(ax, bx) - 5, max(ax, bx) + 5))
            rows = np.searchsorted(ys, (min(ay, by) - 5, max(ay, by) + 5))
            x = xs[None, cols[0]:cols[1]] - ax
            y = ys[rows[0]:rows[1], None] - ay
            dx, dy = bx - ax, by - ay
            u = ((dx * x + dy * y) / max(1e-9, dx**2 + dy**2)).clip(0, 1)
            distance = np.hypot(x - u * dx, y - u * dy)
            alpha = ((4.30 - distance) / 1.60).clip(0, 1)
            target = out[rows[0]:rows[1], cols[0]:cols[1]]
            np.maximum(target, (alpha * 255).astype(np.uint8), out=target)
    return out


def bridges(add, ground):
    """九孔白石拱桥。桥台埋入两岸，连续桥面承担碰撞，桥墩落到实际河床以下。"""
    stone, trim, gray = "D6D3C5", "F4EDDE", "8395A2"
    slab, blue, metal, gold = "C4C6C0", "205687", "43596A", "E3B34C"
    mid = (BEGIN + END) / 2
    piers = [mid - 81.00 + 18.00 * i for i in range(10)]

    def block(color, x, y, base, w, d, h):
        """相对桥轴定位砌块，基准高程取底面。"""
        add("cube", color, BRIDGE_X + x, y, base + h / 2, w, d, h)

    def lamp(x, y):
        """石柱上用蓝色尖顶与暖色灯罩标记桥头。"""
        block(metal, x, y, 8.66, 0.18, 0.18, 0.94)
        block(blue, x, y, 9.60, 0.54, 0.54, 0.13)
        block(gold, x, y, 9.73, 0.37, 0.37, 0.56)
        add("cone", blue, BRIDGE_X + x, y, 10.51, 0.82, 0.82, 0.44)

    # 整体通长路面防止角色在块间隙跌落。微薄的错缝面层只改变铺装颜色。
    block(slab, 0, mid, BRIDGE_Z - 0.58, 8.80, END - BEGIN, 0.58)
    for col in range(4):
        for i in range(61):
            y = BEGIN + 1.0 + (col % 2) * 1.5 + 3 * i
            color = ("D0D0C7", "C9CCC9", "C4C6C0")[(i + col + i // 7) % 3]
            block(color, (col - 1.5) * 1.81, y, BRIDGE_Z - 0.05, 1.79, 2.98, 0.056)
    for a, b in ((BEGIN, piers[0]), (piers[-1], END)):
        block(stone, 0, (a + b) / 2, 2.00, 8.46, b - a, 4.86)
    for i, y in enumerate(piers):
        bottom = min(-0.75, float(ground(BRIDGE_X, y)) - 2.40)
        block(stone, 0, y, bottom, 9.46, 2.20, 6.90 - bottom)
        block(gray, 0, y, 0.70, 9.74, 2.40, 0.34)
        block(trim, 0, y, 6.44, 9.71, 2.42, 0.35)
        for side in (-1, 1):
            x = side * 4.04
            block(stone, x, y, 7.32, 0.92, 0.96, 1.16)
            block(trim, x, y, 8.48, 1.06, 1.12, 0.18)
            if i % 3 == 0:
                lamp(x, y)

    for y0 in piers[:-1]:
        # 以一串切向拱石形成拱底，上方的竖向石块填满桥面以下的拱肩。
        for i in range(24):
            u, v = i / 12 - 1, (i + 1) / 12 - 1
            za, zb = 5.78 - 4.60 * u**2, 5.78 - 4.60 * v**2
            y = y0 + 9.00 + 7.91 * (u + v) / 2
            span = 7.91 / 12
            angle = math.atan2(zb - za, span)
            add("cube", trim, BRIDGE_X, y - 0.46 * math.sin(angle),
                (za + zb) / 2 + 0.46 * math.cos(angle),
                math.hypot(span, zb - za) + 0.09, 8.64 + 0.02 * (i % 2), 0.92,
                90.00, math.degrees(angle))
            base = max(za, zb) + 0.06
            block(stone, 0, y, base, 8.46, span, 6.90 - base)
    for side in (-1, 1):
        x = side * 4.04
        block(trim, side * 4.37, mid, 6.91, 0.33, 174.00, 0.24)
        block(stone, x, mid, 7.37, 0.50, 174.00, 0.92)
        block(trim, x, mid, 8.29, 0.64, 174.00, 0.14)
        for y in (mid - 87, mid + 87):
            block(gray, x, y, 7.35, 1.12, 1.14, 0.22)
            block(stone, x, y, 7.57, 0.94, 0.96, 2.53)
            block(trim, x, y, 10.10, 1.14, 1.16, 0.20)
            add("cone", blue, BRIDGE_X + x, y, 10.78, 1.42, 1.42, 0.96)


def main():
    """生成供材质与植被共用的单通道遮罩，以及供检查路线使用的米制中心线。"""
    import numpy as np
    from PIL import Image

    lines = networks(np.load(WORK / "height.npy"))
    (WORK / "roads.json").write_text(json.dumps(lines, ensure_ascii=False), encoding="utf-8")
    Image.fromarray(rasterize(lines)).save(WORK / "roads.png")


if __name__ == "__main__":
    main()

"""将主关卡的地形、水系和驿道绘成适用于游戏界面的俯视底图。"""

import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

# 贴图上方为世界负 Y，右侧为世界正 X；范围单位为米。
SAVED = Path(__file__).resolve().parents[2] / "Saved"
WEST, NORTH, WIDTH, HEIGHT = -10112.00, -4096.00, 25600.00, 34560.00
STEP, SIZE = 10.00, 4096


def read_json(path):
    """兼容设计工具保存的带 BOM 数据。"""
    return json.loads(path.read_text(encoding="utf-8-sig"))


def terrain():
    """拼合大陆、西岬和离岸岛屿的高度，保留实际岸线。"""
    # 官方编辑器导出的合成高程。空缺区块的零值对应深海。
    raw = np.asarray(Image.open(SAVED / "WorldMapUI" / "主关卡高程.png"), dtype=np.float32)
    assert raw.shape == (3430, 2541), "关卡网格范围已变化，需要重新核对底图映射"
    z = np.where(raw > 0, (raw - 32768) * .06, -58)
    h = np.asarray(Image.fromarray(z).resize((2561, 3457), Image.Resampling.BILINEAR)).copy()

    for folder, manifest in (("Islands", "islands.json"), ("Skerries", "skerries.json")):
        directory = SAVED / folder
        for island in read_json(directory / manifest)["items"]:
            z = np.fromfile(directory / island["file"], "<f4").reshape(island["ny"], island["nx"])
            x0, y0 = (island["x0"] - WEST) / STEP, (island["y0"] - NORTH) / STEP
            scale = island["step"] / STEP
            x1, y1 = x0 + scale * (island["nx"] - 1), y0 + scale * (island["ny"] - 1)
            left, top = max(0, int(np.ceil(x0))), max(0, int(np.ceil(y0)))
            right, bottom = min(h.shape[1], int(x1) + 1), min(h.shape[0], int(y1) + 1)
            if left >= right or top >= bottom:
                continue
            box = tuple((v - origin) / scale + 0.5 - 0.5 / scale for v, origin in
                        ((left, x0), (top, y0), (right, x0), (bottom, y0)))
            patch = Image.fromarray(z).transform((right-left, bottom-top), Image.Transform.EXTENT,
                                                box, Image.Resampling.BILINEAR)
            region = h[top:bottom, left:right]
            np.maximum(region, np.asarray(patch), out=region)
    return h


def ramp(values, lo, hi):
    """在两档颜色之间连续过渡，避免地貌断层。"""
    w = np.clip((values - lo) / (hi - lo), 0, 1)
    return w * w * (3 - 2 * w)


def draw_relief(h):
    """铺设清透蓝绿底色，再加绘受光山脊、灰白石面和海岸浪线。"""
    wide = SAVED / "WideWorld"
    layers = Image.open(wide / "地表分层.png").convert("RGBA").resize((2561, 3201))
    style = np.zeros((*h.shape, 3), dtype=np.uint8)
    layer = np.asarray(layers)
    fade_in = ramp(np.arange(3201), 0, 48)[:, None, None]
    style[256:] = np.rint(layer[:, :, 1:4] * fade_in).astype(np.uint8)
    y_gradient, x_gradient = np.gradient(h, STEP)
    image = Image.new("RGB", (h.shape[1], h.shape[0]))
    rng = np.random.default_rng(74)
    brush = Image.fromarray(rng.integers(0, 256, (110, 86), dtype=np.uint8))
    brush = np.asarray(brush.resize(image.size, Image.Resampling.BICUBIC))
    for top in range(0, len(h), 128):
        sl = slice(top, top + 128)
        z, dx, dy = h[sl], x_gradient[sl], y_gradient[sl]
        noise = brush[sl].astype(np.float32) / 255 - 0.5
        steep = np.hypot(dx, dy)
        light = (0.78 + 0.50*dx + 0.38*dy) / np.sqrt(1+steep*steep)
        stone, snow, sand = (style[sl, :, k].astype(np.float32) / 255 for k in range(3))
        land = np.broadcast_to([174, 200, 131], (*z.shape, 3)).astype(np.float32).copy()

        def tint(amount, rgb):
            """以栅格权重叠加一层局部色彩。"""
            land[:] += (np.asarray(rgb, dtype=np.float32) - land) * amount[..., None]

        tint(ramp(z+100*noise, 32, 360)*.77, (111, 162, 111))
        tint(ramp(z+145*noise, 245, 780)*.72, (120, 158, 147))
        tint(np.maximum(stone*.64, ramp(steep,.25,.93)*.54), (163, 164, 158))
        tint(np.maximum(snow*.95, ramp(z+75*noise, 790, 1070)*.92), (230, 239, 234))
        tint(np.maximum(sand*.36, (1-ramp(z, .00, 15.00))*.85), (232, 216, 168))
        shade = np.clip(light - .72, -.60, .29)
        land += shade[..., None] * np.asarray([85, 72, 76])
        land += noise[..., None] * 13
        # 三档稀疏的淡青岸线随海床深度走，不描绘额外的水系。
        shoal = ramp(z, -59, -3)
        ocean = np.asarray([74, 149, 185]) + shoal[...,None]*np.asarray([83, 69, 28])
        for level in (-26, -11, -2):
            wave = (1-ramp(np.abs(z-level), 0.25, 2.05))*.28
            ocean += (np.asarray([224, 246, 225])-ocean)*wave[..., None]
        ocean += noise[..., None]*8
        coast = ramp(z, -1.30, .70)
        rgb = ocean + (land-ocean)*coast[..., None]
        image.paste(Image.fromarray(rgb.clip(0, 255).astype("u1")), (0, top))
    return image.resize((SIZE, SIZE), Image.Resampling.BICUBIC)


def draw_features(image):
    """描绘游戏中的湖岸、河流和驿道，略加强窄水体的可见性。"""
    draw = ImageDraw.Draw(image)

    def pixel(x, y, *_):
        """世界平面坐标映射到贴图像素中心。"""
        return ((x-WEST)/WIDTH*SIZE - .5, (y-NORTH)/HEIGHT*SIZE - .5)

    routes = read_json(SAVED / "WideWorld" / "roads.json")
    for line in routes:
        points = [pixel(*p) for p in line]
        draw.line(points, fill="#92946f", width=4, joint="curve")
        draw.line(points, fill="#f1e7ba", width=2, joint="curve")

    hydro = read_json(SAVED / "NativeWaters" / "network.json")
    for name, river in hydro["rivers"].items():
        points = [pixel(*p) for p in river["points"]]
        # 先勾浅色河岸，再叠/连各段不同宽度的河面。
        for margin, color in ((4, "#b8e0ce"), (0, "#398fb4")):
            for a, b, width in zip(points, points[1:], river["width"][1:]):
                thickness = max(5 if name == "南谷河" else 4, round(width * SIZE / HEIGHT)) + margin
                draw.line([a, b], fill=color, width=thickness)
                r = thickness / 2
                draw.ellipse((b[0]-r, b[1]-r, b[0]+r, b[1]+r), fill=color)
    for lake in hydro["lakes"].values():
        poly = np.asarray(lake["polygon"])
        center = np.asarray(lake["center"])
        poly = center + (poly-center)*1.24
        coords = [pixel(*p) for p in poly]
        draw.polygon(coords, fill="#438fb9")
        draw.line(coords + coords[:1], fill="#d9f4e9", width=2, joint="curve")


if __name__ == "__main__":
    output = SAVED / "WorldMapUI"
    output.mkdir(exist_ok=True)
    base = draw_relief(terrain())
    draw_features(base)
    base.save(output / "山海底图.png")
    base.resize((900, 1215), Image.Resampling.LANCZOS).save(output / "地图预览.png")

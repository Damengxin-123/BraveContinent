"""只给远处保留有限数量的树冠群和紧凑的白石城轮廓。"""
from pathlib import Path
import argparse
import random
import math

WORK=Path(__file__).resolve().parents[2]/'Saved/Continent30'

def make(wide=False):
    """按林木实际位置聚合树冠，使远处免于逐棵绘制树叶。"""
    folder = WORK.parent / "WideWorld" if wide else WORK
    west = -10112.00 if wide else -3712.00
    rng=random.Random(374)
    packed={}
    with (folder/'wilds.tsv').open(encoding='utf-8-sig') as f:
        for row in f:
            zone,mesh,_,*v=row.strip().split('\t')
            if not zone.startswith('林木'): continue
            x,y,z,k=map(float,v[:4])
            pine='Pine' in mesh
            # 宽图山脊两侧落差较大，缩小垂直合并跨度以保留山腰树林的层次。
            key=(int(x//38),int(y//38),int(z//(10 if wide else 20)))
            packed.setdefault(key,[]).append((x,y,z,k,pine))
    with (folder/'distant.tsv').open('w',encoding='utf-8-sig') as f:
        def out(zone,mesh,col,x,y,z,w,d,h,yaw=0):
            """写入米制尺寸、基础颜色和转角。"""
            f.write('\t'.join([zone,mesh,col]+[f'{n:.4f}' for n in (x,y,z,w,d,h,yaw,0,0)])+'\n')
        for trees in packed.values():
            x,y,z,k,pine=(sum(t)/len(trees) for t in zip(*trees))
            if wide:
                # 高差大的地形上重心可能落在沟壑或道路中央，改用最近一株树的位置。
                x,y,z = min(trees, key=lambda p: (x-p[0])**2 + (y-p[1])**2)[:3]
            pine=pine>.52
            zone='远林'+str(int((x-west)//3840))+'之'+str(int((y+1536)//3840))
            r=min(42,(5.8 if pine else 7.7)*k*math.sqrt(len(trees)))
            col=rng.choice(('275248','32624B','2E5E4E') if pine else ('437636','517B3C','607F3A'))
            out(zone,'松冠' if pine else '树冠',col,x,y,z+k*.9,r,r,k*(7.4 if pine else 6.1),rng.random()*360)
        if wide and (WORK/'distant.tsv').exists():
            # 城市没有移动，复用旧轮廓的几何和屋顶配色。旧文件始终只读。
            with (WORK/'distant.tsv').open(encoding='utf-8-sig') as previous:
                f.writelines(row for row in previous if row.startswith('远城\t'))
            print(f"宽图远景树冠 {len(packed)} 组，沿用原港城轮廓")
            return
        # 城市代理收在原建筑内，在原建筑卸载后勾勒街区与海岸地标。
        def town(mesh,col,x,y,z,w,d,h):
            """以港城广场为局部原点。"""
            out('远城',mesh,col,x-50,y-550,z,w,d,h)
        for side in [-1,1]:
            for x,ys in [(14,(-97,-66,-46,47,66,97)),(69,(-18,0,18)),(89,(-66,-47,47,66))]+[(n,(-92,47,67,92)) for n in (35,53,71)]:
                for y in ys:
                    town('cube','DFDACC',side*x,y,10,9,12,8)
                    town('cube',rng.choice(['817E74','BA7953']),side*x,y,14.3,10,13,1)
            for x,y in [(39,0),(52,-57)]:
                town('cube','E8DECD',side*x,y,12,24,31,12)
                town('cube','888E8A',side*x,y,18.5,25,32,1)
            town('cube','DBCDBC',110*side,13,8.4,2,195,5)
            town('cube','DBCDBC',60*side,112,8.4,98,2,5)
            for x,y in [(110,112),(9,112),(110,-87)]:
                town('cylinder','F5EBD0',x*side,y,11.5,7.5,7.5,11)
                town('cone','315778',x*side,y,18,8,8,3)
        town('cube','E5D4B8',0,-215,.8,91,9,1)
        town('cylinder','F4EFC9',36,-215,8.5,5,5,15)

if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wide", action="store_true", help="从宽版大陆近景清单生成远景")
    make(parser.parse_args().wide)

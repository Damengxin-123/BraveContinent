"""大世界的生境、水深、雪坡和驿道距离场。输入为米。"""
import json
from pathlib import Path
import numpy as np
from PIL import Image
from palette import noise

ROOT=Path(__file__).resolve().parents[2]/'Saved/Continent30'

def fade(v,lo,hi):
    """平滑混合气候带，山脊裸岩与背风雪面有自然过渡。"""
    f=np.clip((v-lo)/(hi-lo),0,1)
    return f*f*(3-2*f)

def paint():
    """按高程和朝向着色，水深另存于透明度通道。"""
    h=np.load(ROOT/'height.npy')
    sand,wood,rock,beach=(np.asarray(Image.open(ROOT/'biome.png')).astype('f')/255).transpose(2,0,1)
    y,x=np.gradient(h,10)
    steep=np.hypot(x,y)
    macro=noise(h.shape,13).astype('f')
    chips=noise(h.shape,1.4).astype('f')
    rgb=np.empty((*h.shape,3),'f')
    def mix(t,c):
        """覆盖一个颜色层。"""
        f=t[...,None]
        rgb[:]=rgb*(1-f)+np.asarray(c,dtype='f')*f
    rgb[:]=[106,155,69]
    mix(.43+.42*macro,[184,195,90])
    mix(wood*.91,[52,115,71])
    mix(sand,[233,184,113])
    mix(fade(h,420,700),[137,148,108])
    mix(rock,[144,139,132])
    mix(fade(h,620,1040)*(.66+rock*.32),[86,98,124])
    mix(beach,[229,206,157])
    snow=fade(h+55*macro+27*chips+20*np.clip(y,-1,1),748,868)
    cliff=fade(steep+chips*.24,0.78,1.67)
    mix(snow*(1-cliff*.90),[218,233,250])
    stratum=(np.sin(h*.16+macro*4.1)*5+chips*10)*rock
    rgb+=((chips*10+stratum+macro*5)*(1-snow*.58))[...,None]
    dim=(2048,4096)
    box=(.5,.5,1536.5,3200.5)
    base=Image.fromarray(np.clip(rgb,0,255).astype('uint8')).resize(dim,Image.Resampling.BICUBIC,box)
    d=Image.fromarray(np.clip(h*6.375+204,0,255).astype('uint8')).resize(dim,Image.Resampling.BILINEAR,box)
    base.putalpha(d)
    base.save(ROOT/'continent.png')

def lanes():
    """逐线段求距离，用连续场避免近景驿道显露大尺寸像素。"""
    h,w=8192,4096
    step=np.array([15360/w,32000/h])
    d=np.full((h,w),18.0,'f')
    for path in json.loads((ROOT/'roads.json').read_text(encoding='utf-8-sig')):
        p=np.asarray(path)+[3712,1536]
        for a,b in zip(p,p[1:]):
            x0,y0=np.maximum(((np.minimum(a,b)-20)/step).astype(int),0)
            x1,y1=np.minimum(((np.maximum(a,b)+20)/step).astype(int)+1,[w,h])
            dx,dy=b-a
            x=(np.arange(x0,x1)[None,:]+.5)*step[0]-a[0]
            y=(np.arange(y0,y1)[:,None]+.5)*step[1]-a[1]
            t=np.clip((x*dx+y*dy)/max(dx*dx+dy*dy,1e-8),0,1)
            old=d[y0:y1,x0:x1]
            np.minimum(old,np.hypot(x-t*dx,y-t*dy),out=old)
    Image.fromarray((255*d/18).astype('uint8')).save(ROOT/'roads.png')

if __name__=='__main__':
    paint()
    lanes()

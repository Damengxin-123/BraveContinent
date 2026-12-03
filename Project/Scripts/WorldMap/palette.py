"""根据生境、坡面、高程和道路生成手绘色层。"""
from pathlib import Path
import numpy as np
from PIL import Image

out = Path(__file__).resolve().parents[2]/'Saved/WorldBuild'
rng = np.random.default_rng(41)

def noise(n, k):
    """首尾循环的柔和色斑。"""
    ky,kx = (k,k) if np.isscalar(k) else k
    freq=(ky*np.fft.fftfreq(n[0])[:,None])**2+(kx*np.fft.rfftfreq(n[1])[None,:])**2
    a=np.fft.irfft2(np.fft.rfft2(rng.normal(size=n))*np.exp(-2*np.pi**2*freq),s=n)
    return np.clip(a/(a.std()*2),-1,1)

def blend(a,b,t):
    """在显示色空间混合两个色层。"""
    return a*(1-t[:,:,None])+np.asarray(b)*t[:,:,None]

def generate():
    """生成地貌底色、大尺度水深及可平铺的笔触纹理。"""
    h=np.load(out/'height.npy')
    h.astype('<f4').tofile(out/'height.bin')
    sand,wood,stone,beach=np.array(Image.open(out/'biome.png')).astype('f').transpose(2,0,1)/255
    macro=noise(h.shape,17)
    chips=noise(h.shape,2)
    base=blend(np.array([115,165,75]),[188,192,96],.44+macro*.42)
    base=blend(base,[70,128,71],wood*.87)
    base=blend(base,blend(np.array([206,146,79]),[244,208,138],.60+.38*macro),sand)
    rock=blend(np.array([125,119,112]),[157,162,161],np.clip(h/145,0,1))
    stratum=(np.sin(h*.53+chips)*3+chips*11)[:,:,None]
    base=blend(base,rock+stratum,stone)
    base=blend(base,[235,215,166],beach)
    base+=((.45*noise(h.shape,.7)+.55*chips)*12)[:,:,None]
    base=Image.fromarray(np.clip(base,0,255).astype('uint8'))
    depth=Image.fromarray(np.clip(h*6.375+204,0,255).astype('uint8'))
    dim=(4096,4096)
    box=(.5,.5,1024.5,1280.5)
    base=base.resize(dim,Image.Resampling.BICUBIC,box)
    mask=Image.open(out/'roads.png').convert('L')
    base.paste((188,161,116),(0,0,*dim),mask)
    base.putalpha(depth.resize(dim,Image.Resampling.BILINEAR,box))
    base.save(out/'terrain.png',compress_level=3)
    n=(512,512)
    fine=np.stack([.22*noise(n,(3,7))+.17*noise(n,1.4)+.09*noise(n,.4),.44*noise(n,10),.44*noise(n,(2,9))],axis=-1)
    Image.fromarray(((fine+.5)*255).astype('uint8')).save(out/'grain.png')

if __name__=='__main__':
    generate()

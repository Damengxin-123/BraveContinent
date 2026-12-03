"""用连续的峰脊和逐级分叉的山肩塑造天柱山。坐标、高差和过渡宽度均为米。"""
import math
import numpy as np
from PIL import Image

# 主脊与山鞍错列，西面让出通往雪谷的登山通道。第三个分量是期望山脊标高。
CREST=[
    (6040,4830,315),(7010,5760,650),(8280,6720,1230),(8700,7570,1030),
    (8410,8530,1660),(7990,9560,1370),(8030,10820,2110),
    (8470,11980,1560),(7880,13120,1880),(8130,14350,1260),
    (7430,15380,1650),(7510,16600,1010),(6950,17820,1250),
    (6350,18860,790),(6160,20180,1080),(6350,21560,560),(5560,22600,300)]

# 以山脊、鞍部、次峰和末端丘陵构成弯曲的支脉。分叉点紧贴主山，末梢逐级降低。
ARMS=[
    [(8280,6720,1110),(9360,6320,760),(10420,5330,1110),(11440,5610,680),(12480,4730,200)],
    [(8410,8530,1590),(9200,8170,1180),(9910,7380,1340),(10750,7360,800),(11500,6980,620),(12610,7090,145)],
    [(8030,10820,2010),(9040,10200,1500),(9900,9800,1760),(10950,9940,1000),(11740,9420,650),(12670,9200,190)],
    [(8470,11980,1440),(9270,11640,1070),(9900,11730,1230),(10670,11420,870),(11720,11530,215)],
    [(7880,13120,1760),(8760,13220,1360),(9570,13820,1480),(10460,13870,820),(11150,14390,160)],
    [(7430,15380,1520),(8190,15570,1110),(9300,16360,1240),(10140,16340,650),(10740,17100,180)],
    [(6950,17820,1170),(7540,18300,850),(8400,18660,685),(9470,18340,250)],
    [(6160,20180,1010),(7040,20700,720),(7550,21690,730),(8400,23200,230)],
    [(8410,8530,1570),(7630,8370,1060),(6840,7830,1130),(6260,7870,850),(5550,8250,320)],
    [(8030,10820,1940),(7030,10160,1320),(6470,9320,1430),(5630,9130,760),(5010,9460,215)],
    [(8030,10820,2010),(6870,11030,1450),(6150,11190,1570),(5640,11770,1110),
     (5190,12700,1220),(4920,13750,680),(4210,14340,210)],
    [(7880,13120,1710),(7530,13880,1350),(6810,14420,970),(6130,14440,570)],
    [(7430,15380,1480),(6810,15980,1120),(5990,15960,675),(5550,16460,240)],
    [(6160,20180,990),(5620,21190,780),(4610,21960,910),(3530,21500,600),
     (2100,21260,560),(960,20650,660),(-980,20220,320)],
    [(6840,5500,665),(5450,5170,530),(4460,4170,850),(3670,3210,560),(2420,2080,665),(790,770,180)]]

def cubic(nodes,spacing=68.0):
    """沿折线的局部切线插值，圆滑转弯并保持过鞍处的高度连续。"""
    pts=np.array(nodes,dtype=float)
    for i,(a,b) in enumerate(zip(pts,pts[1:])):
        c,d=pts[max(0,i-1)],pts[min(len(pts)-1,i+2)]
        n=max(1,math.ceil(np.linalg.norm(b[:2]-a[:2])/spacing))
        for t in np.arange(n)/n:
            yield a+(b-a)*(3-2*t)*t*t+(.5*(b-c)*(1-t)-.5*(d-a)*t)*t*(1-t)
    yield pts[-1]

def forks(paths):
    """从分支的两侧生长错列的次级山肩，沿下降方向弯曲，留出排水沟。"""
    rng=np.random.default_rng(227)
    for path in paths:
        coords=list(cubic(path,135.0))
        for i in range(4,len(coords)-3,4):
            x,y,z=coords[i]
            if z<400: continue
            angle=math.atan2(*(coords[i+2]-coords[i-2])[1::-1])
            angle+=(1 if i%8==0 else -1)*rng.uniform(.61,1.39)
            reach=z*rng.uniform(.97,1.48)
            arc=[(x,y,z*.95)]
            for step,level in [(0.34,.79),(.37,.52),(.29,.20)]:
                angle+=rng.uniform(-.54,.54)
                x+=reach*step*math.cos(angle)
                y+=reach*step*math.sin(angle)
                arc.append((x,y,z*level))
            yield arc

def blur(a,sigma):
    """在粗网格平滑不同脊线相交产生的折痕。边缘使用镜像填充。"""
    padded=np.pad(a,24,mode='reflect')
    ny,nx=padded.shape
    k=np.fft.fftfreq(ny)[:,None]**2+np.fft.rfftfreq(nx)[None,:]**2
    return np.fft.irfft2(np.fft.rfft2(padded)*np.exp(-2*np.pi**2*sigma**2*k),s=padded.shape)[24:-24,24:-24].astype('f')

def smooth(t):
    """单位区间上的平滑过渡。"""
    a=np.clip(t,0,1)
    return a*a*(3-2*a)

def peaks(X,Y,h,coast):
    """叠加宽缓山核和多级分支；与旧地形、海岸相遇时渐变衔接。"""
    x,y=X[:,::4],Y[::4,:]
    stone=np.zeros((y.size,x.size),dtype='f')
    # 缓慢偏折山脊和水系，避免圆锥峰和一条直线上的重复峰头。
    wx=x+71*np.sin(y/651+x/982)+32*np.cos(y/253-x/431)
    wy=y+68*np.sin(x/517-y/1258)+29*np.cos(x/266+y/348)
    def spine(points,spread,cap):
        """叠加一条有上圆弧、缓长坡、山麓渐平的山脊。"""
        for cx,cy,z in cubic(points):
            r0=z*cap+45
            span=z*spread+115
            x0,x1=np.searchsorted(x[0],[cx-span-130,cx+span+130])
            y0,y1=np.searchsorted(y[:,0],[cy-span-130,cy+span+130])
            ix=np.s_[y0:y1,x0:x1]
            ds=(wx[ix]-cx)**2+(wy[ix]-cy)**2
            q=np.clip((np.sqrt(ds+r0*r0)-r0)/(math.hypot(span,r0)-r0),0,1)
            layer=z*(1-q)**1.68*(1+.39*q)
            np.maximum(stone[ix],layer,out=stone[ix])
    spine(CREST,1.68,.195)
    for p in ARMS: spine(p,1.32,.17)
    for f in forks(ARMS): spine(f,1.14,.13)
    # 多道宽浅的岩脊起伏；高频细节只进材质，避免步行面呈尖刺。
    a=.72*blur(stone,1.75)+.28*blur(stone,3.7)
    rng=np.random.default_rng(9363)
    def rock(sigma):
        """用非周期岩层扰动打散平行波纹，避免重复的正弦条纹。"""
        q=blur(rng.normal(size=stone.shape).astype('f'),sigma)
        return q/q.std()
    grain=rock(4.6)+.23*rock(2.2)
    corr=31*rock(8.7)+12*rock(2.8)+3.1*rock(1.1)+22*(.84-np.sqrt(.24+grain**2))
    a+=corr*smooth(a/590)
    # 留足尺寸补偿，像素中心严格对齐米制网格顶点。
    padded=Image.fromarray(np.pad(a,1,mode='edge'))
    high=np.asarray(padded.resize(h.shape[::-1],Image.Resampling.BICUBIC,(1.375,1.375,x.size+.625,y.size+.625)))
    # 山脚与重新生成的东部丘陵柔和交接。
    high=high*smooth(coast/640)
    joint=62.0
    lift=np.maximum(high-h,0)+np.maximum(joint-np.abs(high-h),0)**2/(4*joint)
    h+=lift*smooth(high/120)*smooth(coast/150)
    return h

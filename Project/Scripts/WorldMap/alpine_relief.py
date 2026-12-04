"""调整天柱山东坡、雪峰与山溪，所有坐标和高程均为米。"""
import json
import numpy as np
from widen import OUT, X, Y, soften


def blend(t):
    """生成两端斜率为零的过渡权重。"""
    t = np.clip(t, 0, 1)
    return t*t*(3-2*t)


def sculpt(source):
    """保留原始分水岭，在山肩减坡并为三座雪峰收尖。"""
    h = source.copy()
    region = np.s_[870:1850,1650:2180]
    old = source[region]
    x, y = X[:,1650:2180], Y[870:1850]
    weight = blend((x-6400)/1200)*blend((11400-x)/1300)*blend((y-7300)/1100)*blend((16600-y)/1400)
    gentle = soften(old,12)
    target = gentle - .20*np.maximum(gentle-320,0)
    for east,north,rx,ry in [(9570,8980,670,350),(9320,12200,710,380),(8800,14600,600,310)]:
        radius=np.hypot((x-east)/rx,(y-north)/ry)
        center=target[np.abs(y[:,0]-north).argmin(),np.abs(x[0]-east).argmin()]
        target += .82*blend((1.2-radius)/.7)*(center+.045*(x-east)-target)
    for north in (8500,10820,13120):
        local=(abs(y-north)<470)&(abs(x-8100)<650)
        j,i=np.unravel_index(np.argmax(np.where(local,old,-np.inf)),old.shape)
        radius=np.hypot(x-x[0,i],(y-y[j,0])*.94)
        target += 145.00*np.maximum(1-radius/420.00,0)**1.6
    h[region] += weight*(target-old)
    return h


def stream(h, east, north):
    """沿最低下坡方向追踪天然汇流线，在平地前形成浅潭收尾。"""
    j=int(round((north+1536)/10)); i=int(round((east+10112)/10))
    points=[]
    for step in range(340):
        points.append((j,i))
        choices=[((h[j,i]-h[j+dy,i+dx])/np.hypot(dx,dy),j+dy,i+dx)
                 for dx,dy in [(2,0),(-2,0),(0,2),(0,-2),(2,2),(2,-2),(-2,2),(-2,-2)]]
        grade,j,i=max(choices)
        if grade<.035 or h[j,i]<110: break
    assert len(points)>16
    water=[]
    original=h.copy()
    for k,(j,i) in enumerate(points):
        depth=2.00+min(2.00,k*.08)
        sl=np.s_[j-4:j+5,i-4:i+5]
        dy,dx=np.mgrid[-4:5,-4:5]
        r=np.hypot(dx,dy)*10
        w=blend((40-r)/23)
        surface=float(original[j,i])-1.20
        h[sl]=np.minimum(h[sl],original[sl]*(1-w)+(surface-depth+.002*r*r)*w)
        water.append([float(X[0,i]),float(Y[j,0]),surface])
    return water


def apply(source):
    """生成新的山地和河床，保存用于摆放溪面的米制中心线。"""
    h = sculpt(source)
    paths = [stream(h, x, y) for x, y in [(8830,10620),(8740,13060),(8660,8460)]]
    assert np.isfinite(h).all()
    assert all(np.all(np.diff(np.asarray(p)[:,2]) < 0) for p in paths)
    (OUT/"山溪.json").write_text(json.dumps(paths),encoding="utf-8")
    return h

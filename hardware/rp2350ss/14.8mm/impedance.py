"""Quasi-static odd mode using a 2-D electrostatic finite-volume mesh.
Run with Python 3, NumPy and SciPy. Dimensions in mm. See README.md.
"""
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.linalg import spsolve

def mesh(breaks, dx, focus):
    edges = [0.]
    for end in sorted(set(breaks)):
        if end <= edges[-1]:
            continue
        n = max(1, int(np.ceil((end - edges[-1]) / (dx if end <= focus else dx*6))))
        edges.extend(np.linspace(edges[-1], end, n + 1)[1:])
    return np.array(edges)

def odd(width, gap, pp=.0994, er=4.1, inner=False, dx=.004, etch=0, sides=None, exposed=False):
    # L2 is y=0. x=0 is the electric wall between opposite potentials.
    h, t = (1.265, .0152) if inner else (pp, .035)
    a = gap / 2
    b = a + width
    x = mesh([a, a+etch, b-etch, b, 1., 4.], dx, 1.)
    # An explicit list switches to the full domain. Additional copper is
    # held at zero AC potential. Positions are relative to the pair centre.
    if sides is not None:
        assert not inner and etch == 0
        edges = [a, b, 1.25, 4.] + [abs(i) for pair in sides for i in pair]
        half = mesh(edges, dx, 1.25)
        x = np.r_[-half[:0:-1], half]
    top = h+t
    mask = top+.01524
    cover = h + .03048
    if inner:
        cover = top + pp
        mask = cover + .03048
    y = mesh([h, top, cover, mask, 3.5], dx, mask)
    X,Y = np.meshgrid(x,y)
    xc,yc = (X[:-1,:-1]+X[1:,1:])/2, (Y[:-1,:-1]+Y[1:,1:])/2
    metal = (Y>=h)&(Y<=top)&(X>=a+etch*(Y-h)/t-1e-9)&(X<=b-etch*(Y-h)/t+1e-9)
    known = (metal|(X==0)|(Y==0)).ravel()
    under = (xc>a)&(xc<b)
    voltage = metal.astype(float)
    if sides is not None:
        voltage = voltage - voltage[:, ::-1]
        under = under | under[:, ::-1]
        known = (voltage != 0) | (Y == 0)
        for left, right in sides:
            known |= (Y >= h) & (Y <= top) & (X >= left) & (X <= right)
            under |= (xc > left) & (xc < right)
        known = known.ravel()
    if inner:
        eps = np.select([yc<h, yc<cover, yc<mask], [4.6, er, 3.8], 1.)
    else:
        eps = np.select([yc<h, yc<np.where(under,top if exposed else mask,cover)], [er,3.8], 1.)
    ids = np.arange(X.size).reshape(X.shape)
    i,j = ids[:-1,:-1].ravel(),ids[:-1,:-1].ravel()+len(x)
    v = np.concatenate([i,j,i,i+1])
    u = np.concatenate([i+1,j+1,j,j+1])
    ratio = np.diff(y)[:,None]/np.diff(x)[None,:]
    def solve(k):
        row = (k*ratio/2).ravel()
        col = (k/ratio/2).ravel()
        g = np.concatenate([row,row,col,col])
        A = coo_matrix((np.r_[g,g,-g,-g], (np.r_[v,u,v,u],np.r_[v,u,u,v])),
                       shape=(X.size, X.size)).tocsr()
        phi = voltage.ravel().copy()
        phi[~known] = spsolve(A[~known][:,~known], -(A @ phi)[~known])
        return np.sum(g*(phi[v]-phi[u])**2)
    c0,c = solve(1.),solve(eps)
    return (2 if sides is None else 4)*376.7303137/np.sqrt(c*c0), np.sqrt(c/c0)/.299792458

if __name__ == '__main__':
    # x = 8.02 mm at the centre of the main pair on A2.
    qspi = [(-.87,-.77),(-.64,-.54)]
    for label,w,g,kw in [
        ('A2', .165, .235, {}),
        ('fine', .165, .235, dict(dx=.0025)),
        ('narrow', .15, .25, {}),
        ('wide', .18, .22, {}),
        ('trapezoid', .165, .235, dict(etch=.01)),
        ('thick PP', .165, .235, dict(pp=.2104, er=4.4)),
        ('open sides', .165, .235, dict(sides=[])),
        ('+ QSPI', .165, .235, dict(sides=qspi)),
        ('+ QSPI + C14', .165, .235, dict(sides=qspi+[(.51,1.13)])),
        ('R3/R4 pads', .60, .23, dict(exposed=True)),
        ('A1 L3', .12, .19, dict(inner=True)),
    ]:
        z,delay = odd(w,g,**kw)
        print(f'{label:12s} {w:.3f}/{g:.3f} mm  {z:.2f} ohm  {delay:.3f} ps/mm')

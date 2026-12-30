"""Palette optimiser: k-means over 8x8 cells, 4 colours a palette (used by tools/ending.py)."""
import numpy as np
def rnd5(p): return np.round(np.clip(p,0,255)/255*31)/31*255
def errs(cells,pals):  # n,64,3 ; k,4,3 -> n,k
    d=((cells[:,None,:,None]-pals[None,:,None])**2).sum(4); return d.min(3).sum(2)
def km(px,w,k,rng,init=None,it=12):
    c=init.copy() if init is not None else px[rng.choice(len(px),k,p=w/w.sum())]
    for _ in range(it):
        q=((px[:,None]-c[None])**2).sum(2).argmin(1)
        for j in range(k):
            m=q==j
            if m.any():c[j]=(px[m]*w[m,None]).sum(0)/w[m].sum()
    return c
def optimise(cells,weight,npal,fixed=(),tries=10,iters=14,seed=1):
    """cells n,64,3 -> pals npal,4,3 (first len(fixed) kept)"""
    best=None
    for t in range(tries):
        rng=np.random.default_rng(seed+t);P=[]
        a=rng.integers(0,npal,len(cells)); 
        # seed by farthest cells
        first=cells[rng.integers(len(cells))];P=[f.astype(float) for f in fixed]
        while len(P)<npal:
            e=(errs(cells,np.array(P)).min(1) if P else np.ones(len(cells)))*weight+1e-6
            i=rng.choice(len(cells),p=e/e.sum());P.append(km(cells[i],np.ones(64),4,rng))
        P=np.array(P)
        for _ in range(iters):
            a=errs(cells,P).argmin(1)
            for j in range(len(fixed),npal):
                m=a==j
                if m.any():
                    px=cells[m].reshape(-1,3);w=np.repeat(weight[m],64);u,inv=np.unique(px,axis=0,return_inverse=True);P[j]=km(u,np.bincount(inv.ravel(),w),4,rng,P[j],3)
        P[len(fixed):]=rnd5(P[len(fixed):]);e=(errs(cells,P).min(1)*weight).sum()
        if best is None or e<best[0]:best=(e,P)
    return best[1]

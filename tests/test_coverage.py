from gl_check import *
from itertools import product
base=Path('tests/fixtures/alpha49.comp').read_text()
new=Path('PortalRTX_Alpha50/alpha50.comp').read_text()
w,h=341,193
edge=np.array([1-1/w,1-1/h])
ndc=np.stack(np.meshgrid(2*(np.arange(w)+.5)/w-1,2*(np.arange(h)+.5)/h-1),axis=-1)
t=setup(w,h,probe=True)
p=init(new.replace('imageStore(targetImage,p,scene);','imageStore(targetImage,p,vec4(unbounded,strength50,1.0));'),True)
rng=np.random.default_rng(50)
cases=list(product([65,92,120],[(0,0,0),(1,0,0),(0,1,0),(4,0,0),(0,4,0),(-24,0,0),(0,24,0),(0,-24,0),(14,-15,3),(-15,14,-3),(5,10,8),(20,13,0),(-20,-13,0)]))
cases += [(float(rng.uniform(65,125)),tuple(rng.uniform([-24,-24,-8],[24,24,8]))) for _ in range(180)]
full=limited=0;strength=[];detmin=1;maxerr=0
for fov,ang in cases:
 H=homography(*ang[:2],fov,w/h,ang[2]);got=run42(p,t,H,.85)
 q=got[:,:,:2];s=float(got[0,0,2]);strength.append(s)
 assert np.isfinite(got).all() and np.max(np.abs(q)-edge)<2e-6
 assert np.all(got[:,:,2]==s) and 0<=s<=1
 if s==1:full+=1
 else:limited+=1
 # Match a single global homography, not a local per-edge transform.
 M=np.eye(3)*(1-s)+(H/H[2,2])*s
 a=np.concatenate([ndc*.75*np.array([1,-1]),np.ones((h,w,1))],axis=-1)@M.T
 expected=a[...,:2]/a[...,2:]*[1,-1]
 err=np.max(np.abs(q-expected));maxerr=max(maxerr,err);assert err<2e-6
 i=q[:-1,1:]-q[:-1,:-1];j=q[1:,:-1]-q[:-1,:-1]
 det=np.min(i[:,:,0]*j[:,:,1]-i[:,:,1]*j[:,:,0]);assert det>0
 detmin=min(detmin,det)
 if max(map(abs,ang))<=1:assert s==1
print('PASS',len(cases),'coverage cases',full,'full',limited,'limited', 'minimum strength',min(strength),'max global homography error',maxerr,'min determinant',detmin)
for H in [np.zeros((3,3)),np.full((3,3),np.nan),np.full((3,3),np.inf),np.diag([-1,1,1])]:
 # Last matrix may globally limit or reject; all output must remain finite and bounded.
 got=run42(p,t,H,.85)
 assert np.isfinite(got).all() and np.max(np.abs(got[:,:,:2])-edge)<2e-6
print('PASS four malformed matrices')
# Temporal continuity across coverage threshold.
last=None;maxdelta=0
for ang in np.linspace(0,24,121):
 got=run42(p,t,homography(0,ang,92,w/h),.85)
 if last is not None:maxdelta=max(maxdelta,np.max(np.abs(got[:,:,:2]-last)))
 last=got[:,:,:2].copy()
assert maxdelta<.02
print('PASS 121-step pitch sweep; maximum adjacent NDC delta',maxdelta)
w,h=960,600
src=np.full((h,w,4),[90,110,130,255],np.uint8)
org=np.array([w-8-316,8]);end=org+[316,200]
src[org[1]:end[1],org[0]:end[0],:3]=np.rint(np.array([11,15,19])*225/255+src[0,0,:3].astype(float)*30/255)
src[48:52,org[0]+40:org[0]+60,:3]=[230,230,230]
t=setup(w,h,src)
p0,p1=init(base),init(new)
assert np.array_equal(run42(p0,t,np.eye(3),.85,True),run42(p1,t,np.eye(3),.85,True))
for ang in [(0,0),(4,0),(-8,2),(10,-7),(24,0),(0,-24)]:
 x=run42(p1,t,homography(*ang,aspect=w/h),.85,True)
 assert np.array_equal(x[48:52,org[0]+40:org[0]+60,:3],src[48:52,org[0]+40:org[0]+60,:3])
print('PASS identity image parity and six HUD cases')

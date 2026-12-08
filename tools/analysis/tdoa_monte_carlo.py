import numpy as np
rng=np.random.default_rng(1)
H=100.0
S=np.array([[-H,H],[H,H],[-H,-H],[H,-H]])
def c_of(T): return 331.3*np.sqrt(1+T/273.15)/1000  # mm/us
def solve(t,S,c,x0=(0,0)):
    # unknowns x,y,t0 ; model t_i = t0 + |p-s_i|/c
    p=np.array([x0[0],x0[1],t.min()-100/c],float)
    for _ in range(30):
        d=np.hypot(p[0]-S[:,0],p[1]-S[:,1]); d=np.maximum(d,1e-9)
        r=t-(p[2]+d/c)
        J=np.column_stack([(p[0]-S[:,0])/d/c,(p[1]-S[:,1])/d/c,np.ones(len(S))])
        dp=np.linalg.lstsq(J,r,rcond=None)[0]; p+=dp
        if np.abs(dp[:2]).max()<1e-7: break
    return p[:2]
def trial(pt,sig,n=3000,Ttrue=20,Tass=20,spos=0.0,chdelay=0.0):
    errs=[]
    ct,ca=c_of(Ttrue),c_of(Tass)
    for _ in range(n):
        Sa=S+rng.normal(0,spos,S.shape) if spos else S   # assumed positions wrong
        t=np.hypot(pt[0]-S[:,0],pt[1]-S[:,1])/ct + rng.normal(0,sig,4)
        if chdelay: t=t+rng.normal(0,chdelay,4)
        p=solve(t,Sa,ca)
        errs.append(np.hypot(*(p-np.array(pt))))
    e=np.array(errs); return np.percentile(e,95)
pts=[(0,0),(20,0),(50,50)]
print("Sensors at +/-%.0f mm square; 95th pct radial error (mm)"%H)
print("timing sigma(us) | " + " | ".join(f"{p}" for p in pts))
for s in [0.05,0.1,0.25,0.5,1,2,5]:
    print(f"{s:6} | "+" | ".join(f"{trial(p,s,1500):.3f}" for p in pts))
print("\nTemperature error only (true 25C, assumed 20C):"," | ".join(f"{p}:{trial(p,1e-6,50,25,20):.3f}" for p in pts))
print("Temperature error 1C:"," | ".join(f"{p}:{trial(p,1e-6,50,21,20):.3f}" for p in pts))
print("Sensor position error sigma 0.5mm:"," | ".join(f"{p}:{trial(p,1e-6,1500,spos=0.5):.3f}" for p in pts))
print("Sensor position error sigma 0.1mm:"," | ".join(f"{p}:{trial(p,1e-6,1500,spos=0.1):.3f}" for p in pts))
print("Per-channel fixed delay mismatch sigma 1us:"," | ".join(f"{p}:{trial(p,1e-6,1500,chdelay=1.0):.3f}" for p in pts))
print("ADS1115 860SPS quantisation (uniform, sigma=1163/sqrt12 us):"," | ".join(f"{p}:{trial(p,1163/np.sqrt(12),500):.1f}" for p in pts))
print("192kHz audio ADC no interpolation (sigma=5.21/sqrt12):"," | ".join(f"{p}:{trial(p,5.21/np.sqrt(12),1500):.3f}" for p in pts))

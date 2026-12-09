import sys, os, csv
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, onnxruntime as ort
from frontend_ref import log_mel, SR
t=np.arange(SR*8)/SR
x=0.3*np.sin(2*np.pi*(300+400*t)*t)+0.1*np.sin(2*np.pi*2500*t)*(np.fmod(t,0.5)<0.25)
lm=log_mel(x)
ref=np.stack([lm[i*48:i*48+96] for i in range(15)]).astype(np.float32)
s=ort.InferenceSession(sys.argv[1])
pr=s.run(None,{"patch":ref[:,None]})[0]
for r in (16,48,44):
    c=np.fromfile(f"/tmp/patches{r}.bin",dtype=np.float32).reshape(-1,96,64)
    n=min(len(c),len(ref))
    d=np.abs(c[:n]-ref[:n])
    pc=s.run(None,{"patch":c[:n,None]})[0]
    print(f"{r}k: logmel max|diff|={d.max():.4f} mean={d.mean():.5f}  probs max|diff|={np.abs(pc-pr[:n]).max():.4f}  top1一致={np.mean(pc.argmax(1)==pr[:n].argmax(1)):.2f}")

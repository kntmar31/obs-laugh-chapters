import sys, os, csv
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, onnxruntime as ort
from frontend_ref import log_mel, SR
names=[r[2] for r in list(csv.reader(open(sys.argv[2])))[1:]]
s=ort.InferenceSession(sys.argv[1])
def top(w,label):
    lm=log_mel(w.astype(np.float64))[:96].astype(np.float32)
    p=s.run(None,{"patch":lm[None,None]})[0][0]
    i=np.argsort(-p)[:3]
    print(label, [(names[j],round(float(p[j]),3)) for j in i], "laugh=",round(float(p[13:19].max()),3))
t=np.arange(int(SR*1.0))/SR
rng=np.random.default_rng(0)
top(np.zeros_like(t),"silence")
top(0.5*np.sin(2*np.pi*1000*t),"sine1k")
top(0.3*rng.standard_normal(len(t)),"noise")
# 擬似「はははっ」: 5Hzで断続する、基本周波数220Hzの声っぽい倍音
env=(np.sin(2*np.pi*5*t)>0.2)*1.0
voice=sum(np.sin(2*np.pi*220*k*t)/k for k in range(1,15))
top(0.2*env*voice*(1+0.3*rng.standard_normal(len(t))),"pseudo-haha")

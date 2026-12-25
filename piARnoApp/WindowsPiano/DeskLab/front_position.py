"""Front-view landmark quality. Simulation and click supervision, separate from TapNet."""
import math,random,time

def examples(seed,count):
    rng=random.Random(seed)
    for _ in range(count):
        # Oblique pinhole view of PIP -> DIP -> tip in palm-width units.
        yaw=rng.uniform(-1.1,1.1)
        tilt=rng.uniform(-.9,1.25)
        size=rng.uniform(.07,.35)
        dist=1/size
        def segment(theta,length):
            return (math.sin(yaw)*math.cos(theta)*length,math.sin(theta)*length,math.cos(yaw)*math.cos(theta)*length)
        u=segment(tilt,.30)
        v=segment(tilt+rng.uniform(-.45,.9),rng.uniform(.18,.30))
        def project(vec):
            x,y,z=vec
            return (dist*x/(dist-z),dist*y/(dist-z),z)
        a=project([-x for x in u])
        u=[-x for x in a]
        v=project(v)
        margin=rng.uniform(0,.35)
        occluded=rng.random()<(.7 if margin<.06 else .35)
        noise=rng.uniform(.09,.54) if occluded else rng.uniform(.006,.05)
        delta=[rng.gauss(0,noise) for i in range(3)]
        v=[x+y for x,y in zip(v,delta)]
        l=math.hypot(*u)
        r=math.hypot(*v)
        cosine=sum(x*y for x,y in zip(u,v))/max(1e-8,l*r)
        gap=math.hypot(*(d+rng.gauss(0,.07) for d in delta[:2])) if rng.random()>.15 else 0
        yield [1,min(3,abs(r/l-.8)),1-cosine,min(3,gap),max(0,1-margin/.09),min(3,abs(r-.24))],int(math.hypot(*delta[:2])<.13)

def train(labels):
    data=list(examples(771,4200))
    validation=list(examples(910,1200))
    def score(w,x):
        return 1/(1+math.exp(-max(-30,min(30,sum(a*b for a,b in zip(x,w))))))
    def loss(w):
        return sum((score(w,x)-y)**2 for x,y in validation)/len(validation)
    rows=[(v['x'],int(v['error']<.13)) for v in labels.values()]
    data+=rows*min(16,1600//max(1,len(rows)))
    w=[0.]*6
    rng=random.Random(77)
    best=float('inf')
    for epoch in range(12):
        rng.shuffle(data)
        for x,y in data:
            grad=.06*(y-score(w,x))
            for j,v in enumerate(x):w[j]+=(grad*v-.000005*w[j])
        err=loss(w)
        if err<best:best=err;weights=w[:]
    good=bad=fp=fn=0
    for x,y in validation:
        hit=score(weights,x)>=.35
        if y:good+=1;fn+=not hit
        else:bad+=1;fp+=hit
    return dict(weights=weights,labels=len(rows),sim=4200,valid=len(validation),bad=bad,good=good,
                accepted_bad=fp,rejected_good=fn,brier=best,time=int(time.time()))

def validate(d):
    x=d['x']
    if not (isinstance(x,list) and len(x)==6 and x[0]==1 and all(0<=a<=3 for a in x)
            and 0<=d['error']<50 and d['view'] in (0,1)):raise ValueError()
    return dict(x=x,error=d['error'],view=d['view'])

"""Independent Python re-implementation of flight.rs and aircraft.rs of the Rust simulator
(https://github.com/TanmayDabhade/flightsim, commit 42b3ad2). It DERIVES reference numbers; its output has never been
compared with the Rust program. Known defects of the old model are kept. Flat local frame (+X east, +Y up, -Z north).
Standard library only. The equations are explained in docs/migration/FLIGHT_MODEL_REFERENCE.md."""
import math, copy, json, sys
G=9.81; RHO0=1.225; KT=1.943844; DEG=math.pi/180; INF=math.inf
clamp=lambda x,a,b:max(a,min(b,x))
def jet(**k): return dict(cls='jet',**k)
AC={
'f16c':dict(cls='jet',empty=8570.,payload=255.,fuel=3175.,S=27.87,cla=3.6,cl0=.05,clmax=1.25,post=2.4,cd0=.0175,e=.8,AR=3.2,dgear=.012,dhook=.0005,wp=.032,wt=.024,side=.6,
 mil=76e3,ab=131e3,tm=.0775,tb=.19,flaps=[(0,INF)],fcl=.0125,fcm=.015,fcd=.0005,auto=True,gear_deg=20.,takeoff=0,retr=3.0,gmax=9.,gmin=-3.,amax=25*DEG,vne=800,
 roll=4.7,pitch=1.05,yaw=.4,ref=85.,stab=0.,trim=0.,mu=.02,scrub=.03,brake=5.,steer=.65,maxp=13*DEG,app=150.),
'f18c':dict(cls='jet',empty=10400.,payload=670.,fuel=4930.,S=37.16,cla=4.0,cl0=.05,clmax=1.40,post=2.4,cd0=.020,e=.8,AR=3.5,dgear=.012,dhook=.0005,wp=.035,wt=.025,side=.6,
 mil=98e3,ab=158e3,tm=.0826,tb=.1886,flaps=[(0,INF),(30.,250.),(45.,250.)],fcl=.01,fcm=.011,fcd=.0007,auto=True,gear_deg=0.,takeoff=1,retr=2.2,gmax=7.5,gmin=-3.,amax=24*DEG,vne=750,
 roll=3.8,pitch=.95,yaw=.4,ref=85.,stab=0.,trim=0.,mu=.02,scrub=.03,brake=5.,steer=.65,maxp=12*DEG,app=135.),
'c172s':dict(cls='prop',empty=767.,payload=138.,fuel=145.,S=16.2,cla=4.9,cl0=.30,clmax=1.55,post=3.,cd0=.029,e=.75,AR=7.32,dgear=0.,dhook=0.,wp=0.,wt=0.,side=.6,
 P=134e3,T0=1700.,eta=.62,bsfc=.27,flaps=[(0,INF),(10.,110.),(20.,85.),(30.,85.)],fcl=.02,fcm=.015,fcd=.001,auto=False,gear_deg=0.,takeoff=1,retr=None,gmax=3.8,gmin=-1.52,amax=0.,vne=163,
 roll=1.2,pitch=.95,yaw=.5,ref=50.,stab=3.,trim=100.,mu=.02,scrub=.03,brake=3.5,steer=.8,maxp=12*DEG,app=65.),
'da40ng':dict(cls='prop',empty=900.,payload=211.,fuel=89.,S=13.54,cla=5.0,cl0=.25,clmax=1.55,post=3.,cd0=.022,e=.8,AR=10.5,dgear=0.,dhook=0.,wp=0.,wt=0.,side=.6,
 P=125e3,T0=2100.,eta=.78,bsfc=.23,flaps=[(0,INF),(20.,108.),(42.,91.)],fcl=.0145,fcm=.011,fcd=.0007,auto=False,gear_deg=0.,takeoff=1,retr=None,gmax=3.8,gmin=-1.52,amax=0.,vne=178,
 roll=1.35,pitch=1.0,yaw=.5,ref=55.,stab=3.,trim=120.,mu=.02,scrub=.03,brake=3.5,steer=.8,maxp=11*DEG,app=70.)}
# vectors / quaternion (x,y,z,w)
def dot(a,b): return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]
def add(a,b): return (a[0]+b[0],a[1]+b[1],a[2]+b[2])
def mul(a,k): return (a[0]*k,a[1]*k,a[2]*k)
def ln(a): return math.sqrt(dot(a,a))
def cross(a,b): return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def qm(a,b):
    ax,ay,az,aw=a;bx,by,bz,bw=b
    return (aw*bx+ax*bw+ay*bz-az*by,aw*by-ax*bz+ay*bw+az*bx,aw*bz+ax*by-ay*bx+az*bw,aw*bw-ax*bx-ay*by-az*bz)
def qr(q,v):
    u=q[:3];t=mul(cross(u,v),2.);return add(add(v,mul(t,q[3])),cross(u,t))
def qa(ax,a): s=math.sin(a/2);return (ax[0]*s,ax[1]*s,ax[2]*s,math.cos(a/2))
def qn(q): n=math.sqrt(sum(c*c for c in q));return tuple(c/n for c in q)
def att(y,p,r): return qn(qm(qm(qa((0,1,0),y),qa((1,0,0),p)),qa((0,0,1),-r)))
# atmosphere
def rho(h):
    h=max(h,0.);return RHO0*(1-2.2558e-5*h)**4.2559 if h<11000 else .3639*math.exp(-(h-11000)/6341.6)
def sig(h): return rho(h)/RHO0
def snd(h): return math.sqrt(1.4*287.05*max(288.15-.0065*max(h,0.),216.65))
class S:
    def __init__(s,ac):
        s.ac=AC[ac];s.id=ac;s.v=(0,0,0);s.q=(0,0,0,1.);s.w=[0,0,0];s.alt=0.;s.speed=0.;s.elev=s.ail=s.rud=0.;s.thr=0.;s.fuel=s.ac['fuel']
        s.gear=1. if s.ac['retr'] is None else 0.;s.gcmd=s.gear;s.hook=0.;s.sel=0;s.tef=s.lef=0.;s.alpha=s.beta=0.;s.gl=1.;s.pitch=s.yaw=s.roll=0.;s.vs=0.;s.ground=False;s.slo=1e9;s.acc=(0,0,0)
    def m(s): return s.ac['empty']+s.ac['payload']+max(s.fuel,0.)
def flapc(s): a=s.ac;return s.tef*a['fcl'],s.tef*a['fcm']+s.lef/25*.2,s.tef*a['fcd']
def clift(a,al,fc,fm):
    b=a['cl0']+fc;pk=a['clmax']+fm;st=(pk-b)/a['cla'];npk=-.8*a['clmax'];ns=(npk-b)/a['cla']
    if al>st: return max(pk-(al-st)*a['post'],.6)
    if al<ns: return min(npk+(ns-al)*a['post'],-.6)
    return b+a['cla']*al
def stall_a(s): c,m,_=flapc(s);a=s.ac;return (a['clmax']+m-a['cl0']-c)/a['cla']
def vstall(s): _,m,_=flapc(s);return math.sqrt(2*s.m()*G/(rho(s.alt)*s.ac['S']*(s.ac['clmax']+m)))
def vrot(s):
    c,m,_=flapc(s);a=s.ac;w=2*s.m()*G/(RHO0*a['S']);return max(1.1*math.sqrt(w/(a['clmax']+m)),.95*math.sqrt(w/clift(a,a['maxp'],c,m)))
def wave(a,M):
    if M<.85: return 0.
    if M<1.1: return a['wp']*((M-.85)/.25)**2
    return a['wp']-(a['wp']-a['wt'])*min((M-1.1)/.5,1.)
def cd(s,cl,M):
    a=s.ac;g=a['dgear']*s.gear if a['retr'] else 0.
    return a['cd0']+g+a['dhook']*s.hook+flapc(s)[2]+cl*cl/(math.pi*a['e']*a['AR'])+wave(a,M)
def split(a,t): return (min(t/.9,1.),max((t-.9)/.1,0.)) if a['cls']=='jet' else (t,0.)
def thrust(s,v):
    if s.fuel<=0: return 0.
    a=s.ac;sg=sig(s.alt)
    if a['cls']=='jet': d,b=split(a,s.thr);return (d*a['mil']+b*(a['ab']-a['mil']))*sg**.7
    return s.thr*max((sg-.12)/.88,0.)*min(a['T0'],a['eta']*a['P']/max(v,1.))
def ff(s):
    a=s.ac;sg=sig(s.alt)
    if a['cls']=='jet': d,b=split(a,s.thr);return (a['tm']*d*a['mil']+a['tb']*b*(a['ab']-a['mil']))*sg**.7/3600
    return a['bsfc']*a['P']/1000*s.thr*max((sg-.12)/.88,0.)/3600
def snap(s,sel):
    a=s.ac;s.sel=sel;gd=a['gear_deg']*s.gear;s.tef=max(a['flaps'][sel][0],gd);s.lef=12. if a['auto'] and (sel>0 or gd>1) else 0.
def systems(s,inp,dt):
    a=s.ac;ez=lambda c,t,r:c+clamp(t-c,-r*dt,r*dt);p,r,y,t=inp
    s.elev=ez(s.elev,p,6.);s.ail=ez(s.ail,r,7.);s.rud=ez(s.rud,y,5.);s.thr=clamp(s.thr+t*.6*dt,0.,1.);s.fuel=max(s.fuel-ff(s)*dt,0.)
    if a['retr']: s.gear=ez(s.gear,s.gcmd,1/a['retr'])
    deg,vfe=a['flaps'][s.sel]
    if a['auto']:
        ad=max(math.degrees(0. if s.ground else s.alpha),0.);over=s.speed*KT>vfe;man=clamp((ad-2)*1.2,0.,8.) if s.speed<250/KT else 0.
        st=s.sel>0 and not over;gd=a['gear_deg']*s.gear;tef=max(deg if st else man,gd);lef=min(max((ad-3)*1.5,12. if st or gd>1 else 0.),25.)
    else: tef,lef=deg,0.
    s.tef=ez(s.tef,tef,15. if a['auto'] else 6.);s.lef=ez(s.lef,lef,20.)
def angles(s):
    f=qr(s.q,(0,0,-1));s.pitch=math.asin(clamp(f[1],-1,1));s.yaw=math.atan2(-f[0],-f[2]);r=qr(s.q,(1,0,0));u=qr(s.q,(0,1,0));s.roll=math.atan2(-r[1],u[1])
def trim_a(s):
    a=s.ac;full=a['flaps'][-1][0];k=clamp(s.tef/full,0,1) if full>0 else 0.;v=(a['trim']+(a['app']-a['trim'])*k)/KT
    return (2*s.m()*G/(RHO0*v*v*a['S'])-a['cl0']-flapc(s)[0])/a['cla']
def tcomp(s,vm,lpc,lift,al,ld,st):
    b=abs(s.roll);w=clamp((b-.09)/.35,0,1)*clamp((1.92-b)/.35,0,1)
    if w<=0: return 0.
    n=min(2.5,math.sqrt(max(1-(s.v[1]/vm)**2,0))/max(math.cos(b),.05));qp=dot(s.acc,ld)/vm;c=clamp(3*(n*G-lift)/(lpc*s.ac['cla']),-.5,.5)
    if c>0: c*=clamp((st-.035-al)/.05,0,1)
    return w*max(1-abs(s.elev)/.3,0.)*(qp+c)
RR=.14;DR=.09;LB=3.
def air(s,dt):
    a=s.ac;m=s.m();f=qr(s.q,(0,0,-1));u=qr(s.q,(0,1,0));r=qr(s.q,(1,0,0));vm=max(ln(s.v),.5);rh=rho(s.alt);sg=rh/RHO0;qs=.5*rh*vm*vm*a['S']
    vf,vu,vr=dot(s.v,f),dot(s.v,u),dot(s.v,r);al=math.atan2(-vu,vf);be=math.atan2(vr,max(vf,1.));fc,fm,_=flapc(s);lift=qs*clift(a,al,fc,fm)/m
    if a['cls']=='jet': lift=clamp(lift,a['gmin']*G,a['gmax']*G)
    cle=lift*m/qs;vh=mul(s.v,1/vm);ld=add(u,mul(vh,-dot(u,vh)));L=ln(ld);ld=u if L*L<1e-6 else mul(ld,1/L)
    drag=qs*cd(s,cle,vm/snd(s.alt))/m;push=thrust(s,vm)/m;side=qs*a['side']*math.sin(be)/m
    s.acc=add(add(add(add((0,-G,0),mul(f,push)),mul(ld,lift)),mul(vh,-drag)),mul(r,-side));s.gl=(dot(s.acc,u)+G*u[1])/G;s.v=add(s.v,mul(s.acc,dt));s.alpha=al;s.beta=be
    eff=clamp(vm/a['ref'],.12,1.5)*(.4+.6*sg);re=min(eff,1.);st=stall_a(s)
    if a['cls']=='jet':
        pt=s.elev*a['pitch']*eff;rt=s.ail*a['roll']*re+s.rud*.07*eff;yt=s.rud*a['yaw']*eff+be*2.2*eff;pt+=tcomp(s,vm,qs/m,lift,al,ld,st);am=a['amax'];gm=a['gmax']
        if pt>0 and al>am-.08: pt*=max((am-al)/.08,0.)
        if pt<0 and al<-.2: pt*=max((al+.3)/.1,0.)
        if pt>0 and s.gl>gm-.8: pt*=max((gm-s.gl)/.8,0.)
        if abs(al)>st: pt-=math.copysign(1,al)*(abs(al)-st)*3.5
        if eff<.6: pt-=al*(.6-eff)*2.5
    else:
        qp=dot(s.acc,ld)/vm;pt=qp+eff*(s.elev*a['pitch']-a['stab']*(al-trim_a(s)));rt=s.ail*a['roll']*re+s.rud*.1*eff
        if al>st: rt+=clamp(be*(al-st)*40,-1.5,1.5)
        yt=s.rud*a['yaw']*eff+be*2.2*eff-s.ail*.08*eff
    s.slo+=dt;pe=7.
    if s.slo<LB:
        x=s.slo/LB;k=x*x*(3-2*x);c=RR*1.3+a['pitch']*1.5*k;pt=clamp(pt,-c,c);pe=2.5+4.5*k
    s.w[0]+=(pt-s.w[0])*min(dt*pe,1);s.w[1]+=(yt-s.w[1])*min(dt*4,1);s.w[2]+=(rt-s.w[2])*min(dt*9,1)
    wb=(s.w[0],-s.w[1],-s.w[2]);n=ln(wb)
    if n*dt>1e-9: s.q=qn(qm(s.q,qa(mul(wb,1/n),n*dt)))
    angles(s);s.speed=ln(s.v);s.vs=s.v[1]
def setatt(s,y,p,r): s.q=att(y,p,r);s.yaw,s.pitch,s.roll=y,p,r
def gstep(s,dt,brake=False):
    a=s.ac;v=s.speed;m=s.m();qs=.5*rho(s.alt)*v*v*a['S'];fc,fm,_=flapc(s);cl=clift(a,s.pitch,fc,fm);lift=qs*cl/m;drag=qs*cd(s,cl,v/snd(s.alt))/m
    roll=a['mu']*max(G-lift,0.)+a['scrub']*v/(1+(v/10)**2);s.speed=max(v+(thrust(s,v)/m-drag-roll-(a['brake'] if brake else 0.))*dt,0.)
    st=clamp(s.rud+s.ail*.5,-1,1);s.yaw-=st*a['steer']*min(v/4,1.)/(1+v/22)*dt
    t=RR*s.elev if v>vrot(s)*.85 and s.elev>0 else (-DR if s.pitch>0 else 0.);s.w[0]+=(t-s.w[0])*min(dt*3,1);s.pitch+=s.w[0]*dt
    if s.pitch>=a['maxp']: s.pitch=a['maxp'];s.w[0]=min(s.w[0],0.)
    elif s.pitch<=0: s.pitch=0.;s.w[0]=max(s.w[0],0.)
    s.alpha=s.pitch;setatt(s,s.yaw,s.pitch,0.);s.v=(-math.sin(s.yaw)*s.speed*math.cos(s.pitch),0.,-math.cos(s.yaw)*s.speed*math.cos(s.pitch));return lift
def to_air(s): s.v=(-math.sin(s.yaw)*s.speed,0.,-math.cos(s.yaw)*s.speed);s.w=[s.w[0],0,0];s.ground=False;s.slo=0.
def level(ac,v,alt,thr=None,sel=0,gear=None):
    s=S(ac);s.alt=alt
    if gear is not None and s.ac['retr']: s.gear=s.gcmd=gear
    snap(s,sel);s.speed=v;need=2*s.m()*G/(rho(alt)*v*v*s.ac['S']);al=min((need-s.ac['cl0']-flapc(s)[0])/s.ac['cla'],stall_a(s)-.02);setatt(s,0.,al,0.);s.v=(0.,0.,-v);s.alpha=al
    s.thr=tfor(s,v,0.) if thr is None else thr;return s
def tfor(s,v,gam):
    m=s.m();qs=.5*rho(s.alt)*v*v*s.ac['S'];need=qs*cd(s,m*G*math.cos(gam)/qs,v/snd(s.alt))+m*G*math.sin(gam);dm=.9 if s.ac['cls']=='jet' else 1.;c=copy.copy(s);c.thr=dm;t=thrust(c,v)
    return dm if t<=0 else clamp(need/t*dm,0.,dm)

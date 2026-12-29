"""Derives performance figures of the old flight model: python3 flight_performance.py <output.json>
These are results of flight_port.py, not output of the Rust program and not measurements of an aircraft."""
import sys
import json,math,copy
from flight_port import *
R={}
def excess(s,v):  # level-flight specific excess power m/s
    m=s.m();qs=.5*rho(s.alt)*v*v*s.ac['S'];cl=m*G/qs
    if cl>s.ac['clmax']+flapc(s)[1]: return -99.
    return (thrust(s,v)-qs*cd(s,cl,v/snd(s.alt)))*v/(m*G)
def vmax(ac,alt,thr):
    s=S(ac);s.alt=alt;s.thr=thr;best=None;v=30.
    while v<900:
        if excess(s,v)>=0: best=v
        v+=.25
    return best
for ac in AC:
    a=AC[ac];o=R[ac]={}
    s=S(ac);o['mass_full_kg']=s.m();o['wing_loading_kg_m2']=round(s.m()/a['S'],1)
    o['stall_clean_kt']=round(vstall(s)*KT,1);o['stall_alpha_clean_deg']=round(math.degrees(stall_a(s)),1)
    s.lef=25. if a['auto'] else 0.;o['stall_max_LEF_kt']=round(vstall(s)*KT,1);o['stall_alpha_max_LEF_deg']=round(math.degrees(stall_a(s)),1);o['alpha_limiter_deg']=round(math.degrees(a['amax']),1)
    s=S(ac);s.gear=1.;snap(s,len(a['flaps'])-1);o['stall_landing_kt']=round(vstall(s)*KT,1)
    s=S(ac);s.gear=1.;snap(s,a['takeoff']);o['rotate_kt']=round(vrot(s)*KT,1)
    s=S(ac);o['max_L_over_D']=round(.5*math.sqrt(math.pi*a['e']*a['AR']/a['cd0']),1);o['best_glide_kt']=round(math.sqrt(2*s.m()*G/(RHO0*a['S'])/math.sqrt(a['cd0']*math.pi*a['e']*a['AR']))*KT,1)
    thr=[('mil',.9),('max',1.)] if a['cls']=='jet' else [('max',1.)]
    for n,t in thr:
        s=S(ac);s.thr=t;o[f'T_over_W_static_{n}']=round(thrust(s,0.)/(s.m()*G),3);o[f'fuel_flow_SL_{n}_kg_min']=round(ff(s)*60,3);o[f'full_fuel_endurance_SL_{n}_min']=round(s.fuel/ff(s)/60,1)
        for h in ([0,6096,10973,15240] if a['cls']=='jet' else [0,2438]):
            v=vmax(ac,h,t);o[f'vmax_{n}_{h}m']=None if v is None else {'tas_kt':round(v*KT,1),'mach':round(v/snd(h),3),'eas_kt':round(v*KT*math.sqrt(sig(h)),1)}
        s=S(ac);s.thr=t;b=max((excess(s,v/4),v/4) for v in range(80,2400));o[f'climb_SL_{n}']={'fpm':round(b[0]*196.85),'at_kt':round(b[1]*KT)}
        h=0;
        while h<40000:
            s=S(ac);s.alt=h;s.thr=t
            if max(excess(s,v) for v in range(20,900,3))<.508: break
            h+=100
        o[f'service_ceiling_{n}_ft']=round(h*3.28084)
    # sustained level turn at max power
    for h in ([0,4572] if a['cls']=='jet' else [0]):
        best=(0,0,0)
        for i in range(60,1600):
            v=i/3.;s=S(ac);s.alt=h;s.thr=1.;q=.5*rho(h)*v*v*a['S'];avail=thrust(s,v)/q-cd(s,0.,v/snd(h))
            if avail<=0: continue
            cl=min(math.sqrt(avail*math.pi*a['e']*a['AR']),a['clmax']+(.2 if a['auto'] else 0.));n=min(cl*q/(s.m()*G),a['gmax'])
            if n<=1: continue
            w=G*math.sqrt(n*n-1)/v
            if w>best[0]: best=(w,v,n)
        o[f'max_sustained_turn_{h}m']={'deg_s':round(math.degrees(best[0]),1),'at_kt':round(best[1]*KT),'g':round(best[2],2)}
    # takeoff sim
    def takeoff(dt=1/60.,thr=1.):
        s=S(ac);s.gear=s.gcmd=1.;s.thr=thr;s.ground=True;snap(s,a['takeoff']);t=x=0.;vr=vrot(s);r=None
        while t<120:
            p=1. if s.speed>=vr else 0.;systems(s,(p,0,0,0),dt);L=gstep(s,dt);x+=ln(s.v)*dt;t+=dt
            if L>1.02*G and s.elev>0: r={'ground_roll_m':round(x),'t_s':round(t,2),'liftoff_kt':round(s.speed*KT,1),'pitch_deg':round(math.degrees(s.pitch),1)};break
        return r
    o['takeoff_max_power']=takeoff()
    if a['cls']=='jet': o['takeoff_mil_power']=takeoff(thr=.9)
    # landing roll from approach speed, full brake, idle
    s=S(ac);s.gear=s.gcmd=1.;s.ground=True;snap(s,len(a['flaps'])-1);s.speed=a['app']/KT;x=t=0.
    while s.speed>.5: systems(s,(0,0,0,0),1/60);gstep(s,1/60,True);x+=s.speed/60;t+=1/60
    o['landing_roll_full_brake_m']=round(x);o['landing_roll_t_s']=round(t,1)
    # approach trim on 3 deg
    s=level(ac,a['app']/KT,300.,sel=len(a['flaps'])-1,gear=1.);o['approach_3deg']={'throttle':round(tfor(s,s.speed,-3*DEG),3),'alpha_deg':round(math.degrees(s.alpha),1)}
    # hands-off trim 60 s
    v0=(a['trim'] or 350.)/KT;s=level(ac,v0,1500.);h0=s.alt
    for i in range(3600): systems(s,(0,0,0,0),1/60);air(s,1/60);s.alt+=s.v[1]/60
    o['hands_off_60s_level']={'v0_kt':round(v0*KT),'dalt_m':round(s.alt-h0,1),'v_kt':round(s.speed*KT,1),'pitch_deg':round(math.degrees(s.pitch),2)}
    # 45-deg bank hands-off 20 s
    s=level(ac,v0,1500.);setatt(s,0.,s.pitch,45*DEG)
    for i in range(1200): systems(s,(0,0,0,0),1/60);air(s,1/60);s.alt+=s.v[1]/60
    o['bank45_hands_off_20s']={'dalt_m':round(s.alt-1500,1),'bank_deg':round(math.degrees(s.roll),1),'g':round(s.gl,2)}
    # full back stick stall from 1.2 Vs idle
    s=level(ac,1.2*vstall(level(ac,v0,1500.)),1500.,thr=0.);am=0.;vmin=999.
    for i in range(900):
        systems(s,(1,0,0,0),1/60);air(s,1/60);s.alt+=s.v[1]/60;am=max(am,s.alpha);vmin=min(vmin,s.speed)
    o['stall_full_aft_15s_idle']={'alpha_max_deg':round(math.degrees(am),1),'vmin_kt':round(vmin*KT,1),'dalt_m':round(s.alt-1500),'alpha_end_deg':round(math.degrees(s.alpha),1),'pitch_end_deg':round(math.degrees(s.pitch),1)}
    # roll step
    s=level(ac,(350 if a['cls']=='jet' else 100)/KT,1500.);t=0;t90=None;pk=0.
    for i in range(180):
        systems(s,(0,1,0,0),1/60);air(s,1/60);t+=1/60;pk=max(pk,s.w[2])
        if t90 is None and s.roll>=math.pi/2: t90=t
    o['roll_step']={'t_to_90_s':t90 and round(t90,2),'peak_deg_s':round(math.degrees(pk),1)}
    # timestep convergence: 20 s full-power pull/roll script
    def script(dt):
        s=level(ac,(400 if a['cls']=='jet' else 110)/KT,2000.,thr=1.);p=[0.,0.];n=round(20/dt)
        for i in range(n):
            t=i*dt;c=(.35 if 2<=t<8 else 0.,.5 if 1<=t<2 else (-.5 if 9<=t<10 else 0.),0,0);systems(s,c,dt);air(s,dt);p[0]+=s.v[0]*dt;p[1]+=s.v[2]*dt;s.alt+=s.v[1]*dt
        return p[0],s.alt,p[1],s.speed
    ref=script(1/1920);o['timestep_error_20s_m']={str(h):round(math.dist(script(1/h)[:3],ref[:3]),2) for h in (30,60,120,240)}
json.dump(R,open(sys.argv[1],'w'),indent=1,allow_nan=False)

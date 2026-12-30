"""Writes the 22 reference scenarios: python3 flight_scenarios.py <output.json>
Expected values come from flight_port.py (a re-implementation), NOT from the Rust program."""
import sys,json,math
from flight_port import *
P9=0.9
def run(d,eps=0.,dt=1/60.,observe=None):
    ac=d['aircraft'];a=AC[ac];i=d['init']
    if i['mode']=='ground':
        s=S(ac);s.gear=s.gcmd=1.;s.ground=True;snap(s,i.get('flaps',a['takeoff']));s.speed=i.get('kt',0.)/KT;s.thr=i.get('throttle',0.)
    else:
        s=level(ac,i['kt']/KT,i['alt_m'],thr=i.get('throttle'),sel=i.get('flaps',0),gear=i.get('gear',0.))
        if 'bank_deg' in i: setatt(s,0.,s.pitch,i['bank_deg']*DEG)
        if 'gamma_deg' in i:
            g=i['gamma_deg']*DEG;v=s.speed;s.v=(0.,v*math.sin(g),-v*math.cos(g));setatt(s,0.,s.alpha+g,0.);s.thr=tfor(s,v,g)
    if 'fuel_kg' in i: s.fuel=i['fuel_kg']
    s.speed+=eps
    if not s.ground: s.v=mul(s.v,1+eps/max(s.speed,1))
    alt0=s.alt;x=z=0.;t=0.;ev={};f0=s.fuel;am=0.;gm=0.;n=round(d['duration_s']/dt);cps=[]
    if observe: observe(0,s,x,z)
    for k in range(n):
        t=k*dt;c=[0.,0.,0.,0.];br=False
        for (t0,t1,p,r,y,th,b) in d['controls']:
            if t0<=t<t1: c=[p,r,y,th];br=b
        if d.get('rotate') and s.ground and s.speed>=vrot(s): c[0]=1.
        if d.get('rotate') and not s.ground:
            c[0]=clamp((d.get('hold_pitch_deg',8.)*DEG-s.pitch)*6,-1,1)
            if s.vs>2: s.gcmd=0. if a['retr'] else 1.
        systems(s,tuple(c),dt)
        if s.ground:
            L=gstep(s,dt,br);x+=s.v[0]*dt;z+=s.v[2]*dt
            if L>1.02*G and s.elev>0: to_air(s);ev['liftoff']={'t_s':round(t+dt,2),'kt':round(s.speed*KT,1),'roll_m':round(math.hypot(x,z),1)}
        else:
            air(s,dt);x+=s.v[0]*dt;z+=s.v[2]*dt;s.alt+=s.v[1]*dt
            if s.alt<=0 and d.get('land'):
                if observe: observe(k+1,s,x,z)
                ev['touchdown']={'t_s':round(t,2),'fpm':round(-s.vs*196.85),'kt':round(s.speed*KT,1)};break
        if observe: observe(k+1,s,x,z)
        am=max(am,s.alpha);gm=max(gm,s.gl if not s.ground else 1.)
        if (k+1)%round(d['duration_s']/dt/5)==0: cps.append({'t_s':round((k+1)*dt,2),'tas_kt':round(s.speed*KT,2),'alt_m':round(s.alt,2),'pitch_deg':round(math.degrees(s.pitch),3),'roll_deg':round(math.degrees(s.roll),3),'fuel_kg':round(s.fuel,3)})
        if d.get('stop') and s.speed<.05: ev['stop']={'t_s':round(t,2),'distance_m':round(math.hypot(x,z),1)};break
    return s,(x,s.alt,z),dict(checkpoints=cps,events=ev,max_alpha_deg=round(math.degrees(am),2),max_g=round(gm,3),fuel_used_kg=round(f0-s.fuel,3),end={'x_m':round(x,2),'z_m':round(z,2),'alt_m':round(s.alt,2),'tas_kt':round(s.speed*KT,2),'mach':round(s.speed/snd(s.alt),3),'yaw_deg':round(math.degrees(s.yaw),2)})
g=lambda **k:dict(mode='ground',**k);A=lambda **k:dict(mode='air',**k);H=lambda T,p=0.,r=0.,y=0.,th=0.,b=False,t0=0.:(t0,T,p,r,y,th,b)
D=[
('startup','ST-1','c172s',g(),20,[H(20,th=0.)],{}),
('acceleration','AC-1','f16c',g(throttle=1.),6,[H(6)],{}),
('acceleration','AC-2','f18c',A(kt=300,alt_m=3048,throttle=1.),20,[H(20)],{}),
('takeoff','TO-1','c172s',g(throttle=1.),45,[H(45)],dict(rotate=True,hold_pitch_deg=7.)),
('takeoff','TO-2','f18c',g(throttle=.9),30,[H(30)],dict(rotate=True,hold_pitch_deg=10.)),
('climb','CL-1','c172s',A(kt=80,alt_m=300,throttle=1.),60,[H(60)],dict()),
('climb','CL-2','f16c',A(kt=450,alt_m=1000,throttle=1.),20,[H(1.5,p=.35),H(20,t0=1.5)],{}),
('cruise','CR-1','da40ng',A(kt=120,alt_m=1829),120,[H(120)],{}),
('cruise','CR-2','f18c',A(kt=450,alt_m=9144),120,[H(120)],{}),
('sustained_turn','TU-1','f16c',A(kt=350,alt_m=4572,throttle=1.,bank_deg=60),30,[H(30)],{}),
('sustained_turn','TU-2','c172s',A(kt=95,alt_m=1000,throttle=1.,bank_deg=30),30,[H(30,p=.06)],{}),
('stall','SL-1','c172s',A(kt=65,alt_m=1500,throttle=0.),15,[H(10,p=1.),H(15,t0=10)],{}),
('stall','SL-2','f18c',A(kt=170,alt_m=3000,throttle=0.),15,[H(10,p=1.),H(15,t0=10)],{}),
('supersonic','SS-1','f16c',A(kt=550,alt_m=10973,throttle=1.),180,[H(180)],{}),
('fuel_burn','FB-1','f16c',A(kt=500,alt_m=6096,throttle=1.),120,[H(120)],{}),
('fuel_burn','FB-2','da40ng',A(kt=120,alt_m=1829,throttle=1.,fuel_kg=.5),90,[H(90)],{}),
('approach','AP-1','c172s',A(kt=65,alt_m=150,flaps=3,gear=1.,gamma_deg=-3),60,[H(60)],dict(land=True)),
('approach','AP-2','f18c',A(kt=135,alt_m=150,flaps=2,gear=1.,gamma_deg=-3),60,[H(60)],dict(land=True)),
('landing','LD-1','c172s',g(kt=50,flaps=3),20,[H(20,b=True)],dict(stop=True)),
('landing','LD-2','f18c',g(kt=125,flaps=2),30,[H(30,b=True)],dict(stop=True)),
('ground_handling','GH-1','c172s',g(kt=8,throttle=.12),20,[H(10,y=1.),H(20,t0=10,b=True)],{}),
('ground_handling','GH-2','f16c',g(kt=20,throttle=.1),20,[H(5,y=.5),H(20,t0=5)],{})]
SRC={'c172s':'Cessna 172S POH (sea level: 126 kt, 730 ft/min, 960 ft ground roll, 53/48 KCAS stall, 14,000 ft)','da40ng':'Diamond DA40 tech-specs page (154 kt TAS at 16,000 ft MCP, 651 ft/min, 397 m ground roll, 52 KIAS/58 KCAS landing stall, 16,400 ft)','f16c':'USAF fact sheet (27,000 lbf class thrust, 19,700 lb empty, 9 g); full flight-manual data not obtained','f18c':'US Navy fact file (figures not retrieved); NASA HARV aerodynamic reports are candidate sources'}
if __name__ == '__main__':
    out=[]
    for cat,i,ac,init,T,ctl,ex in D:
        d=dict(aircraft=ac,init=init,duration_s=T,controls=ctl,**ex);s,p,r=run(d);s2,p2,_=run(d,1e-9);div=math.dist(p,p2);dv=abs(s.speed-s2.speed)
        _,p3,_=run(d,dt=1/240.);dd=math.dist(p,p3)
        out.append(dict(id=i,category=cat,aircraft=ac,initial_state=dict(init,heading_deg=0,fuel='full unless fuel_kg given',atmosphere='model ISA, no wind'),controls=[dict(t0=c[0],t1=c[1],pitch=c[2],roll=c[3],yaw=c[4],throttle_rate=c[5],brake=c[6]) for c in ctl],controller=({'rotate':'full aft stick at rotate_speed(), then P-hold pitch gain 6/rad','hold_pitch_deg':ex.get('hold_pitch_deg')} if ex.get('rotate') else 'open loop'),duration_s=T,timestep_s='1/60',outputs=['t','ECEF position','local velocity','quaternion','body rates','alpha','beta','g','fuel','surfaces','events'],
         derived_reference=r,status='DERIVED from Python re-implementation; Rust capture NOT RUN',numerics={'growth_of_1e-9_mps_perturbation_m':float(f'{div:.3g}'),'speed_growth_mps':float(f'{dv:.3g}'),'difference_60Hz_vs_240Hz_m':round(dd,3)},
         comparison={'level_1_port_equivalence':'same timestep, same tick-by-tick inputs; compare every tick','position_m':0.01,'speed_mps':0.001,'attitude_deg':0.001,'fuel_kg':0.0001,'event_ticks':1,'level_2_physics':'compare against the physical source with the band in docs/specifications/VALIDATION.md, never against the old program'},
         physical_source=SRC[ac]))
    json.dump({'provenance':'flight_port.py at assessed commit 42b3ad2; flat local frame, so the v^2/R curvature term present in the Rust ECEF loop is absent','capture_from_original':'not executed: standing user instruction forbids cargo; see docs/specifications/VALIDATION.md','scenarios':out},open(sys.argv[1],'w'),indent=1,allow_nan=False)
    for o in out: print(o['id'],o['derived_reference']['events'],o['derived_reference']['end'],'a',o['derived_reference']['max_alpha_deg'],'g',o['derived_reference']['max_g'],'fuel',o['derived_reference']['fuel_used_kg'],o['numerics'])

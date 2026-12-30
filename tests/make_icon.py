# Draws app.ico: a monitor, one half bright, one half dimmed. Small sizes are drawn on whole pixels so they stay sharp next to the clock.
import sys, io, struct, numpy as np
from PIL import Image
def screen(n, ss=None):
    ss=ss or (16 if n<=64 else 6); N=n*ss; Y,X=np.mgrid[0:N,0:N]; X=(X+.5)/ss; Y=(Y+.5)/ss; out=np.zeros((N,N,4)); small=n<=48
    def put(c,m):
        nonlocal out
        m=np.asarray(m,float)[...,None]; c=np.broadcast_to(np.asarray(c,float),(N,N,3)); al=out[...,3:]; na=m+al*(1-m)
        out=np.concatenate([np.where(na>0,(c*m+out[...,:3]*al*(1-m))/np.maximum(na,1e-6),0),na],-1)
    def box(a,b,c,d,r):
        qx=np.abs(X-(a+c)/2)-(c-a)/2+r; qy=np.abs(Y-(b+d)/2)-(d-b)/2+r
        return np.hypot(np.maximum(qx,0),np.maximum(qy,0))+np.minimum(np.maximum(qx,qy),0)-r
    aa=lambda d:np.clip(.5-d*ss,0,1)
    R=lambda v:int(round(v*n)); mid=n/2
    if small:
        f=max(1,R(.075)); t=R(.06); b=R(.76); l=0; r=n; foot=max(1,R(.08))
        cx=(n%2==0) and 0 or .5
        nw=max(2,2*R(.09)); fw=max(6,2*R(.24)); base=min(n,b+max(1,R(.08))+foot)
        FR=(214,220,228)
        put((168,175,185),aa(box(mid-nw/2,b-.5,mid+nw/2,base,0))); put(FR,aa(box(mid-fw/2,base-foot,mid+fw/2,base,foot*.3)))
        put(FR,aa(box(l,t,r,b,max(1.2,n*.09)))); inn=aa(box(l+f,t+f,r-f,b-f,max(.4,n*.03)))
        put((22,20,22),inn)
        k=((Y-t)/(b-t))[...,None]; put(np.array([255,186,60])*(1-k)+np.array([255,104,14])*k,inn*(X<mid))
        if n>=32:
            s=aa(np.hypot(X-mid,Y-(t+b)/2)-n*.145); put((255,244,214),s*inn*(X<mid)); put((112,60,24),s*inn*(X>=mid))
    else:
        u=n/256; t,b=22*u,186*u; l,r=6*u,250*u; f=9*u
        # stand
        put((10,11,13),np.exp(-((X-mid)/(62*u))**4-((Y-240*u)/(5*u))**2)*.5)
        neck=box(mid-20*u,b-4*u,mid+20*u,228*u,2*u); g=((X-mid)/(20*u)); c=150+60*np.exp(-((g+.35)/.3)**2)-45*np.abs(g); c=c*np.clip(.45+(Y-b)/(34*u),.45,1)
        put(np.stack([c,c*1.01,c*1.04],-1),aa(neck))
        foot=box(mid-62*u,224*u,mid+62*u,236*u,5*u); c=196-60*np.clip((Y-226*u)/(9*u),0,1)+34*np.exp(-((X-mid+18*u)/(26*u))**2); put(np.stack([c,c*1.01,c*1.04],-1),aa(foot))
        put((255,150,60),aa(foot)*np.exp(-((X-(mid-30*u))/(34*u))**2)*.22)
        # frame: brushed metal with a lit top edge
        fr=box(l,t,r,b,13*u); rng=np.random.default_rng(5); ln=np.convolve(rng.normal(0,1,2048),np.ones(3)/3,'same')
        c=92-34*(Y-t)/(b-t)+ln[(Y/n*1600).astype(int)%2048]*3+30*np.exp(-((X-l-60*u)/(50*u))**2); put(np.stack([c,c*1.02,c*1.07],-1),aa(fr))
        put((232,238,246),aa(fr)*np.exp(-((fr+1.2*u)/(1.1*u))**2)*np.clip(1-(Y-t)/(70*u),.12,1)*.85)
        sc=box(l+f,t+f,r-f,b-f,5*u); put((6,6,8),aa(sc-1.6*u)); S=aa(sc)
        # the picture: warm evening sky with a sun, the right half dimmed
        y=((Y-t-f)/(b-t-2*f)); stops=[(0,(255,204,92)),(.5,(255,146,38)),(1,(214,62,16))]; pic=np.zeros((N,N,3))
        for i in range(3): pic[...,i]=np.interp(y,[s[0] for s in stops],[s[1][i] for s in stops])
        d=np.hypot(X-mid,Y-(t+b)/2)-40*u; gl=np.exp(-np.clip(d,0,1e9)/(26*u))[...,None]*.55; pic=pic*(1-gl)+np.array([255,232,170])*gl
        m=aa(d)[...,None]; pic=pic*(1-m)+np.array([255,248,226])*m
        dark=pic*np.array([.19,.16,.15])+np.array([8,8,11]); k=aa(mid-X)[...,None]; pic=pic*(1-k)+dark*k
        put(pic,S); put((255,238,200),S*np.exp(-((X-mid)/(1.0*u))**2)*.8)
        # glass: soft reflection that is only there in places, a little dust
        ref=np.exp(-(((X-mid)*.8+(Y-t))/(26*u)-3.4)**2)*np.clip((X-mid)/(60*u),0,1)*np.clip(1-(Y-t)/(150*u),0,1); put((255,255,255),S*ref*.13)
        for q in range(46):
            a,z=rng.uniform(l+f,r-f),rng.uniform(t+f,b-f); put((255,250,240),S*np.exp(-((X-a)**2+(Y-z)**2)/(rng.uniform(.35,.8)*u)**2)*rng.uniform(.08,.3)) if n>=128 else None
        put((255,150,50),aa(fr)*(1-aa(sc-1.6*u))*np.clip((mid-X)/(70*u),0,1)*.16)
        put((255,170,60),aa(np.hypot(X-mid,Y-(b-f/2))-1.7*u))
    al=out[...,3:]; p=(out[...,:3]*al).reshape(n,ss,n,ss,3).mean((1,3)); A=al.reshape(n,ss,n,ss,1).mean((1,3))
    return Image.fromarray(np.dstack([np.where(A>0,p/np.maximum(A,1e-6),0),A*255]).clip(0,255).round().astype('uint8'),'RGBA')
def ico(path,sizes=(16,20,24,32,40,48,64,128,256)):
    d=[]
    for n in sizes: b=io.BytesIO(); screen(n).save(b,'PNG'); d.append(b.getvalue())
    o=6+16*len(d); h=struct.pack('<HHH',0,1,len(d))
    for n,b in zip(sizes,d): h+=struct.pack('<BBBBHHII',n%256,n%256,0,0,1,32,len(b),o); o+=len(b)
    open(path,'wb').write(h+b''.join(d))
if __name__=='__main__': ico(sys.argv[1])

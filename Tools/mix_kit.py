"""Make the embedded stereo kit. Only needed when remixing the samples.
Run from the project root after fetch_kit.py. Requires numpy, scipy and ffmpeg."""
import subprocess, struct
import numpy as np
from scipy import signal
from fetch_kit import sources, variants, cache

SR = 44100
duration = [.54, 1.18, .46, 1.05, 2.4, 4.4, 3.0, 1.16, 1.23, 1.35, 2.15]
# RMS in the first 80 ms, leaving space for simultaneous strikes.
target = [.222,.155,.047,.046,.049,.066,.065,.157,.16,.166,.049]
pan = [0, -.07, -.32,-.32,.37,-.34,.45,-.36,.10,.42,.37]

def filt(x, f, kind='highpass'):
    return signal.sosfilt(signal.butter(2,f,kind,fs=SR,output='sos'), x, axis=0)
def eq(x,f,q,g):
    a = 10**(g/40)
    w = 2*np.pi*f/SR
    b = np.sin(w)/(2*q)
    c = -2*np.cos(w)
    return signal.lfilter([1+b*a,c,1-b*a],[1+b/a,c,1-b/a],x,axis=0)
def rms(x): return np.mean(x[:3528]**2)**.5
def mic(file,i):
    pcm = subprocess.check_output(['ffmpeg','-v','error','-i',cache/file,'-t',str(duration[i]+.06),'-ac','2','-ar','44100','-f','f32le','-'])
    x = np.frombuffer(pcm,'<f4').astype(float).reshape(-1,2)
    return x/rms(x)
def mix(i,layer,rr):
    mics = [mic(file,i) for file in sources(i,layer,rr)]
    l = min(map(len,mics))
    close = mics[0][:l] * np.sqrt([1-pan[i],1+pan[i]])
    room = mics[-1][:l]
    if i==0:
        # Scoop box resonance, tighten the low end and emphasize beater contact.
        x = filt(close+.18*filt(room,150),34)
        x = eq(eq(eq(x,65,.9,2),300,.58,-7),4100,.85,8)
        t = (np.arange(l)/SR)[:,None]
        x = x*np.exp(-np.maximum(t-.048,0)*13)
        click = filt(close,2300)
        x += .47*click/np.std(click[:440])*np.exp(-t*100)
    elif i==1:
        x = filt(close + .46*filt(mics[1][:l],1200) + .76*room,104)
        x = eq(eq(eq(x,185,1.2,3),550,.88,-4),5700,.82,4)
    elif 7<=i<=9:
        x = eq(eq(filt(close+.28*room,42),360,.78,-5),3800,.85,6)
    else:
        x = filt(close*.75+room*.75 if len(mics)>1 else room,420 if i in (2,3) else 290)
        x = eq(eq(x,3300,.78,-2.4),10100,.7,1.7)
    # Trim overhead delays, compress peaks and fade tails at the gate.
    start=max(0,np.argmax(np.max(np.abs(x),axis=1)>np.max(np.abs(x))*.035)-6)
    x=x[start:start+int(SR*duration[i])]
    t=np.arange(len(x))[:,None]/SR
    x *= np.minimum(1,np.maximum(0,(t[-1]-t)/(.38*duration[i])))**1.5
    x[:5] *= np.linspace(.08,1,5)[:,None]
    x=np.tanh(x/rms(x)*(.31 if i in (0,1,7,8,9) else .175))
    x=x*target[i]/rms(x)
    return x
with open('Resources/Forge.adk','wb') as out:
    out.write(b'ADK1')
    for i,layer,rr in variants():
        x=mix(i,layer,rr)
        peak=np.abs(x).max()
        assert peak<1 and np.all(np.isfinite(x)), (i,layer,rr,peak)
        out.write(struct.pack('<4I',i,layer,rr,len(x)))
        out.write(np.rint(x*32767).astype('<i2').tobytes())
        if rr==0: print(i,layer,len(x),round(peak,3),round(rms(x),3))

"""Original Room Four cue. The three-note call returns over the title. No sample library."""
import numpy as np
from scipy import signal


def score(sr, start, length):
    rng = np.random.default_rng(2041)
    stem = np.zeros((length, 2))
    tau = 2*np.pi
    def time(d):
        return np.arange(round(sr*d))/sr

    def put(at, x, gain, pan=0):
        a = round(sr*at)
        n = min(len(x),length-a)
        x = x[:n] * (gain/max(1e-5,np.max(abs(x))))
        stem[a:a+n] += x[:,None]*np.sqrt([1-pan,1+pan])

    def note(at, key, d, amp, pan, mode):
        f = 440*2**((key-69)/12)
        t = time(d)
        if mode == "felt":
            # Slight inharmonicity of piano wire, plus a soft felt impact.
            x = sum(np.sin(tau*f*h*t*np.sqrt(1+.00019*h*h)+h*.19)*np.exp(-t*(.86+.28*h))/h**1.35
                    for h in range(1,9))
            x += .058*rng.normal(size=len(t))*np.exp(-56*t)
            env = np.minimum(t/.005,1)*np.clip((d-t)/.38,0,1)
            put(at,x*env,amp,pan)
            return
        slow = mode=="bow"
        for side in (-1,1):
            x = np.zeros_like(t)
            for cents in [-7,0,6]:
                vib = rng.uniform(4.3,5.6)
                phase = tau*f*2**((cents+side*2)/1200)*t+.002*f/vib*np.sin(tau*vib*t+rng.uniform(0,tau))
                x += signal.sawtooth(phase+rng.uniform(0,tau),width=.91 if slow else .96)
            x += .08*rng.normal(size=t.shape)
            x = signal.sosfilt(signal.butter(2,[max(f*.64,36), min(5100,7*f+800)],fs=sr,btype='bandpass',output='sos'),x)
            if slow:
                env = np.sin(np.pi*t/d)**.82
            else:
                env = np.minimum(t/.021,1)*np.exp(-t*6.8)*np.minimum(1,(d-t)/.086)
            put(at,x*env,amp*.72,pan+side*.42)

    def drum(at, f, amp):
        t = time(.85)
        knock = rng.normal(size=t.shape)
        skin = signal.sosfilt(signal.butter(2,[140,1400],fs=sr,btype='bandpass',output='sos'),knock)
        x = sum(np.sin(tau*(f*h*t+.64*(1-np.exp(-44*t))))*np.exp(-(4.4+2*h)*t)/h
                for h in (1,1.59,2.14,2.92))
        x += (1.23*skin+.09*knock)*np.exp(-41*t)
        put(at,x*np.minimum(t/.004,1),amp,rng.uniform(-.19,.19))

    # D, E-flat, A. The last note is withheld until the channel goes quiet.
    for a,k,g in [(.14,74,.042),(2.63,75,.078),(3.6,57,.093),(6.4,62,.077),
                  (8.55,63,.069),(10.54,69,.045),(13.05,74,.061)]:
        note(a,k,3.65,g,-.22,"felt")
    for a,d,chord,amp in [(1.35,5.5,(38,45,53,64),.044),(5.8,4.8,(34,41,50,57),.042),
                          (9.1,5,(31,43,51,58,69),.061),(13.2,3.5,(33,45,52,58,64),.061)]:
        for i,k in enumerate(chord):
            note(a,k,d,amp/(1+.22*i),.26*(-1)**i,"bow")
    # The short string attacks follow the picture cut points, tightening to sixteenths.
    for name,next_name,bass,high,n in [
        ("blood","basement",38,62,4), ("basement","listen",34,62,8),
        ("listen","run",33,61,4), ("run","pursuit",38,65,4),
        ("pursuit","stand",36,63,4), ("stand","rush",34,62,6),
        ("rush","intercept",31,58,5), ("intercept","aim",33,61,6),
        ("aim","blast",33,73,4)]:
        a = start[name]
        dur = start[next_name]-a
        gain = .036 if name=="listen" else (.061 if a<16 else .126)
        for i in range(n):
            at = a+dur*i/n
            note(at,bass+(12 if i%3==2 else 0),.42,gain*(.76 if i%2 else 1),-.12,"short")
            note(at,high+(0,7,12,7)[i%4],.31,gain*.43,.19,"short")
            if a>16 and (i%3==0 or name=="aim"):
                drum(at,62 if not i else 94,.24 if not i else .15)
        if a>16:
            note(a,bass+12,dur+.2,.096,-.18,"bow")
            note(a,high+7,dur+.2,.054,.21,"bow")
    # Hold the last chord under the blast. Leave the doorway and final line dry.
    for k in (26,38,45,50,53,57,65):
        note(start["blast"]-.1,k,1,.07,.09,"bow")
    drum(start["blast"],51,.34)
    a = start['title']
    for k in (26,38,45,50,53,64,69):
        note(a,k,4.25,.076 if k<53 else .039,.04,"bow")
    for i,k in enumerate([74,75,69]):
        note(a+.09+i*.63,k,3.15,.115,.21,"felt")
    # Stereo room return, followed by the deliberate hard drop at the edit.
    t = time(1.6)
    for ch in range(2):
        ir = rng.normal(size=len(t))*np.exp(-t*4.8)*np.clip((t-.022)*29,0,1)
        ir /= np.linalg.norm(ir)
        stem[:,ch] += signal.fftconvolve(stem[:,ch],ir)[:length]*.34
    t = time(length/sr)
    a = start["silence"]
    env = np.interp(t,[0,2,3.5,8,12,13.7,14.3,15.8,16.6,22.6,a-.06,a,start['title']-.01,start['title'],32.43,33.28],
                      [.76,.84,1.04,.85,.94,1.11,.62,.61,1.12,1.2,1,0,0,1,.83,0])
    return (np.tanh(stem*1.42)*env[:,None]).astype(np.float32)


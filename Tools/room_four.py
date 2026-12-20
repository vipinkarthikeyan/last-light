"""30 fps Room Four edit. Reuses the original UE rushes plus new takes at 4000."""
import math
import subprocess as sp
from pathlib import Path
import sys
import wave

import cv2
import numpy as np
from PIL import Image, ImageDraw
from scipy import signal
from make_trailer import FFMPEG, RATE, FRAMES, ROOT, sound, font, add

WORK = ROOT / "Saved/Trailer"
DEST = ROOT / "Docs/Trailer"
OUT = DEST / "LastLight_RoomFour.mp4"
FPS, W, H = 30, 1920, 804
# In point, frames, crop centre (normalized), magnification, exposure in stops.
CUT = [
    ("black", 0, 14, .5, .5, 1, 0),
    ("receiver", 4004, 94, .5, .52, 1, -.43),
    ("court", 242, 84, .5, .42, 1.03, -.58),
    ("classroom", 4110, 99, .5, .49, 1, -.45),
    ("blood", 4220, 69, .5, .54, 1, -.19),
    ("basement", 4394, 66, .45, .62, 1.22, -.39),
    ("listen", 4297, 72, .5, .5, 1, -.45),
    ("run", 1117, 30, .52, .54, 1.07, -.18),
    ("pursuit", 1082, 31, .465, .61, 1.42, -.15),
    ("stand", 699, 43, .53, .565, 1.08, -.43),
    ("rush", 1307, 29, .51, .68, 1.48, -.54),
    ("intercept", 1655, 36, .53, .625, 1.34, .09),
    ("aim", 1522, 13, .5, .55, 1.45, -.24),
    ("blast", 1535, 29, .51, .57, 1.37, -.44),
    ("silence", 0, 33, .5, .5, 1, 0),
    ("door", 4464, 100, .5, .484, 1.03, -.78),
    ("sting", 605, 8, .47, .39, 1.55, -1.26),
    ("dark", 0, 13, .5, .5, 1, 0),
    ("title", 0, 136, .5, .5, 1, 0),
]
START = {}
frames = 0
for name, _, count, *_ in CUT:
    START[name] = frames / FPS
    frames += count
DURATION = frames / FPS
LINES = [
    (.42, "hello", "Hello? Can anybody hear me?"),
    (5.09, "jo", "This is Jo. We're in the school. Room four."),
    (9.09, "eli", "Eli, keep pressure on it. Don't let go."),
    (14.29, "dogs", "Wait. I can hear dogs."),
    (START["door"] + .91, "please", "Please tell me that's you."),
]


def timecode(t):
    n = round(t * 1000)
    return f"00:{n//60000:02d}:{n//1000%60:02d},{n%1000:03d}"


def soundtrack():
    mix = np.zeros((round(DURATION * RATE), 2), np.float32)
    rng = np.random.default_rng(41)

    def fx(t, src, at, length, gain, pitch=1., pan=0., fade=.02, reverse=False):
        x = sound(src, at, length, pitch, reverse).copy()
        assert len(x) and np.max(abs(x)) > 1e-6, src
        x *= gain / np.max(abs(x))
        ramp = min(int(RATE * fade), len(x)//2)
        x[:ramp] *= np.linspace(0,1,ramp)[:,None]
        x[-ramp:] *= np.linspace(1,0,ramp)[:,None]
        add(mix, t, x, 1, pan)

    # Space persists across the cuts. Everything falls away after the blast.
    fx(0, "rain", 1, 14.3, .092, fade=.38)
    fx(2.75, "trees", 42, 4.7, .064, fade=.7)
    fx(3.08, "rumble", 2.7, 6.9, .21, .88, -.23, .68)
    fx(7.12, "metal", 40.02, 1.83, .14, .89, -.42)
    fx(8.36, "pant", .38, 2.1, .115, .92, .27)
    fx(11.49, "gurgle", .04, 1.6, .123, .74, -.44)
    fx(12.04, "moan", .47, 2, .165, .73, .35)
    fx(13.69, "bark", .23, .55, .25, 1, -.28)
    fx(14.07, "dogmove", .4, .7, .085, 1, -.34)
    fx(15.95, "growl", .28, 1.53, .26, 1.19, -.28)
    fx(16.31, "lake", 7, 2.65, .24, fade=.26)
    fx(16.72, "bark", 3.43, .62, .36, 1.02, .19)
    fx(17.55, "attack", .06, 1.45, .32, .86)
    fx(18.74, "growl", 1.7, 1.26, .25, 1.1, .31)
    fx(19.62, "bark", 1.56, .59, .37, .9, -.42)
    fx(START["rush"], "yell", .12, 1.45, .29, .94)
    fx(START["intercept"], "bark", 4.83, .54, .35, .94, -.3)
    fx(START["intercept"]+.63, "smack", 0, .55, .53)
    fx(START["intercept"]+.63, "flesh", 0, .41, .31, .91)
    fx(START["aim"]+.32, "@Pistol", 0, .64, .53)
    fx(START["aim"]+.31, "crack", .15, .32, .32, 1.24)
    blast = START["blast"]
    fx(blast-.03, "blasts", 5.35, 1, .72, .73)
    fx(blast-.02, "boom2", .1, .99, .69)
    fx(blast, "debris", .25, .92, .41, 1.08, -.15)
    # Score a pulse in D. Tighten the intervals as the dogs run.
    end = START["silence"]
    t = np.arange(round(end * RATE)) / RATE
    pad = sum(np.sin(2*np.pi*f*t+.23*np.sin(.92*t)) * a for f,a in
              [(36.71,.046),(73.42,.021),(73.81,.013),(110,.017),(146.83,.007)])
    pad *= np.interp(t,[0,2,6,13.6,14.2,16.2,20,end-.03,end],[0,.05,.48,1,.15,.1,1.25,1.6,0])
    add(mix,0,np.column_stack((pad,pad)),1)
    for start in [3.6,6.4,8.88,11.99,12.49,12.99,13.49,16.6,17.6,18.63,19.36,20.06,
                  20.57,21.02,21.43,21.81,22.14,22.45,22.71]:
        u = np.arange(round(.46*RATE))/RATE
        drum = np.sin(2*np.pi*(48*u+1.45*(1-np.exp(-46*u))))*np.exp(-9*u)
        drum += .05*rng.standard_normal(len(u))*np.exp(-60*u)
        drum[:120] *= np.linspace(0,1,120)
        add(mix,start,drum[:,None],.13 if start<16 else .28)
    fx(11.54, "lfe", .1, 2.35, .21, fade=.31)
    fx(16.18, "braam1", 0, 3.6, .32, fade=.16)
    fx(18.58, "boom3", 0, 3.5, .4)
    fx(20.05, "screechtone", .2, 2.7, .24, fade=.35, reverse=True)
    fx(21.22, "braam2", .2, 1.74, .27)
    # Leave the silhouette unscored. One last request and a cut on the breath.
    door = START["door"]
    fx(end+.43, "metal", 40.04, .95, .23, .86, -.19)
    fx(door-.26, "storm", 1, 3.6, .043, fade=.31)
    fx(door+.27, "pant", .24, .67, .072, .81, .1)
    fx(START["sting"]-.06, "exhale", .01, .39, .35, .84)
    fx(START["sting"], "smack", .012, .33, .43, .68)
    title = START["title"]
    fx(title-.06, "boom1", .19, 4.27, .64, .89, fade=.05)
    fx(title, "braam2", .1, 3.45, .26, .84, fade=.16)
    fx(title+.36, "burn", 2, 3.96, .13, fade=.48)
    from room_score import score
    music = score(RATE, START, len(mix))
    with wave.open(str(DEST/"RoomFour_Score.wav"),"wb") as wf:
        wf.setparams((2,2,RATE,0,"NONE",""))
        wf.writeframes(np.int16(music * (29000 / np.max(abs(music)))).tobytes())
    # Let the ostinato lead the chase, then clear space for the pistol report.
    sec = np.arange(len(mix))/RATE
    mix *= np.interp(sec,[0,11.5,12,13.6,14.2,15.9,16.6,22.12,22.42,33.3],
                    [1,1,.67,.75,1,1,.61,.61,1,1])[:,None]
    mix += music * np.interp(sec,[0,12,14,16,16.6,22.2,22.6,33.3],
                             [.68,.94,.77,.73,1.22,1.22,.79,.8])[:,None]
    subs = []
    for when, name, words in LINES:
        with wave.open(str(WORK / "Radio" / (name+".wav"))) as wav:
            x = np.frombuffer(wav.readframes(wav.getnframes()),np.int16).astype(float)/32768
            x = signal.resample_poly(x,RATE,wav.getframerate())
        # Band-limited portable radio with a little local room reflection.
        y = signal.sosfilt(signal.butter(3,[235,4640],fs=RATE,btype="bandpass",output="sos"),x)
        y = np.tanh(y * .136 / np.std(y)) * .83
        d = len(y)/RATE
        fx(when-.14,"static",3.4,d+.24,.033)
        fx(when-.085,"static",1.7,.105,.12)
        fx(when+d-.03,"static",4,.137,.084)
        add(mix,when,y[:,None],1)
        add(mix,when+.049,y[:,None],.092,-.47)
        add(mix,when+.081,y[:,None],.059,.58)
        subs.append(f"{len(subs)+1}\n{timecode(when)} --> {timecode(when+d)}\n{words}\n")
    (DEST/"LastLight_RoomFour.srt").write_text("\n".join(subs))
    mix[-int(.58*RATE):] *= np.linspace(1,0,int(.58*RATE))[:,None]
    # Leave headroom for AAC reconstruction and loudspeaker playback.
    mix = .775*np.tanh(mix*1.62)
    with wave.open(str(WORK/"room_four.wav"),"wb") as wf:
        wf.setparams((2,2,RATE,0,"NONE",""))
        wf.writeframes(np.int16(mix*32767).tobytes())
    print(START, DURATION, np.max(abs(mix)))


def lettering(words, size, spacing, face="Cinzel[wght].ttf"):
    face = font(face, size)
    widths = [face.getlength(c) for c in words]
    width = round(sum(widths) + (len(words)-1)*spacing)
    mask = Image.new("L",(width+20, size*2))
    d = ImageDraw.Draw(mask)
    x = 10.
    for c,advance in zip(words,widths):
        d.text((x,size),c,font=face,fill=255,anchor="lm")
        x += advance+spacing
    return np.asarray(mask.crop(mask.getbbox()))


def graphic(mask, y):
    layer = np.zeros((H,W),np.uint8)
    h,w = mask.shape
    x = (W-w)//2
    layer[y:y+h,x:x+w] = mask
    return layer


def ease(t):
    u = np.clip(t,0,1)
    return u*u*(3-2*u)


def title_frames(count):
    # Let a narrow strip of warm light catch the edges of worn silver letters.
    rng = np.random.default_rng(226)
    mask = graphic(lettering("LAST LIGHT",164,21),295)
    sub = graphic(lettering("KILLIAN COURT",34,17),492)
    ink = mask.astype(np.float32)/255
    bevel = cv2.Sobel(ink,cv2.CV_32F,0,1)*10 - cv2.Sobel(ink,cv2.CV_32F,1,0)*6
    dust = rng.normal(0,12,mask.shape).astype(np.float32)
    grain = cv2.resize(rng.normal(0,1,(39,96)).astype(np.float32),(W,H),interpolation=cv2.INTER_CUBIC)
    x = np.linspace(-1,1,W,dtype=np.float32)[None,:]
    y = np.linspace(-1,1,H,dtype=np.float32)[:,None]
    metal = (186+grain*15+dust+bevel-y*163)*ink
    metal += cv2.GaussianBlur(mask,(0,0),9)*.09
    bg = (1+.14*grain)*np.exp(-4*x*x-5*y*y)
    particles = rng.uniform([0,80,.2,.4],[W,H,1.8,1.7],(140,4))
    for j in range(count):
        t = j/FPS
        base = (metal+sub*(.73*ease((t-.4)/.95)))*ease((t+.07)/.34)
        flare = np.exp(-9*(x+.87-.42*t)**2)*np.exp(-12*y*y)
        layer = cv2.merge([base*.88+bg*13+flare*ink*15,
                           base*.965+bg*10+flare*ink*39,
                           base+bg*7+flare*ink*61])
        for i,(px,py,s,v) in enumerate(particles):
            p = (int(px+t*(12*v+7*math.sin(t+i))),int(py-t*v*38))
            f = (1+math.sin(t*3+i))*.33
            cv2.circle(layer,p,int(s),(25*f,107*f,230*f),-1)
        layer *= ease((count-1-j)/22)
        yield np.clip(layer,0,255).astype(np.uint8)


def picture():
    import concurrent.futures as futures
    cv2.setNumThreads(2)
    # Subtle split tone with a soft highlight roll-off. Protect detail in the classroom shadows.
    x = np.linspace(-1,1,W,dtype=np.float32)[None,:]
    y = np.linspace(-1,1,H,dtype=np.float32)[:,None]
    falloff = (1-.26*np.clip(.68*x*x+.73*y*y-.19,0,1))[...,None]
    location = lettering("CAMBRIDGE, MA    /    DAY 41",34,6,"BebasNeue-Regular.ttf")
    grain = np.random.default_rng(26).normal(0,1.75,(H+96,W+96,1)).astype(np.float32)
    noise = np.random.default_rng(19).integers(0,95,(frames,2))
    studio = {"receiver","classroom","blood","door","basement"}
    def shot(params):
        row,j = params
        name, first, count, u, v, zoom, ev = row
        if not first:
            return np.zeros((H,W,3),np.uint8)
        path = FRAMES / f"f_{first+j:05d}.png"
        a = cv2.imread(str(path),cv2.IMREAD_COLOR)
        if a is None:
            raise FileNotFoundError(path)
        h,w = a.shape[:2]
        f = j / count
        if name == "door":
            zoom += .35*f*f
            v += .01*f
        if name == "rush":
            u += .115*(1-f)
        if name == "intercept":
            u = .42+.12*f
        if name == "sting":
            zoom += .3*f
        cw = round(w/zoom)
        ch = round(cw*H/W)
        left = min(w-cw,max(0,round(u*w-cw/2)))
        top = min(h-ch,max(0,round(v*h-ch/2)))
        a = cv2.resize(a[top:top+ch,left:left+cw],(W,H),interpolation=cv2.INTER_AREA if cw>W else cv2.INTER_CUBIC)
        z = np.arange(256,dtype=np.float32)/255
        z = (z*2**(ev*.48)).clip(0,1)
        cool = (1-z)**2
        tone = z*.84+.16*z*z*(3-2*z)
        scale = 246 if name in studio else 248
        lut = np.stack([tone*scale+cool*12,tone*scale+cool*7,tone*scale+cool*3],axis=1)
        a = cv2.LUT(a,np.clip(lut,0,255).astype(np.uint8).reshape(256,1,3))
        sat = .76 if name in studio else .69
        if name == "blast": sat=.93
        if name == "sting": sat=.37
        a = cv2.addWeighted(a,sat,cv2.cvtColor(cv2.cvtColor(a,cv2.COLOR_BGR2GRAY),cv2.COLOR_GRAY2BGR),1-sat,0)
        dy,dx = noise[j]
        a = a*falloff+grain[dy:dy+H,dx:dx+W]
        if name == "receiver":
            a *= ease((j+1)/10)
        if name == "door":
            a *= ease((j+3)/18)
        if name == "court":
            alpha = ease(min(j,count-1-j)/11)
            hh,ww = location.shape
            region = a[H-96:H-96+hh,104:104+ww]
            m = location[...,None]*(alpha/255)
            region *= 1-.92*cv2.GaussianBlur(location,(0,0),4)[...,None]*(alpha/255)
            region[:] = region*(1-m)+m*np.array([213,228,240],np.float32)
        return np.clip(a,0,255).astype(np.uint8)
    pending = OUT.with_suffix(".part.mp4")
    proc = sp.Popen([FFMPEG,"-loglevel","error","-y","-f","rawvideo","-pix_fmt","bgr24",
                     "-s",f"{W}x{H}","-r",str(FPS),"-i","-","-i",str(WORK/"room_four.wav"),
                     "-i",str(OUT.with_suffix(".srt")),"-map","0:v","-map","1:a","-map","2:s",
                     "-c:v","libx264","-preset","fast","-crf","15","-pix_fmt","yuv420p",
                     "-vf","scale=out_color_matrix=bt709","-colorspace","bt709","-color_primaries","bt709","-color_trc","bt709",
                     "-c:s","mov_text","-metadata:s:s:0","language=eng","-disposition:s:0","0",
                     "-metadata","title=Last Light | Room Four","-c:a","aac","-b:a","320k",
                     "-movflags","+faststart",str(pending)],stdin=sp.PIPE)
    try:
        with futures.ThreadPoolExecutor(max_workers=4) as pool:
            for row in CUT:
                print(row[0],flush=True)
                if row[0]=="title":
                    for a in title_frames(row[2]):
                        proc.stdin.write(a.tobytes())
                    continue
                for start in range(0,row[2],12):
                    for a in pool.map(shot,[(row,j) for j in range(start,min(row[2],start+12))]):
                        proc.stdin.write(a.tobytes())
    finally:
        proc.stdin.close()
        if proc.wait(): raise RuntimeError("Video encode failed")
    pending.replace(OUT)


if __name__ == "__main__":
    DEST.mkdir(parents=True,exist_ok=True)
    soundtrack()
    if "--audio" not in sys.argv:
        picture()


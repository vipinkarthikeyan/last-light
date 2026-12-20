"""Synthesize environment beds and one-shots locally, then import in the UE commandlet."""
from pathlib import Path
folder = Path(__file__).resolve().parents[1] / "SourceAssets" / "Audio"
clips = {"Downpour":10, "Waves":12, "Thunder":6, "Pressure":12, "Wind":14, "Rotor":8}
try:
    import unreal as u
except ImportError:
    import numpy as np
    from scipy.signal import butter, sosfilt
    from scipy.io import wavfile
    rng = np.random.default_rng(271)
    rate = 32000
    for name, length in clips.items():
        t = np.arange(rate*length)/rate
        def band(lo,hi):
            n = sosfilt(butter(3,[lo,hi],fs=rate,btype='bandpass',output='sos'),rng.normal(size=len(t)))
            return n/n.std()
        def osc(hz):
            return np.sin(2*np.pi*hz*t)
        if name=="Thunder":
            x = (band(32,127) + .35*band(117,360)*np.exp(-1.8*t))*(.8+.32*band(.8,7))*np.exp(-.57*t)
            x += 1.6*band(100,2100)*np.exp(-15*t)
        elif name=="Downpour":
            x = .39*band(340,900)+band(2400,10000)*(.74+.1*band(.2,.42))
            for j in rng.uniform(0,length-.2,900):
                i=int(j*rate)
                x[i:i+1100] += rng.uniform(1,5)*np.exp(-125*t[:1100])*np.sin(t[:1100]*rng.uniform(5200,24600))
        elif name=="Waves":
            x = (.6*band(100,600)+.32*band(890,3200))*(.7+.26*osc(.5)+.14*osc(1.25)+.13*band(.7,8))
        elif name=="Pressure":
            x = (.7*osc(55)+.4*osc(82.5)+.2*osc(110.25)+.2*osc(116.5))*(.39+.08*osc(.25))
            x += (osc(41.25)+.44*band(36,87))*np.exp(-12*(t%.75))
        elif name=="Rotor":
            x = (band(40,140)+.29*band(200,780))*(.62+.41*osc(14))+.24*osc(137)
        else:
            x = (band(53,211)+.29*band(310,635)+.1*band(700,2800))*(.68+.21*band(.21,.56))
        x *= np.minimum(1,t*80)*np.minimum(1,(length-t)*26)
        wavfile.write(folder/(name+'.wav'),rate,np.int16(29100*x/np.max(np.abs(x))))
else:
    for name in clips:
        task=u.AssetImportTask()
        task.filename=str(folder/(name+'.wav'))
        task.destination_path='/Game/Audio/Court'
        task.automated=task.replace_existing=task.save=True
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        sound=u.load_asset('/Game/Audio/Court/'+name)
        sound.set_editor_property('looping',name!='Thunder')
        u.EditorAssetLibrary.save_loaded_asset(sound,False)
    u.log('Basin audio saved')

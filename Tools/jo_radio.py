"""Perform Jo's half of the radio exchange locally with a stock Kokoro voice."""
import sys
import wave
from pathlib import Path

saved = Path(__file__).resolve().parents[1] / "Saved"
sys.path.insert(0, str(saved / "VoiceTools"))
import numpy as np
from kokoro_onnx import Kokoro

voice = Kokoro(str(saved / "kokoro-v1.0.onnx"), str(saved / "voices-v1.0.bin"))
lines = [
    ("hello", "Hello? Can anybody hear me?", .97),
    ("jo", "This is Jo. We're in the school. Room four.", 1.03),
    ("eli", "Ee-lie! keep pressure on it. Don't let go.", 1.14),
    ("dogs", "Wait. I can hear dogs.", .93),
    ("outside", "There's someone outside.", .94),
    ("please", "Please tell me that's you.", .89),
]
out = saved / "Trailer" / "Radio"
out.mkdir(exist_ok=True, parents=True)
for name, text, speed in lines:
    x, rate = voice.create(text, voice="af_nicole", speed=speed, lang="en-us")
    with wave.open(str(out / (name + ".wav")), "wb") as f:
        f.setparams((1, 2, rate, 0, "NONE", ""))
        f.writeframes(np.int16(x * 30000 / np.max(np.abs(x))).tobytes())
    print(name, len(x) / rate)

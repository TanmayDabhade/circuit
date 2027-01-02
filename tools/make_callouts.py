"""Regenerate original game speech using FFmpeg with the Flite filter."""
from pathlib import Path
import subprocess

OUT = Path(__file__).resolve().parents[1] / "assets" / "audio"
LINES = {
    "pull_up": "Pull up! Pull up!",
    "lock": "Radar lock!",
    "tone": "Got tone.",
    "drop": "Bombs away.",
    "taxi": "Taxi to the holding position.",
    "hold": "Hold position.",
    "takeoff": "Cleared for takeoff.",
    "land": "Cleared to land.",
    "traffic": "Runway occupied. Be ready to go around.",
    "stand": "Taxi to the stand.",
}

if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    for name, line in LINES.items():
        tower = name not in {"pull_up", "lock", "tone", "drop"}
        voice = "rms" if tower else "slt"
        filters = "highpass=f=340,lowpass=f=3100" if tower else "highpass=f=150"
        subprocess.run([
            "ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi",
            "-i", f"flite=text='{line}':voice={voice}", "-af",
            f"{filters},silenceremove=start_periods=1:start_threshold=-46dB,"
            "loudnorm=I=-17:TP=-2:LRA=7", "-ar", "16000", "-ac", "1",
            "-f", "s16le", str(OUT / f"{name}.pcm"),
        ], check=True)

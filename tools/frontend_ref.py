"""YAMNet の前処理（TF 版 features.py と同じ計算）を numpy で再現したもの。
C++ 実装の答え合わせ用。"""
import numpy as np

SR = 16000
WIN = 400
HOP = 160
NFFT = 512
NMEL = 64
FMIN = 125.0
FMAX = 7500.0
LOG_OFFSET = 0.001
PATCH = 96


def hz_to_mel(f):
    return 1127.0 * np.log(1.0 + f / 700.0)


def mel_matrix():
    nbins = NFFT // 2 + 1
    linear = np.linspace(0.0, SR / 2.0, nbins)[1:]
    spec_mel = hz_to_mel(linear)[:, None]
    edges = np.linspace(hz_to_mel(FMIN), hz_to_mel(FMAX), NMEL + 2)
    lower, center, upper = edges[:-2], edges[1:-1], edges[2:]
    lo = (spec_mel - lower) / (center - lower)
    up = (upper - spec_mel) / (upper - center)
    w = np.maximum(0.0, np.minimum(lo, up))
    return np.vstack([np.zeros((1, NMEL)), w])  # DC 行は 0


def log_mel(wave):
    window = 0.5 - 0.5 * np.cos(2 * np.pi * np.arange(WIN) / WIN)  # periodic hann
    n = 1 + (len(wave) - WIN) // HOP
    frames = np.stack([wave[i * HOP:i * HOP + WIN] * window for i in range(n)])
    mag = np.abs(np.fft.rfft(frames, NFFT))
    return np.log(mag @ mel_matrix() + LOG_OFFSET)

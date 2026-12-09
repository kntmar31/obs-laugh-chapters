// 16kHz への変換と YAMNet 用 log-mel 特徴量（OBS に依存しない）
#pragma once

#include <array>
#include <complex>
#include <cstddef>
#include <vector>

namespace laugh {

constexpr int kModelRate = 16000;
constexpr int kWin = 400;     // 25ms
constexpr int kHop = 160;     // 10ms
constexpr int kFft = 512;
constexpr int kMel = 64;
constexpr int kPatch = 96;    // 0.96 秒
constexpr int kPatchHop = 48; // 0.48 秒

using MelFrame = std::array<float, kMel>;

// 任意のサンプルレート（モノラル）→ 16kHz。窓付き sinc 補間（ローパス込み、遅延なし）
class Resampler {
public:
	void init(int in_rate);
	void reset();
	void process(const float *in, size_t n, std::vector<float> &out);

private:
	int in_rate_ = kModelRate;
	double step_ = 1.0;
	double pos_ = 0.0;
	std::vector<float> table_; // [位相][タップ] のカーネル表
	std::vector<float> buf_;   // 未消費の入力サンプル
};

// 16kHz の音声を少しずつ受け取り、10ms ごとの log-mel フレームを出す
class LogMel {
public:
	LogMel();
	void reset();
	void push(const float *samples, size_t n, std::vector<MelFrame> &frames_out);

private:
	void compute_frame(const float *frame, MelFrame &out);

	std::vector<float> buf_;
	std::array<float, kWin> window_{};
	std::vector<std::array<float, kMel>> mel_; // [kFft/2+1][kMel]
	std::vector<std::complex<float>> fft_buf_;
	std::vector<std::complex<float>> twiddle_;
	std::vector<int> bitrev_;
};

} // namespace laugh

#include "dsp.hpp"

#include <algorithm>
#include <cmath>

namespace laugh {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kMelMin = 125.0;
constexpr double kMelMax = 7500.0;
constexpr float kLogOffset = 0.001f;

double hz_to_mel(double f)
{
	return 1127.0 * std::log(1.0 + f / 700.0);
}
} // namespace

// ---------------- Resampler ----------------

namespace {
constexpr int kHalf = 64;     // 片側タップ数
constexpr int kPhases = 1024; // 小数位置の分解能
} // namespace

void Resampler::init(int in_rate)
{
	in_rate_ = in_rate;
	step_ = static_cast<double>(in_rate) / kModelRate;
	table_.clear();
	if (in_rate != kModelRate) {
		// 遮断 7.6kHz の Blackman 窓付き sinc を、小数位置ごとに表にしておく
		const double fc = std::min(7600.0, 0.475 * in_rate) / in_rate;
		table_.resize(static_cast<size_t>(kPhases + 1) * 2 * kHalf);
		for (int p = 0; p <= kPhases; ++p) {
			const double frac = static_cast<double>(p) / kPhases;
			float *row = &table_[static_cast<size_t>(p) * 2 * kHalf];
			double sum = 0.0;
			for (int j = 0; j < 2 * kHalf; ++j) {
				const double t = (j - kHalf + 1) - frac; // 出力位置からの距離（入力サンプル単位）
				const double sinc = t == 0.0 ? 2.0 * fc : std::sin(2.0 * kPi * fc * t) / (kPi * t);
				const double x = (t + kHalf) / (2.0 * kHalf);
				const double w = (x <= 0.0 || x >= 1.0)
							 ? 0.0
							 : 0.42 - 0.5 * std::cos(2.0 * kPi * x) + 0.08 * std::cos(4.0 * kPi * x);
				row[j] = static_cast<float>(sinc * w);
				sum += row[j];
			}
			for (int j = 0; j < 2 * kHalf; ++j)
				row[j] = static_cast<float>(row[j] / sum);
		}
	}
	reset();
}

void Resampler::reset()
{
	// 先頭に無音を置いて、最初のサンプルから遅延なしで補間できるようにする
	buf_.assign(kHalf - 1, 0.0f);
	pos_ = kHalf - 1;
}

void Resampler::process(const float *in, size_t n, std::vector<float> &out)
{
	if (in_rate_ == kModelRate) {
		out.insert(out.end(), in, in + n);
		return;
	}
	buf_.insert(buf_.end(), in, in + n);
	for (;;) {
		const size_t i = static_cast<size_t>(pos_);
		if (i + kHalf >= buf_.size())
			break;
		// 隣り合う 2 つの位相の間を線形補間する
		const double ph = (pos_ - static_cast<double>(i)) * kPhases;
		const int p0 = std::min(kPhases - 1, static_cast<int>(ph));
		const float w1 = static_cast<float>(ph - p0), w0 = 1.0f - w1;
		const float *r0 = &table_[static_cast<size_t>(p0) * 2 * kHalf];
		const float *r1 = r0 + 2 * kHalf;
		const float *x = &buf_[i - (kHalf - 1)];
		float acc = 0.0f;
		for (int j = 0; j < 2 * kHalf; ++j)
			acc += x[j] * (w0 * r0[j] + w1 * r1[j]);
		out.push_back(acc);
		pos_ += step_;
	}
	// もう使わない古いサンプルを捨てる
	const size_t keep_from = static_cast<size_t>(pos_) - (kHalf - 1);
	buf_.erase(buf_.begin(), buf_.begin() + static_cast<long>(keep_from));
	pos_ -= static_cast<double>(keep_from);
}

// ---------------- LogMel ----------------

LogMel::LogMel()
{
	// periodic Hann（TF の tf.signal.stft と同じ）
	for (int i = 0; i < kWin; ++i)
		window_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * i / kWin));

	// tf.signal.linear_to_mel_weight_matrix と同じ三角フィルタ
	const int nbins = kFft / 2 + 1;
	mel_.assign(nbins, {});
	const double lo = hz_to_mel(kMelMin), hi = hz_to_mel(kMelMax);
	std::vector<double> edges(kMel + 2);
	for (int i = 0; i < kMel + 2; ++i)
		edges[i] = lo + (hi - lo) * i / (kMel + 1);
	for (int b = 1; b < nbins; ++b) {
		const double m = hz_to_mel((kModelRate / 2.0) * b / (nbins - 1));
		for (int j = 0; j < kMel; ++j) {
			const double l = (m - edges[j]) / (edges[j + 1] - edges[j]);
			const double u = (edges[j + 2] - m) / (edges[j + 2] - edges[j + 1]);
			mel_[b][j] = static_cast<float>(std::max(0.0, std::min(l, u)));
		}
	}

	// 512 点 FFT の準備
	fft_buf_.resize(kFft);
	twiddle_.resize(kFft / 2);
	for (int i = 0; i < kFft / 2; ++i)
		twiddle_[i] = std::polar(1.0f, static_cast<float>(-2.0 * kPi * i / kFft));
	bitrev_.resize(kFft);
	int bits = 0;
	while ((1 << bits) < kFft)
		++bits;
	for (int i = 0; i < kFft; ++i) {
		int r = 0;
		for (int b = 0; b < bits; ++b)
			if (i & (1 << b))
				r |= 1 << (bits - 1 - b);
		bitrev_[i] = r;
	}
}

void LogMel::reset()
{
	buf_.clear();
}

void LogMel::push(const float *samples, size_t n, std::vector<MelFrame> &frames_out)
{
	buf_.insert(buf_.end(), samples, samples + n);
	size_t start = 0;
	while (start + kWin <= buf_.size()) {
		MelFrame f;
		compute_frame(buf_.data() + start, f);
		frames_out.push_back(f);
		start += kHop;
	}
	buf_.erase(buf_.begin(), buf_.begin() + static_cast<long>(start));
}

void LogMel::compute_frame(const float *frame, MelFrame &out)
{
	for (int i = 0; i < kFft; ++i) {
		const int src = bitrev_[i];
		fft_buf_[i] = src < kWin ? std::complex<float>(frame[src] * window_[src], 0.0f) : 0.0f;
	}
	for (int len = 2; len <= kFft; len <<= 1) {
		const int half = len / 2, stride = kFft / len;
		for (int i = 0; i < kFft; i += len) {
			for (int k = 0; k < half; ++k) {
				const auto t = twiddle_[k * stride] * fft_buf_[i + k + half];
				fft_buf_[i + k + half] = fft_buf_[i + k] - t;
				fft_buf_[i + k] += t;
			}
		}
	}
	out.fill(0.0f);
	for (int b = 1; b <= kFft / 2; ++b) {
		const float mag = std::abs(fft_buf_[b]);
		if (mag == 0.0f)
			continue;
		const auto &row = mel_[b];
		for (int j = 0; j < kMel; ++j)
			out[j] += mag * row[j];
	}
	for (auto &v : out)
		v = std::log(v + kLogOffset);
}

} // namespace laugh

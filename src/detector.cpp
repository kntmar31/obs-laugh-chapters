#include "detector.hpp"

#include <algorithm>

namespace laugh {

namespace {
constexpr uint64_t kNsPerSec = 1000000000ULL;
constexpr int kMaxMisses = 1; // 1 パッチ (0.48 秒) だけしきい値を下回っても、同じ笑いの続きとみなす
constexpr uint64_t kResyncNs = 100000000ULL;       // 音声が 0.1 秒以上飛んだら仕切り直し
constexpr size_t kMaxQueuedSamples = 48000 * 10;   // 解析が詰まったら古い分を捨てる

uint64_t abs_diff(uint64_t a, uint64_t b)
{
	return a > b ? a - b : b - a;
}
} // namespace

// ---------------- Detector ----------------

Detector::Detector(std::shared_ptr<LaughModel> model, LaughCallback on_laugh, ScoreCallback on_score)
	: model_(std::move(model)),
	  on_laugh_(std::move(on_laugh)),
	  on_score_(std::move(on_score))
{
	patch_.resize(kPatch * kMel);
	worker_ = std::thread([this] { run(); });
}

Detector::~Detector()
{
	{
		std::lock_guard<std::mutex> lk(mtx_);
		stop_ = true;
	}
	cv_.notify_all();
	if (worker_.joinable())
		worker_.join();
}

void Detector::push_audio(const float *mono, size_t n, int sample_rate, uint64_t ts_ns)
{
	if (n == 0)
		return;
	// 時刻が飛んだ（ソースの停止・再開など）かサンプルレートが変わったら仕切り直す
	const bool reset = last_rate_ != sample_rate || abs_diff(ts_ns, expected_ts_) > kResyncNs;
	last_rate_ = sample_rate;
	expected_ts_ = ts_ns + n * kNsPerSec / static_cast<uint64_t>(sample_rate);

	Chunk c{std::vector<float>(mono, mono + n), ts_ns, sample_rate, reset};
	{
		std::lock_guard<std::mutex> lk(mtx_);
		if (queued_samples_ + n > kMaxQueuedSamples) {
			queue_.clear();
			queued_samples_ = 0;
			c.reset = true;
		}
		queued_samples_ += n;
		queue_.push_back(std::move(c));
	}
	cv_.notify_one();
}

void Detector::flush()
{
	std::unique_lock<std::mutex> lk(mtx_);
	idle_cv_.wait(lk, [this] { return queue_.empty() && !busy_; });
}

void Detector::run()
{
	for (;;) {
		Chunk c;
		{
			std::unique_lock<std::mutex> lk(mtx_);
			busy_ = false;
			idle_cv_.notify_all();
			cv_.wait(lk, [this] { return stop_ || !queue_.empty(); });
			if (stop_)
				return;
			c = std::move(queue_.front());
			queue_.pop_front();
			queued_samples_ -= c.samples.size();
			busy_ = true;
		}
		process(c);
	}
}

void Detector::process(Chunk &c)
{
	if (c.reset) {
		close_run(); // 音声が途切れたら、判定中の笑いはそこで締める
		resampler_.init(c.rate);
		logmel_.reset();
		frames_.clear();
		base_ns_ = c.ts_ns;
		frame_index_ = 0;
	}

	buf16_.clear();
	resampler_.process(c.samples.data(), c.samples.size(), buf16_);
	new_frames_.clear();
	logmel_.push(buf16_.data(), buf16_.size(), new_frames_);
	frames_.insert(frames_.end(), new_frames_.begin(), new_frames_.end());

	while (frames_.size() >= static_cast<size_t>(kPatch)) {
		for (int f = 0; f < kPatch; ++f)
			std::copy(frames_[f].begin(), frames_[f].end(), patch_.begin() + f * kMel);
		const uint64_t patch_ns = base_ns_ + frame_index_ * kHop * kNsPerSec / kModelRate;
		const float score = model_->laugh_score(patch_.data());

		if (on_score_)
			on_score_(patch_ns, score);
		on_patch(patch_ns, score);

		frames_.erase(frames_.begin(), frames_.begin() + kPatchHop);
		frame_index_ += kPatchHop;
	}
}

void Detector::on_patch(uint64_t patch_ns, float score)
{
	if (score >= threshold_.load()) {
		if (!in_run_) {
			in_run_ = true;
			run_start_ns_ = patch_ns;
			run_patches_ = 0;
			run_peak_ = 0.0f;
		}
		run_patches_ += 1 + run_misses_; // 途中の一瞬の途切れも長さに含める
		run_misses_ = 0;
		run_peak_ = std::max(run_peak_, score);
	} else if (in_run_ && ++run_misses_ > kMaxMisses) {
		close_run();
	}
}

void Detector::close_run()
{
	if (!in_run_)
		return;
	in_run_ = false;
	run_misses_ = 0;
	// 長さ = パッチ数 × パッチ間隔（digest-maker の「(連続数) × hop」と同じ数え方）
	const double duration = run_patches_ * static_cast<double>(kPatchHop * kHop) / kModelRate;
	if (duration + 1e-9 >= min_duration_.load())
		on_laugh_({run_start_ns_, duration, run_peak_});
}

} // namespace laugh

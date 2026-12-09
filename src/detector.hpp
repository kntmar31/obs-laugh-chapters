// 笑い検出（ONNX Runtime で YAMNet を動かす）。OBS には依存しない
#pragma once

#include "dsp.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace laugh {

// YAMNet モデル。複数の検出器から共有して使う（Run はスレッドセーフ）
class LaughModel {
public:
	static std::shared_ptr<LaughModel> load(const std::string &onnx_path, std::string &error);
	~LaughModel();
	// patch: 96x64 の log-mel。戻り値は笑い系クラス（Laughter, Giggle など）の最大確率
	float laugh_score(const float *patch);

private:
	LaughModel() = default;
	struct Impl;
	std::unique_ptr<Impl> impl_;
};

// 1 つの笑い（しきい値を超え続けたひとかたまり）
struct LaughHit {
	uint64_t onset_ns;   // 笑い始めの時刻（音声のタイムスタンプと同じ基準）
	double duration_sec; // 続いた長さ
	float peak;          // 強さ = かたまりの中で一番高い確率
};

// 1 つの音声ソース分の検出器。音声を push すると別スレッドで解析し、
// しきい値を超え続けた時間が min_duration 以上の笑いを、笑い終わった時点で通知する
// （ad-smash-digest-maker の find_events と同じ考え方）
class Detector {
public:
	using LaughCallback = std::function<void(const LaughHit &hit)>;
	// 各パッチの判定結果（ログ・調整用。null 可）
	using ScoreCallback = std::function<void(uint64_t patch_ns, float score)>;

	Detector(std::shared_ptr<LaughModel> model, LaughCallback on_laugh, ScoreCallback on_score = nullptr);
	~Detector();

	void set_threshold(float t) { threshold_ = t; }
	void set_min_duration(double sec) { min_duration_ = sec; }

	// 音声スレッドから呼ぶ。mono: モノラル float、ts_ns: 先頭サンプルの時刻
	void push_audio(const float *mono, size_t n, int sample_rate, uint64_t ts_ns);

	// 溜まっている音声をすべて処理し終えるまで待つ（テスト用）
	void flush();

private:
	struct Chunk {
		std::vector<float> samples;
		uint64_t ts_ns;
		int rate;
		bool reset;
	};

	void run();
	void process(Chunk &c);
	void on_patch(uint64_t patch_ns, float score);
	void close_run();

	std::shared_ptr<LaughModel> model_;
	LaughCallback on_laugh_;
	ScoreCallback on_score_;
	std::atomic<float> threshold_{0.25f};
	std::atomic<double> min_duration_{1.0};

	// 音声スレッド側の状態
	uint64_t expected_ts_ = 0;
	int last_rate_ = 0;

	std::mutex mtx_;
	std::condition_variable cv_;
	std::condition_variable idle_cv_;
	std::deque<Chunk> queue_;
	size_t queued_samples_ = 0;
	bool busy_ = false;
	bool stop_ = false;
	std::thread worker_;

	// 解析スレッド側の状態
	Resampler resampler_;
	LogMel logmel_;
	std::vector<MelFrame> frames_;
	std::vector<MelFrame> new_frames_;
	std::vector<float> buf16_;
	std::vector<float> patch_;
	uint64_t base_ns_ = 0;      // frames_[0] の時刻を求める基準
	uint64_t frame_index_ = 0;  // frames_[0] が base から何フレーム目か
	// 判定中の笑いのかたまり
	bool in_run_ = false;
	uint64_t run_start_ns_ = 0;
	int run_patches_ = 0; // しきい値を超えたパッチ数
	int run_misses_ = 0;  // 直近で続けてしきい値を下回ったパッチ数
	float run_peak_ = 0.0f;
};

} // namespace laugh

// 偽のモデルで Detector を動かし、パッチと時刻を書き出す
#include <mutex>
#include <thread>
#include <condition_variable>
#include <sstream>
#include <fstream>
#include <string>
#include <vector>
#include <deque>
#include <functional>
#include <memory>
#include <atomic>
#include <array>
#include <complex>
#include <cmath>
#include <cstdio>
#define private public // テストのみ
#include "../src/detector.hpp"
#undef private
#include <cmath>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <vector>
namespace laugh {
struct LaughModel::Impl {
	std::mutex m;
	std::vector<std::vector<float>> patches;
	std::vector<double> scores_by_index;
};
LaughModel::~LaughModel() = default;
static void *g_impl_raw;
#define g_impl (static_cast<LaughModel::Impl *>(g_impl_raw))
float LaughModel::laugh_score(const float *patch)
{
	std::lock_guard<std::mutex> lk(impl_->m);
	impl_->patches.emplace_back(patch, patch + kPatch * kMel);
	size_t i = impl_->patches.size() - 1;
	return i < impl_->scores_by_index.size() ? (float)impl_->scores_by_index[i] : 0.0f;
}
std::shared_ptr<LaughModel> LaughModel::load(const std::string &, std::string &)
{
	std::shared_ptr<LaughModel> m(new LaughModel());
	m->impl_ = std::make_unique<Impl>();
	g_impl_raw = m->impl_.get();
	return m;
}
}
using namespace laugh;
static float sig(double t) { // 試験信号
	return (float)(0.3 * std::sin(2 * M_PI * (300 + 400 * t) * t) + 0.1 * std::sin(2 * M_PI * 2500 * t) * (std::fmod(t, 0.5) < 0.25));
}
static int fails = 0;
int run(int rate, const char *out_path)
{
	std::string err;
	auto model = LaughModel::load("", err);
	// パッチ i は 0.48*i 秒。しきい値 0.25、最低 1.0 秒
	//  2        : 1 パッチ (0.48 秒) だけ → 短いので捨てる
	//  5〜7     : 3 パッチ (1.44 秒) → 採用、開始 2.40 秒、強さ 0.8
	//  10,11,13 : 12 番の一瞬の途切れはつなぐ → 4 パッチ (1.92 秒) → 採用、開始 4.80 秒、強さ 0.95
	//  16       : 1 パッチ → 捨てる
	//  20,21    : 0.96 秒 → 1 秒未満なので捨てる
	std::vector<double> s(30, 0.0);
	s[2] = 0.9;
	s[5] = 0.5; s[6] = 0.8; s[7] = 0.4;
	s[10] = 0.6; s[11] = 0.95; s[12] = 0.1; s[13] = 0.5;
	s[16] = 0.99;
	s[20] = 0.9; s[21] = 0.9;
	g_impl->scores_by_index = s;
	std::vector<LaughHit> hits;
	std::mutex om;
	{
		Detector d(model, [&](const LaughHit &h) { std::lock_guard<std::mutex> lk(om); hits.push_back(h); });
		d.set_threshold(0.25f);
		d.set_min_duration(1.0);
		const uint64_t t0 = 5000000000ULL;
		const int N = rate * 15, block = 1024;
		std::vector<float> buf(block);
		for (int off = 0; off < N; off += block) {
			int n = std::min(block, N - off);
			for (int i = 0; i < n; ++i) buf[i] = sig((off + i) / (double)rate);
			d.push_audio(buf.data(), n, rate, t0 + (uint64_t)off * 1000000000ULL / rate);
		}
		d.flush();
	}
	std::printf("rate %d: patches=%zu hits:", rate, g_impl->patches.size());
	for (auto &h : hits) std::printf(" [%.2fs %.2fs %.2f]", (h.onset_ns - 5000000000ULL) / 1e9, h.duration_sec, h.peak);
	std::printf("\n");
	const bool ok = hits.size() == 2 && std::fabs((hits[0].onset_ns - 5000000000ULL) / 1e9 - 2.40) < 1e-6 &&
			std::fabs(hits[0].duration_sec - 1.44) < 1e-6 && std::fabs(hits[0].peak - 0.8f) < 1e-6 &&
			std::fabs((hits[1].onset_ns - 5000000000ULL) / 1e9 - 4.80) < 1e-6 &&
			std::fabs(hits[1].duration_sec - 1.92) < 1e-6 && std::fabs(hits[1].peak - 0.95f) < 1e-6;
	if (!ok) { std::printf("  -> NG\n"); ++fails; }
	std::ofstream f(out_path, std::ios::binary);
	for (size_t i = 0; i < g_impl->patches.size() && i < 15; ++i)
		f.write((const char *)g_impl->patches[i].data(), g_impl->patches[i].size() * sizeof(float));
	return 0;
}
int main()
{
	run(16000, "/tmp/patches16.bin");
	run(48000, "/tmp/patches48.bin");
	run(44100, "/tmp/patches44.bin");
	std::printf(fails ? "detector: FAILED %d\n" : "detector: all passed\n", fails);
	return fails != 0;
}

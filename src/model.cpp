// LaughModel の実装（ONNX Runtime を使う部分はこのファイルだけ）
#include "detector.hpp"

#include <onnxruntime_cxx_api.h>

#include <algorithm>

namespace laugh {

namespace {
// YAMNet のクラス番号: 13 Laughter, 14 Baby laughter, 15 Giggle, 16 Snicker, 17 Belly laugh, 18 Chuckle
constexpr int kLaughFirst = 13;
constexpr int kLaughLast = 18;
constexpr int kNumClasses = 521;

} // namespace

// ---------------- LaughModel ----------------

struct LaughModel::Impl {
	Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "laugh-chapters"};
	std::unique_ptr<Ort::Session> session;
	Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
};

std::shared_ptr<LaughModel> LaughModel::load(const std::string &onnx_path, std::string &error)
{
	try {
		std::shared_ptr<LaughModel> m(new LaughModel());
		m->impl_ = std::make_unique<Impl>();
		Ort::SessionOptions opts;
		opts.SetIntraOpNumThreads(1); // ゲーム配信の邪魔をしないよう 1 スレッド
		opts.SetInterOpNumThreads(1);
		opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
		m->impl_->session = std::make_unique<Ort::Session>(m->impl_->env, onnx_path.c_str(), opts);
		return m;
	} catch (const std::exception &e) {
		error = e.what();
		return nullptr;
	}
}

LaughModel::~LaughModel() = default;

float LaughModel::laugh_score(const float *patch)
{
	static const char *in_names[] = {"patch"};
	static const char *out_names[] = {"probs"};
	const int64_t shape[4] = {1, 1, kPatch, kMel};
	try {
		auto input = Ort::Value::CreateTensor<float>(impl_->mem, const_cast<float *>(patch), kPatch * kMel,
							     shape, 4);
		auto out = impl_->session->Run(Ort::RunOptions{nullptr}, in_names, &input, 1, out_names, 1);
		const float *p = out[0].GetTensorData<float>();
		float best = 0.0f;
		for (int i = kLaughFirst; i <= kLaughLast && i < kNumClasses; ++i)
			best = std::max(best, p[i]);
		return best;
	} catch (const std::exception &) {
		return 0.0f;
	}
}

} // namespace laugh

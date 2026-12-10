/*
笑いチャプター for OBS
配信中に音声ソースの笑い声を検出し、配信終了後に YouTube 概要欄用のチャプター文を書き出す。
*/

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>
#include <plugin-support.h>

#include "detector.hpp"
#include "session.hpp"

#include <cstdlib>
#include <ctime>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <spawn.h>
#include <sys/wait.h>

extern char **environ;

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

#define T(key) obs_module_text(key)

namespace {

std::shared_ptr<laugh::LaughModel> g_model;
laugh::Session g_session;
std::mutex g_mode_mtx;
bool g_test_mode = false; // テスト記録中か（配信していなくても記録する）

std::string output_folder()
{
	const char *home = std::getenv("HOME");
	std::string dir = std::string(home ? home : ".") + "/Documents/OBS笑いチャプター";
	os_mkdirs(dir.c_str());
	return dir;
}

std::string time_stem(const char *prefix)
{
	std::time_t now = std::time(nullptr);
	std::tm tm{};
	localtime_r(&now, &tm);
	char buf[64];
	std::strftime(buf, sizeof(buf), "%Y-%m-%d_%H%M%S", &tm);
	return std::string(prefix) + buf;
}

void start_session(bool test)
{
	const std::string stem = time_stem(test ? "test_" : "");
	g_session.start(output_folder(), stem, os_gettime_ns());
	obs_log(LOG_INFO, "記録を開始しました (%s): %s", test ? "テスト" : "配信", stem.c_str());
}

void open_file(const std::string &path)
{
	// シェルを通さず /usr/bin/open を直接起動する（パスに特殊文字があっても壊れない）
	char *const argv[] = {const_cast<char *>("open"), const_cast<char *>(path.c_str()), nullptr};
	pid_t pid = 0;
	int status = 0;
	if (posix_spawn(&pid, "/usr/bin/open", nullptr, nullptr, argv, environ) != 0 ||
	    waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
		obs_log(LOG_WARNING, "チャプター文を開けませんでした: %s", path.c_str());
}

void stop_session(bool open_chapters = false)
{
	const std::string path = g_session.stop(os_gettime_ns());
	if (path.empty())
		return;
	const size_t n = g_session.chapter_count();
	obs_log(LOG_INFO, "チャプター文を書き出しました: %s（%zu 件）", path.c_str(), n);
	if (n < 3)
		obs_log(LOG_WARNING, "チャプターが 3 件未満のため、YouTube ではチャプターとして表示されません");
	if (open_chapters)
		open_file(path);
}

// ---------------- 音声フィルタ ----------------

struct LaughFilter {
	obs_source_t *self = nullptr;
	std::unique_ptr<laugh::Detector> detector;
	std::mutex label_mtx;
	std::string label;
	std::vector<float> mono;
};

std::string filter_label(LaughFilter *f)
{
	{
		std::lock_guard<std::mutex> lk(f->label_mtx);
		if (!f->label.empty())
			return f->label;
	}
	obs_source_t *parent = obs_filter_get_parent(f->self);
	const char *name = parent ? obs_source_get_name(parent) : nullptr;
	return name ? name : "音声";
}

const char *filter_get_name(void *)
{
	return T("LaughFilter");
}

void filter_update(void *data, obs_data_t *settings)
{
	auto *f = static_cast<LaughFilter *>(data);
	{
		std::lock_guard<std::mutex> lk(f->label_mtx);
		f->label = obs_data_get_string(settings, "label");
	}
	if (f->detector) {
		f->detector->set_threshold(static_cast<float>(obs_data_get_double(settings, "threshold")));
		f->detector->set_min_duration(obs_data_get_double(settings, "min_duration"));
	}
}

void *filter_create(obs_data_t *settings, obs_source_t *source)
{
	auto *f = new LaughFilter();
	f->self = source;
	if (g_model) {
		f->detector = std::make_unique<laugh::Detector>(g_model, [f](const laugh::LaughHit &hit) {
			if (!g_session.active())
				return;
			const std::string label = filter_label(f);
			obs_log(LOG_INFO, "笑いを検出: %s（長さ %.1f 秒、強さ %.2f）", label.c_str(), hit.duration_sec,
				hit.peak);
			g_session.add_event(label, hit.onset_ns, hit.duration_sec, hit.peak);
		});
	} else {
		obs_log(LOG_ERROR, "モデルが読み込めていないため、笑い検出は動きません");
	}
	filter_update(f, settings);
	return f;
}

void filter_destroy(void *data)
{
	auto *f = static_cast<LaughFilter *>(data);
	f->detector.reset(); // 解析スレッドを先に止めてから他のメンバーを破棄する
	delete f;
}

void filter_defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "label", "");
	obs_data_set_default_double(settings, "threshold", 0.25);
	obs_data_set_default_double(settings, "min_duration", 1.0);
}

obs_properties_t *filter_properties(void *)
{
	obs_properties_t *props = obs_properties_create();
	obs_properties_add_text(props, "label", T("Label"), OBS_TEXT_DEFAULT);
	obs_properties_add_float_slider(props, "threshold", T("Threshold"), 0.05, 0.95, 0.01);
	obs_properties_add_float_slider(props, "min_duration", T("MinDuration"), 0.5, 5.0, 0.1);
	const std::string info = std::string(T("SaveFolder")) + "\n" + output_folder();
	obs_property_t *p = obs_properties_add_text(props, "info", info.c_str(), OBS_TEXT_INFO);
	obs_property_text_set_info_word_wrap(p, true);
	return props;
}

obs_audio_data *filter_audio(void *data, obs_audio_data *audio)
{
	auto *f = static_cast<LaughFilter *>(data);
	if (!f->detector || !g_session.active() || audio->frames == 0)
		return audio;

	audio_t *a = obs_get_audio();
	const size_t channels = audio_output_get_channels(a);
	const int rate = static_cast<int>(audio_output_get_sample_rate(a));
	if (channels == 0)
		return audio;

	f->mono.assign(audio->frames, 0.0f);
	size_t used = 0;
	for (size_t ch = 0; ch < channels && ch < MAX_AV_PLANES; ++ch) {
		const auto *src = reinterpret_cast<const float *>(audio->data[ch]);
		if (!src)
			continue;
		for (uint32_t i = 0; i < audio->frames; ++i)
			f->mono[i] += src[i];
		++used;
	}
	if (used == 0)
		return audio;
	const float scale = 1.0f / static_cast<float>(used);
	for (auto &v : f->mono)
		v *= scale;

	f->detector->push_audio(f->mono.data(), f->mono.size(), rate, audio->timestamp);
	return audio; // 音はそのまま通す
}

// ---------------- 配信イベントとメニュー ----------------

void on_frontend_event(obs_frontend_event event, void *)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_STREAMING_STARTED: {
		std::lock_guard<std::mutex> lk(g_mode_mtx);
		if (g_test_mode) {
			stop_session();
			g_test_mode = false;
		}
		start_session(false);
		break;
	}
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED: {
		std::lock_guard<std::mutex> lk(g_mode_mtx);
		if (!g_test_mode)
			stop_session(true); // 配信終了時のみ、書き出したチャプター文を自動で開く
		break;
	}
	case OBS_FRONTEND_EVENT_EXIT: {
		std::lock_guard<std::mutex> lk(g_mode_mtx);
		stop_session();
		g_test_mode = false;
		break;
	}
	default:
		break;
	}
}

void menu_open_folder(void *)
{
	const std::string cmd = "open \"" + output_folder() + "\"";
	if (std::system(cmd.c_str()) != 0)
		obs_log(LOG_WARNING, "保存先フォルダを開けませんでした");
}

void menu_toggle_test(void *)
{
	std::lock_guard<std::mutex> lk(g_mode_mtx);
	if (g_test_mode) {
		stop_session();
		g_test_mode = false;
		menu_open_folder(nullptr);
	} else if (g_session.active()) {
		obs_log(LOG_INFO, "配信中のためテスト記録は開始しません");
	} else {
		g_test_mode = true;
		start_session(true);
	}
}

} // namespace

bool obs_module_load(void)
{
	char *model_path = obs_module_file("yamnet.onnx");
	if (model_path) {
		std::string error;
		g_model = laugh::LaughModel::load(model_path, error);
		if (!g_model)
			obs_log(LOG_ERROR, "モデルの読み込みに失敗しました: %s", error.c_str());
		bfree(model_path);
	} else {
		obs_log(LOG_ERROR, "yamnet.onnx が見つかりません");
	}

	static obs_source_info info = {};
	info.id = "laugh_chapter_filter";
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = filter_get_name;
	info.create = filter_create;
	info.destroy = filter_destroy;
	info.update = filter_update;
	info.get_defaults = filter_defaults;
	info.get_properties = filter_properties;
	info.filter_audio = filter_audio;
	obs_register_source(&info);

	obs_frontend_add_event_callback(on_frontend_event, nullptr);
	obs_frontend_add_tools_menu_item(T("MenuToggleTest"), menu_toggle_test, nullptr);
	obs_frontend_add_tools_menu_item(T("MenuOpenFolder"), menu_open_folder, nullptr);

	obs_log(LOG_INFO, "笑いチャプターを読み込みました (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(on_frontend_event, nullptr);
	stop_session();
	g_model.reset();
}

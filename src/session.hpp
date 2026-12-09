// 配信 1 回分の記録。笑いが来るたびにログとチャプター文をファイルへ書き出す（OBS には依存しない）
#pragma once

#include "chapters.hpp"

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace laugh {

class Session {
public:
	// folder: 保存先、file_stem: 例 "2026-11-20_210003"、start_ns: 配信開始時刻（音声と同じ時計）
	void start(const std::string &folder, const std::string &file_stem, uint64_t start_ns);
	// 配信終了。チャプター文を確定させて書き出す。戻り値は書き出したチャプター文のパス（未開始なら空）
	std::string stop(uint64_t end_ns);

	bool active() const;
	void add_event(const std::string &source, uint64_t onset_ns, double duration_sec, float peak);

	size_t chapter_count() const; // 直近に書き出したチャプター数（配信開始を含む）

private:
	void write_chapters(double duration_sec); // 要 mtx_
	void append_log(const LaughEvent &ev, double duration_sec, float peak);

	mutable std::mutex mtx_;
	bool active_ = false;
	uint64_t start_ns_ = 0;
	std::string chapters_path_;
	std::string log_path_;
	std::vector<LaughEvent> events_;
	size_t last_chapter_count_ = 0;
};

} // namespace laugh

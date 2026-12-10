#include "session.hpp"

#include <cstdio>
#include <fstream>

namespace laugh {

void Session::start(const std::string &folder, const std::string &file_stem, uint64_t start_ns)
{
	std::lock_guard<std::mutex> lk(mtx_);
	active_ = true;
	start_ns_ = start_ns;
	events_.clear();
	chapters_path_ = folder + "/" + file_stem + "_chapters.txt";
	log_path_ = folder + "/" + file_stem + "_laughs.tsv";

	std::ofstream log(log_path_, std::ios::trunc);
	log << "経過秒\t時刻\tソース\t長さ(秒)\t強さ\n";
	write_chapters(-1.0);
}

std::string Session::stop(uint64_t end_ns)
{
	std::lock_guard<std::mutex> lk(mtx_);
	if (!active_)
		return {};
	active_ = false;
	const double duration = end_ns > start_ns_ ? (end_ns - start_ns_) / 1e9 : 0.0;
	write_chapters(duration);
	return chapters_path_;
}

bool Session::active() const
{
	std::lock_guard<std::mutex> lk(mtx_);
	return active_;
}

size_t Session::chapter_count() const
{
	std::lock_guard<std::mutex> lk(mtx_);
	return last_chapter_count_;
}

void Session::add_event(const std::string &source, uint64_t onset_ns, double duration_sec, float peak)
{
	std::lock_guard<std::mutex> lk(mtx_);
	if (!active_ || onset_ns < start_ns_)
		return;
	LaughEvent ev{(onset_ns - start_ns_) / 1e9, source, duration_sec, peak};
	events_.push_back(ev);
	append_log(ev, duration_sec, peak);
	// 配信中も毎回書き直しておく（OBS が落ちてもその時点までのチャプター文が残る）
	write_chapters(-1.0);
}

void Session::append_log(const LaughEvent &ev, double duration_sec, float peak)
{
	std::ofstream log(log_path_, std::ios::app);
	char line[256];
	std::snprintf(line, sizeof(line), "%.2f\t%s\t%s\t%.1f\t%.3f\n", ev.onset_sec,
		      format_timestamp(ev.onset_sec, true).c_str(), ev.source.c_str(), duration_sec, peak);
	log << line;
}

void Session::write_chapters(double duration_sec)
{
	const auto chapters = build_chapters(events_, duration_sec);
	last_chapter_count_ = chapters.size();
	std::ofstream out(chapters_path_, std::ios::trunc);
	out << chapters_to_text(chapters, duration_sec);
}

} // namespace laugh

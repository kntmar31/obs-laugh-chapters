#include "chapters.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace laugh {

std::vector<Chapter> build_chapters(std::vector<LaughEvent> events, double duration_sec, const ChapterRules &rules)
{
	std::sort(events.begin(), events.end(),
		  [](const LaughEvent &a, const LaughEvent &b) { return a.onset_sec < b.onset_sec; });

	std::vector<Chapter> chapters;
	chapters.push_back({0.0, {}}); // 00:00 配信開始

	for (const auto &ev : events) {
		const double t = std::floor(ev.onset_sec - rules.lead_sec);
		Chapter &last = chapters.back();
		if (t - last.start_sec < rules.min_length) {
			// 直前のチャプターと近すぎる → 同じ場面としてまとめる（配信開始チャプターには混ぜない）
			if (chapters.size() > 1) {
				last.sources.insert(ev.source);
				last.duration_sec = std::max(last.duration_sec, ev.duration_sec);
				last.peak = std::max(last.peak, ev.peak);
			}
			continue;
		}
		chapters.push_back({t, {ev.source}, ev.duration_sec, ev.peak});
	}

	// 最後のチャプターが動画の終わりまで 10 秒ない場合は落とす
	if (duration_sec >= 0) {
		while (chapters.size() > 1 && duration_sec - chapters.back().start_sec < rules.min_length)
			chapters.pop_back();
	}
	return chapters;
}

std::string format_timestamp(double sec, bool use_hours)
{
	long s = sec <= 0 ? 0 : static_cast<long>(std::floor(sec));
	char buf[32];
	if (use_hours)
		std::snprintf(buf, sizeof(buf), "%ld:%02ld:%02ld", s / 3600, (s / 60) % 60, s % 60);
	else
		std::snprintf(buf, sizeof(buf), "%02ld:%02ld", s / 60, s % 60);
	return buf;
}

std::string chapters_to_text(const std::vector<Chapter> &chapters, double duration_sec)
{
	double last_start = chapters.empty() ? 0.0 : chapters.back().start_sec;
	const bool use_hours = std::max(duration_sec, last_start) >= 3600.0;

	std::string out;
	int n = 0;
	for (const auto &c : chapters) {
		out += format_timestamp(c.start_sec, use_hours);
		if (c.start_sec == 0.0 && n == 0) {
			out += " 配信開始";
		} else {
			// 仮名: 強さ 0.75 以上、または長さ 3 秒以上の笑いは「大笑い」とする（どちらも検出済みの数値だけで決める）
			const bool big = c.peak >= 0.75 || c.duration_sec >= 3.0;
			out += big ? " 大笑い " : " 笑い ";
			out += std::to_string(n);
			if (c.sources.size() >= 2) {
				out += "（全員）";
			} else if (c.sources.size() == 1 && !c.sources.begin()->empty()) {
				out += "（" + *c.sources.begin() + "）";
			}
		}
		out += "\n";
		++n;
	}
	return out;
}

} // namespace laugh

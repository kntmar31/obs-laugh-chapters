#include "chapters.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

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
				last.peak = std::max(last.peak, ev.peak);
			}
			continue;
		}
		chapters.push_back({t, {ev.source}, ev.peak});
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

// 「大笑い」とみなす強さの下限。なければ（大笑いなしなら）無限大を返す
static double big_laugh_threshold(const std::vector<Chapter> &chapters)
{
	constexpr size_t kMinLaughs = 4;     // 笑いのチャプターがこれ未満なら大笑いなし
	constexpr double kTopRatio = 0.25;   // 強さの上位これだけを大笑いにする
	std::vector<double> peaks;
	for (size_t i = 1; i < chapters.size(); ++i) // 先頭は「配信開始」
		peaks.push_back(chapters[i].peak);
	if (peaks.size() < kMinLaughs)
		return INFINITY;
	std::sort(peaks.begin(), peaks.end(), std::greater<double>());
	const size_t k = static_cast<size_t>(std::ceil(peaks.size() * kTopRatio));
	const double th = peaks[k - 1];
	return th > 0.0 ? th : INFINITY; // 強さが未設定（0）なら判定しない
}

std::string chapters_to_text(const std::vector<Chapter> &chapters, double duration_sec)
{
	double last_start = chapters.empty() ? 0.0 : chapters.back().start_sec;
	const bool use_hours = std::max(duration_sec, last_start) >= 3600.0;

	const double big_th = big_laugh_threshold(chapters);

	std::string out;
	int n = 0;
	for (const auto &c : chapters) {
		out += format_timestamp(c.start_sec, use_hours);
		if (c.start_sec == 0.0 && n == 0) {
			out += " 配信開始";
		} else {
			out += c.peak >= big_th ? " 大笑い " : " 笑い ";
			out += std::to_string(n);
			// ソース名は概要欄に出さない（複数のソースが笑ったときだけ「全員」と付ける）
			if (c.sources.size() >= 2)
				out += "（全員）";
		}
		out += "\n";
		++n;
	}
	return out;
}

} // namespace laugh

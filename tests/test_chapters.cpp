#include "../src/chapters.hpp"
#include <cassert>
#include <cstdio>
#include <iostream>
using namespace laugh;
static int fails = 0;
#define CHECK_EQ(a, b) do { auto _a = (a); auto _b = (b); if (!(_a == _b)) { std::cerr << __LINE__ << ": got\n" << _a << "\nexpected\n" << _b << "\n"; ++fails; } } while (0)

int main()
{
	// 基本: 10 秒前、配信開始から 20 秒以内は捨てる、10 秒以内はまとめる
	std::vector<LaughEvent> ev = {
		{15.0, "マイク"},     // → 5 秒: 配信開始と近すぎるので捨てる
		{754.6, "マイク"},    // → 744
		{756.0, "Discord"},   // → 746: 744 と 10 秒未満なのでまとめる（全員）
		{1503.9, "Discord"},  // → 1493
		{1514.0, "マイク"},   // → 1504: 1493 から 11 秒なので別チャプター
	};
	auto ch = build_chapters(ev, 1800.0);
	CHECK_EQ(chapters_to_text(ch, 1800.0), std::string(
		"00:00 配信開始\n12:24 笑い 1（全員）\n24:53 笑い 2\n25:04 笑い 3\n"));

	// 1 時間を超えたら全行 H:MM:SS
	ch = build_chapters({{3700.0, "マイク"}, {100.0, "マイク"}}, 4000.0);
	CHECK_EQ(chapters_to_text(ch, 4000.0), std::string("0:00:00 配信開始\n0:01:30 笑い 1\n1:01:30 笑い 2\n"));

	// 終わり 10 秒以内のチャプターは落とす。配信中(duration<0)は落とさない
	ch = build_chapters({{100.0, "a"}, {205.0, "a"}}, 200.0);
	CHECK_EQ(ch.size(), size_t(2));
	ch = build_chapters({{100.0, "a"}, {205.0, "a"}}, -1.0);
	CHECK_EQ(ch.size(), size_t(3));

	// ちょうど 20 秒の笑い → 10 秒で採用（境界）
	ch = build_chapters({{20.0, "a"}}, 100.0);
	CHECK_EQ(chapters_to_text(ch, 100.0), std::string("00:00 配信開始\n00:10 笑い 1\n"));

	// 仮名: 笑いが 4 件以上なら、強さが上位 25% のチャプターだけ「大笑い」（8 件 → 上位 2 件）
	auto make = [](std::vector<double> peaks) {
		std::vector<LaughEvent> v;
		for (size_t i = 0; i < peaks.size(); ++i) v.push_back({100.0 + i * 100.0, "マイク", peaks[i]});
		return v;
	};
	ch = build_chapters(make({0.1, 0.5, 0.2, 0.9, 0.3, 0.4, 0.7, 0.6}), 2000.0);
	CHECK_EQ(chapters_to_text(ch, 2000.0), std::string(
		"00:00 配信開始\n01:30 笑い 1\n03:10 笑い 2\n04:50 笑い 3\n06:30 大笑い 4\n"
		"08:10 笑い 5\n09:50 笑い 6\n11:30 大笑い 7\n13:10 笑い 8\n"));

	// 同じ強さは境界でも含める（4 件 → 上位 1 件だが、最大が 2 つ並ぶので 2 件とも大笑い）
	ch = build_chapters(make({0.8, 0.2, 0.8, 0.3}), 1000.0);
	CHECK_EQ(chapters_to_text(ch, 1000.0), std::string(
		"00:00 配信開始\n01:30 大笑い 1\n03:10 笑い 2\n04:50 大笑い 3\n06:30 笑い 4\n"));

	// 笑いが 3 件以下なら大笑いなし
	ch = build_chapters(make({0.9, 0.2, 0.3}), 1000.0);
	CHECK_EQ(chapters_to_text(ch, 1000.0), std::string(
		"00:00 配信開始\n01:30 笑い 1\n03:10 笑い 2\n04:50 笑い 3\n"));

	// 強さが未設定（0）なら大笑いなし
	ch = build_chapters(make({0, 0, 0, 0}), 1000.0);
	CHECK_EQ(chapters_to_text(ch, 1000.0).find("大笑い"), std::string::npos);

	// まとめた笑いは、強さの大きいほうを引き継ぐ（104 秒の笑いは 100 秒の笑いに混ざる）
	auto ev2 = make({0.1, 0.2, 0.3, 0.4});
	ev2.push_back({104.0, "Discord", 0.95});
	ch = build_chapters(ev2, 1000.0);
	CHECK_EQ(chapters_to_text(ch, 1000.0), std::string(
		"00:00 配信開始\n01:30 大笑い 1（全員）\n03:10 笑い 2\n04:50 笑い 3\n06:30 笑い 4\n"));

	// 笑いなし
	CHECK_EQ(chapters_to_text(build_chapters({}, 50.0), 50.0), std::string("00:00 配信開始\n"));

	// 連続した間隔の検証: 生成されたチャプターは必ず 10 秒以上あく
	std::vector<LaughEvent> many;
	for (int i = 0; i < 500; ++i) many.push_back({30.0 + i * 3.7, i % 2 ? "a" : "b"});
	ch = build_chapters(many, 2000.0);
	for (size_t i = 1; i < ch.size(); ++i) assert(ch[i].start_sec - ch[i - 1].start_sec >= 10.0);
	assert(2000.0 - ch.back().start_sec >= 10.0);

	std::printf(fails ? "FAILED %d\n" : "chapters: all passed\n", fails);
	return fails != 0;
}

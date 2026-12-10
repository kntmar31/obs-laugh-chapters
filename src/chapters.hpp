// 笑いイベントの一覧から YouTube のチャプター文を作る（OBS に依存しない純粋なロジック）
#pragma once

#include <set>
#include <string>
#include <vector>

namespace laugh {

struct LaughEvent {
	double onset_sec;   // 配信開始からの経過秒（笑い始め）
	std::string source; // 例: "マイク", "Discord"
	double peak = 0.0;  // 笑いの強さ＝YAMNet スコアの最大値（「大笑い」の判定に使う。未設定なら 0）
};

struct Chapter {
	double start_sec;
	std::set<std::string> sources;
	double peak = 0.0; // まとめた笑いのうち最大の強さ
};

struct ChapterRules {
	double lead_sec = 10.0;    // 笑い始めの何秒前をチャプターにするか
	double min_length = 10.0;  // YouTube のチャプター最小長
};

// events はどんな順でもよい。duration_sec < 0 のときは「配信中」とみなし、末尾の長さチェックを行わない。
// 戻り値の先頭は必ず 0 秒の「配信開始」チャプター。
std::vector<Chapter> build_chapters(std::vector<LaughEvent> events, double duration_sec,
				    const ChapterRules &rules = {});

// 秒数を YouTube の書式にする。use_hours=true なら H:MM:SS、false なら MM:SS
std::string format_timestamp(double sec, bool use_hours);

// 概要欄に貼る文字列（末尾改行つき）。duration_sec が 1 時間以上なら全行 H:MM:SS
// チャプター名は仮名。笑いのチャプターが 4 件以上あるとき、強さ（peak）が上位 25%（同じ強さは含める）のものを
// 「大笑い」、それ以外を「笑い」とする（配信ごとの相対評価）。4 件未満や強さが未設定（0）のときは「笑い」のみ。
std::string chapters_to_text(const std::vector<Chapter> &chapters, double duration_sec);

} // namespace laugh

#pragma once
#include <string>

namespace uel {
    class World;

    // 「Behavior Tree」ウィンドウ（AI-7a・AI-7b。UE の Behavior Tree エディタに当たる）。開いているファイルは Editor/BTEditorDocument が持つ。
    //   ・上の行：木のファイル（Data/AI/*.bt.json）を選ぶ・読み直す・全体を表示。Play 中は「表示」で、どの AI 仲間の木を見るかを選ぶ
    //   ・左：キャンバス（Editor/NodeCanvas）に木を箱と線で描く。上から下へ、子は左から順に動く（左上の丸の数字が順番）。
    //         青い行＝Decorator、緑の行＝Service。
    //         AI-7b：箱を左ドラッグで動かせる（位置はファイルに保存＝版 2）。兄弟は左にあるほど先に動く（離したときに並べ替える。UE と同じ）。
    //         上の行に「保存」「元に戻す」「やり直す」「自動で並べる」。保存していない変更があると「*」、ほかのファイルを開く前に確かめる。
    //         直せるのは「ファイルの木」を出しているときだけ（Play 中の動いている木は見るだけ。保存した木は次の Play から使われる）
    //         AI-7b-2：箱を右クリックで、子ノード・Decorator・Service を足す／消す（何も無い所の右クリックで、空の木に根を作る）。
    //         作りかけの木（子が足りない・キーが空）は持てるが保存はしない（ゲームが読めないので。上の行に理由が赤で出る）
    //   ・右（Editor/BTEditorDetails.cpp）：選んだノードの名前・設定値・Decorator（止め方・反対にする）・Service（間隔）を直す、
    //     上へ・下へ・消す。何も選んでいなければ、木の情報と Blackboard のキー（足す・名前・型・消す）
    //   ・Play 中に AI 仲間を選ぶと、その AI が今動かしているノードを黄色で光らせ、終わったノードの結果（成功・失敗・止められた）を出す
    //     （UE で PIE 中にデバッグする Actor を選ぶのと同じ）。右には Blackboard の今の値
    // activeWorld は、Play 中は Play 用の World（動いている AI 仲間を探す）。編集中は使わない
    void DrawBehaviorTreePanel(World& activeWorld, bool playing);

    // 木のファイルを選ぶ欄（AI-7c。Inspector の AllyComponent が使う）。value は名前（"Ally" → Data/AI/Ally.bt.json）か Data/AI/... のパス。
    // 一覧は Data/AI の *.bt.json（開いたときに探す）。allowEmpty なら「（既定の木）」＝空も選べる。
    // 右の「開く」で、その木を「Behavior Tree」ウィンドウに開く。値を変えたら true
    bool BehaviorTreeFileField(const char* label, std::string& value, bool allowEmpty);

} // namespace uel

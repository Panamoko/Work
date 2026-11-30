#pragma once

namespace uel {
    class World;

    // 「Behavior Tree」ウィンドウ（AI-7a。UE の Behavior Tree エディタに当たる。今は見るだけ。直すのは AI-7b）。
    //   ・上の行：木のファイル（Data/AI/*.bt.json）を選ぶ・読み直す・全体を表示。Play 中は「表示」で、どの AI 仲間の木を見るかを選ぶ
    //   ・左：キャンバス（Editor/NodeCanvas）に木を箱と線で描く。上から下へ、子は左から順に動く（左上の丸の数字が順番）。
    //         青い行＝Decorator、緑の行＝Service。箱の位置は木の形から自動で並べる（手で動かして保存するのは AI-7b）
    //   ・右：選んだノードの設定（読むだけ）。何も選んでいなければ、木の情報と Blackboard のキー
    //   ・Play 中に AI 仲間を選ぶと、その AI が今動かしているノードを黄色で光らせ、終わったノードの結果（成功・失敗・止められた）を出す
    //     （UE で PIE 中にデバッグする Actor を選ぶのと同じ）。右には Blackboard の今の値
    // activeWorld は、Play 中は Play 用の World（動いている AI 仲間を探す）。編集中は使わない
    void DrawBehaviorTreePanel(World& activeWorld, bool playing);

} // namespace uel

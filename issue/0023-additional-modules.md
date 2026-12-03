# 0023 その他の追加モジュール (G)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: 完了
進捗: 共通モジュール選択・段階/取消境界・承認分離の関連ホスト試験完了、後続0077〜0081

Tap Dance (0017) とTOTP/HOTP (0021) を先行。Combo、Macro、One Shot、Key Override、NKROは0060の決定に従い初期実装後へ分離。マウス・スクロールは対象外。

- [x] 任意モジュールを追加しても基本認証・既存機能を変更しない方針。
- [x] 後続5機能を個別起票し、モジュール選択・依存関係・処理段階を明示する共通境界とホスト試験を整備。
- [x] TapHold/DancePipelineの共通取消API、範囲外・重複・保留中入力・確定済み修飾/レイヤーの解放を検証。
- [x] 論理Actionと物理入力を分離し、SS44のローカル物理設定承認が遠隔イベント・Tap Dance出力から成立しないことをホスト検証。
- [x] Tap Dance非搭載・搭載の関連既存構成をCMake/CTestで回帰確認。

実行時設定形式の具体的な拡張は0017/0009/0024および後続0077〜0081で扱う。製品CTAP・通常物理承認の最終接続は0018/0019で継続する。必要性未確定の機能は親の完了条件に自動追加しない。

## 0060の確定方針（2026-12-03）

初期版はTap Dance（0017）と決定済み機能を優先する。本チケットの初期版完了条件は、後続機能の切り分け、ビルド時のモジュール選択・依存関係・処理段階の明示、認証経路の分離、設定変更/通信断/取消時の解放に必要な共通境界の整備と既存構成の回帰確認までとする。後続5機能の製品実装はマイルストーンIとし、本チケットおよび0014の初期版完了条件には含めない。

### 初期実装後の子チケット

- [0077 Combo](0077-combo-module.md)
- [0078 Macro](0078-macro-module.md)
- [0079 One Shot](0079-one-shot-module.md)
- [0080 Key Override](0080-key-override-module.md)
- [0081 NKRO](0081-nkro-module.md)

その他の機能は必要時に個別起票する。QMK/Vial全機能を再現しない。未選択モジュールはビルド対象外。未対応Vial設定はPC側原本/移行用データで保持し、未対応項目を黙って破棄しない。共通境界の実装・関連ホスト試験は完了。

## 実装・ローカル検証（2026-12-03）

- [392cbeb](https://github.com/hatolife/keycore/commit/392cbebe796b38fa5827841a71072bebaf0c5cab): CMakeの入力段階登録/検証、共通取消、通常入力/Dance/SS44回帰試験、開発者向け境界仕様。
- [aea0f2f](https://github.com/hatolife/keycore/commit/aea0f2ff3bab168ca9bcb35cb0e502d2d4b4fb64): 自己依存を明示拒否。
- [4392abc](https://github.com/hatolife/keycore/commit/4392abc3e5745704ceb2bc4bf1c0496e40000683): SS44の選択段階検査、Tap Danceと物理承認の同時構成試験。
- [a911988](https://github.com/hatolife/keycore/commit/a9119882051976836c12ffb574fbb5482860e3c7): 既存/追加SS44承認試験のMod-Tap依存宣言修正。

ローカル: `python3 tests/test_module_selection.py -v` 3/3（内部15構成、正常/異常選択・外部追加・不足/自己依存・逆順/競合）。取得した関連ソースのGit blob SHAを照合し、共通CMakeを利用する部分回帰用プロジェクトでGCC/Clang C++14・警告エラー化・ASan/UBSanを実行。Tap Dance非搭載各2/2（keyboard、ss44_local_capture）、搭載各4/4（上記＋dance_pipeline、ss44_dance_capture）、計12 CTest実行PASS。実際の全リポジトリをcloneできない環境のため全体CMake/CTest・ARM再生成・上流CTAP・実機は未実施。全体最終回帰・最新版生成は0022、製品統合は0017/0018/0019/0020、実機は0064で追跡する。追加モジュールは信頼済みC++コードであり悪意あるコードを隔離するものではない。

0023は0060で確定した初期版共通境界の範囲について完了とする。後続5機能は未着手のまま。

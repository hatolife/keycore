# 0079 One Shotモジュール（初期実装後）

親: [0089](0089-expansion.md)
状態: 完了
進捗: 選択式実装・Manager/KCH v2・Vial限定変換・ホスト評価完了。ロックは非採用、実機受入は0113。

関連: [0060](0060-keyboard-modules-choice.md)、[0009](0009-vial-import.md)、[0024](0024-local-management.md)

初期版の完了条件には含めない。未選択時はビルド対象外とする。

## 実装範囲・完了条件

- [x] One Shot Modifier/Layer、タイムアウト、Manager動的設定、Vial移行を実装する。複数回押下によるロックは候補とする。
- [x] 入力処理段階と依存関係を明示し、既存モジュールへの影響・非搭載構成・設定形式の互換性を評価する。
- [x] 複数修飾キー、消費順序、Tap/Hold・Tap Dance・Comboとの競合、取消・通信断・設定変更時の解除を検証する。
- [x] 論理アクションからFIDO/設定許可の物理承認を生成しない。未対応Vial設定は明示し、黙って破棄しない。
- [x] ローカルホスト試験、容量・遅延評価、必要なファームウェア生成を行う。実機検証は実装後に分離して追跡する。

具体的な上限・設定形式・処理順序は実装時に決定する。製品実装・試験は未実施。

## 2026-12-07 共通処理・生成の進捗

b54d005: OneShotBindingでレイヤーの一時解決と通常キーへの修飾合成、OneShotで予約・期限・取消を実装。複数修飾を合成、レイヤーは最後の指定。対象キー決定と押下解放のBinding保持はボード側の責務。既存レイヤー参照カウントを維持。SS44トリガー/Mod Tap/Tap Dance競合と動的設定・Vial・ARM/実機は未接続。

固定ソース836d2fcの取得ZIPと内側SHA256を照合し展開。4モジュール8ファイルおよびCMake・選択試験のblobはmain 38632cbの対象内容と一致。各モジュールGCC/Clang C++14 -Wall -Wextra -Werror -pedantic ASan/UBSan合格、Pythonモジュール選択6/6（選択構成の4実行テスト・NKRO含む）合格。Clang ASan/UBSan共通CTest 111/111、SS44 CTest 31/31（NKRO選択時）合格。SS44に新4モジュールの実入力処理を接続した試験ではない。今回の変更は新規共通処理と選択設定のみ。

## 2026-12-07 SS44入力統合

1c8e0a8: 最大8物理トリガー、期限1〜60000ms、修飾合成と一時レイヤーを通常非Dualキーの解決前に適用する。Dance/Combo/Macro/修飾のみの出力は予約を消費しない。通信断・承認開始で予約取消。Combo/Macroとの物理割当重複を拒否。信頼済み呼出し側の許可・全入力停止を必要とする。製品起動割当は未接続。

固定取得ソースと対象変更blobを照合しローカル試験。GCC/Clang C++14厳格警告・ASan/UBSanで単独/併用試験合格、Clang ASan/UBSan共通112/112、SS44 34/34合格。既定構成は変更しない。設定保存画像・Manager動的設定・Vial移行は未統合。

## 2026-12-07 全5入力拡張の評価ビルド

5046394: One Shot/Key Overrideの明示選択CMake・起動割当・生成スクリプトを追加。右ID30はOne Shot Shift（1000ms）、基本レイヤーのShift+H（ID29）をF15へ置換する。評価割当のみで通常版・保存画像・物理承認経路は変更しない。f1dd0ac: USB世代失効/FIDO承認開始でOne Shot予約を破棄し、押下中の重複イベントで再予約しない試験を追加。

固定ソース07436b6のZIP SHA256と内側チェックサム、9変更blob/モードを照合。Clang C++14厳格警告・ASan/UBSan SS44 CTest 34/34成功。追加修正後は変更2blob一致、Clang対象2/2・GCC対象4/4合格。シェル構文検査合格。実機未確認。

全5機能評価版の固定依存ARM生成 [47778463071](https://github.com/hatolife/keycore/actions/runs/47778463071) 成功。生成専用commit 07436b66ed50418fafcd3789e10bc9e06a357f07（main 5046394相当）、artifact 16041782452。ZIP SHA256 6e9e826c21ad504d90afd8d9e906aba3d6843c05f077a6f2b93371ef6b835da1、UF2 SHA256 81e55fb97875e0bbcfb26830250802c021b23c5f76620fd6e8a9b66922c5ba88 を照合。48KiB予約境界2831ブロックPASS。Flash payload 724736/999424B、静的RAM 228428/270336B（未配置41908B）。実行時ピーク、実USB・入力遅延、物理承認との同時動作は未評価。世代失効修正後の再生成 [47779058593](https://github.com/hatolife/keycore/actions/runs/47779058593) は要求済み、記録時点で成否未確定。Manager動的設定・設定画像・Vial移行は未接続。

## 2026-12-07 共通設定接続

cc23388/dacb960/344364d: KCIXの検証・SS44一括RAM適用/読戻し・C++/JS相互運用を追加。既定構成・固定評価割当・物理承認経路は変更しない。試験結果と可変長履歴候補は [0089](0089-expansion.md) を参照。製品のManager・永続化・Vial・実機は未完成。

## 2026-12-07 Vial入力拡張の限定移行

753313b/ef9354a: 全層共通のOSM/OSL、明示タイムアウト1〜60000ms、最大8トリガーを変換。無期限・レイヤー依存トリガー・混合左右修飾等は拒否。QMKのロック挙動は未対応。

GCC/Clang C++14 ASan/UBSanの実Codec相互運用、Python/JSバイト一致、Chromiumオフライン移行試験合格。実USB・実機は未検証。

2026-12-08: M4の管理上の親を[0089](0089-expansion.md)へ統一する。旧親[0023 その他の追加モジュール](0023-additional-modules.md)は先行作業・履歴として参照する。技術上の依存・完了条件・状態・試験結果は変更しない。

## 2026-12-08 完了判定

- a74f635: SS44の通常キー・複数修飾・Mod Tap短押し/長押し・一時レイヤー・連続押下・期限境界・設定変更拒否/解除・遠隔論理出力とローカル物理承認サンプルの分離を追加検証。GCC/Clang C++14厳格警告・ASan/UBSanで単体選択/全5入力拡張併用各2/2、計4/4 PASS。
- 46aea95: CLI/オフラインHTMLにone_shot_behavior_differencesを追加。ロック非対応、消費対象、合成と期限規則を明示し、既存の挙動差承認を維持。最新版固定ソースdd38fc0に並行更新された実Codec試験を反映してGCC/Clang各10/10、Chromium 5/5、モジュール選択/履歴互換2/2、Manager設定/完全設定/KCIX Node試験3/3 PASS。変更blob照合後にpush。固定ソースZIP SHA256 8922e2b7d693161b1fbe54cdfb982479cb420d6be9bcd8d46f726dc02d72876e、内側チェックサム確認済み。
- 容量: 既存の全入力拡張+可変長履歴+16/8KiBスタック計測評価ARM [47878452323](https://github.com/hatolife/keycore/actions/runs/47878452323) 成功（0050参照）。Flash 754944/999424B、ALLOC RAM 237312/270336B、ヒープアドレス範囲24828B。One Shot単独の増分ではない。今回の変更は試験・移行レポート・文書であり、One Shotのファームウェア実装は変更していない。最新の通常版ARM生成47991846084も成功したが、全入力拡張の最新版生成とは区別する。
- 遅延: x86-64 AMD EPYC 9V74/GCC C++14 -O2の局所マイクロベンチマーク、各200万回×5。基底LayerMap解決中央値4.12ns/op、予約なしInterpretExtensions解決8.32ns/op、トリガー押下/解放+一時解決17.38ns/op。ホストsizeof(OneShot)=12B、sizeof(InterpretExtensions)=1096B（Overrideも含む）。実USB/走査/IRQの遅延、ARM実行時資源はこの値で保証しない。
- 複数回押下によるロックは必須ではない候補仕様のため非採用。連続押下は期限更新のみ。無期限・未対応Vial設定・挙動差は明示する。通常版の既定構成は変更しない。製品全体の追加機能統合は[0101](0101-ss44-expansion-integration.md)、一般Vial追加移行は[0099](0099-vial-extended-import.md)で引き続き追跡する。
- 実機の受入・入力遅延・左右/USB切断・物理承認との共存・実行時資源および設定保存の実物確認は[0113](0113-m4-hardware-acceptance.md)へ移管する。0079のソフトウェア完了は実機合格・製品全体の完了を意味しない。

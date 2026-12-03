# 0016 左右分割通信 (E)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: 完了
進捗: 実装・ホスト試験・左右ARM生成完了、実機は0068

- [x] 可変キー数、全状態ビット列、CRC16、32bit要求番号、ストリーム再同期。
- [x] 未要求・重複・期限切れ応答の拒否、通信断時のキーキャンセル、時刻/要求番号周回。
- [x] GCC C++14 ASan/UBSan CTest 6/6 PASS。
- [x] スレーブの応答処理、送信バジェット、FIFO/物理送信完了の分離、タイムアウトと要求キャンセル。
- [x] 半二重PIO試作と送受信切替のモック検証。
- [x] PIOと接続可能な上位送受信タスク、master/slaveの独立Pico試作ターゲット。
- [x] 実SDK・pioasmによるコンパイル・左右UF2生成。
- 実機タイミング・波形調整: [0068](0068-split-hardware.md) に移管（未実施）。
- [x] SS44ボード定義への接続・左右UF2生成 (0019)。
- SS44実機確認: [0068](0068-split-hardware.md) に移管（未実施）。

フレーム: KS (2)、version (1)、kind (1)、sequence LE (4)、key count LE (2)、ceil(N/8) バイトのビット列、CRC16-CCITT-FALSE LE (2)。22キーでは15バイト。Pollのビット列と末尾余剰ビットは0。Stateは要求番号をエコーする。マスターは1要求のみ待つ。リンクに認証イベントを含めない。CRCは伝送誤り検出のみで悪意ある通信相手の認証ではない。起動時の遅延フレーム排除や実際の通信間隔はボード側で検証する。

## 非ブロッキング送受信

transport.hpp を追加。GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSanで新規 split_transport 試験は各1/1 PASS。既存全体の回帰は別途。返信期限はPoll開始からの全体期限で、送信期限より長く設定する。tickを先に呼び、送信中断時はドライバーがFIFO/シフトレジスタを停止してから受信へ戻す。物理PIO処理は未接続。

## RP2040 PIO試作

platform/rp2040/half_duplex.pio と pio_half_duplex.hpp。8N1、Lowのみ駆動する単線オープンドレイン。最終バイトの9ビット目を終了フラグとして使い、Stop bit完了後のIRQで物理送信完了を通知。受信フレーミング異常/受信FIFO停止時にFaultを通知し受信状態を再初期化する。SMと関連IRQフラグを専有し、単一コアから操作する。GCC/Clang C++14 -Wall -Wextra -Werror ASan/UBSan モック各1/1 PASS。Pico SDK 2.1.1のAPI宣言と実装を確認済みだがARM・PIOアセンブルは未実行。SS44実際の信号波形・必要なプルアップ・ボーレートは未確認。上位は送信権、返信前待ち時間、受信Fault時のパーサ破棄、期限切れ時のabortを保証する。既存QMKのPIOバイナリをコピーしていない。

## 上位通信接続

bus.hpp に、有限バイト予算・返信前待ち時間・期限切れabort・フレーミング異常時の保留破棄を実装。GCC/Clang C++14 ASan/UBSanの新規モック試験各1/1 PASS（実時間の波形試験ではない）。examples/pico-split はPico 1 GP6を利用した独立master/slave UF2生成ターゲット。実機ビルドは次の生成要求で確認。SS44本体への組み込みは別作業。

[run 46707665830](https://github.com/hatolife/keycore/actions/runs/46707665830) 全5種UF2生成成功。Pico SDK 2.1.1実コードでPIOアセンブル・ARMリンク成功。master SHA256 07cc3296f2271653c19e9ea5523a05e5f43135f7a437f9007e351450e157205c、slave SHA256 3617843275b076dce487ee30793dfa4d51acaea5e69d3ddf177377cd8b23b370。生成確認のみでバイナリ保存は省略。SS44実機には未接続。

SS44外部プロジェクトへの接続と固定版左右UF2生成も成功 (0019, run 46710025169)。単線の電気特性は未確認。

## 実機検証分離（2026-12-03）

実機タイミング・波形調整・SS44実機確認は [0068](0068-split-hardware.md) に移管。実装・既実施のホスト試験・生成を完了とする。実機合格を意味しない。全体回帰は0022。

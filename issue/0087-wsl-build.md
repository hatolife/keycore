# 0087 WSLビルド環境構築と一括UF2生成

状態: 作業中
進捗: 基本4構成手動生成済み、basic5/all13 UF2の集約模擬試験2/2合格。実WSL一括生成待ち。

## 完了条件

- WSL環境構築手順と一括ビルドスクリプトをリポジトリへ登録する。
- CMake 4とGCC 15の互換性対策を固定上流ソースの変更なしで再現する。
- 基本4構成の実ビルド結果と一括スクリプトの検証状況を区別して記録する。
- READMEから手順書へ移動できるようにする。

## 作業結果（2026-12-06）

- [WSL構築手順](../docs/build-wsl.md) と [一括ビルド](../scripts/build-wsl.sh) を登録。READMEから参照可能。
- CMake 4の互換ポリシーとpioasmのみの `-include cstdint` を指定し、固定上流は変更しない。
- 利用者のUbuntu 26.04 WSL、KeyCore `d79f7cbd2384029814005db0f44592e75df11568` でPico minimal/integrated、SS44 master/slaveの手動生成とSHA-256算出を確認した。
- 一括shの構文検査とヘルプ表示を確認した。前回作成時の模擬実行は実ビルドではない。
- 残作業: 一括shの実WSL実行、追加構成の生成確認。ホスト回帰・実機試験は別工程。

## 2026-12-08 0007連携

新規Pico通常キー承認評価構成をallへ追加し、独立名称でUF2を集約する。basicの既定構成は維持。呼び出し元の通常キー承認・RAM/スタック評価フラグは引き継がない。実WSL・ARM生成は未実施。

実際のbuild-wsl.shを固定ソース9cbfa6bから取得し、CMake/ARM/依存取得だけを模擬するローカル試験2/2 PASS。basicの5ファイル、allの13ファイルの集約・SHA256・新評価版の区別、継承環境変数リセット、失敗時のlatest維持、setup時のlatest維持を検証。test-local.shへ登録。模擬UF2は実機ファームウェアではなく、実WSL・ARM生成は未実施。

## 2026-12-08 次回実WSL受入

Pico6構成・SS44初期共通UF2の固定依存ARM生成と照合は0022で完了。これは利用者環境のbuild-wsl.sh basic/all実行とは別の結果である。次は既存のWSL作業ツリーでmainの変更を取得後、docs/build-wsl.mdの手順に従い `sh scripts/build-wsl.sh basic` および `sh scripts/build-wsl.sh all` を実行し、終了コード、生成対象数、SHA256SUMS、latestと実行時commitを記録する。現環境からWSL実行はできないため未確認とする。

Linuxで一括生成を再現する生成専用workflow `.github/workflows/build-wsl-uf2.yml` を追加。通常pushでは起動せず、明示生成要求で `build-wsl.sh all` を実行し、集約UF2・SHA256・revisionを保存する。テストはActionsへ移さない。実WSL環境の確認は別に残す。

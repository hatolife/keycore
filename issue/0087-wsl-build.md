# 0087 WSLビルド環境構築と一括UF2生成

状態: 完了
進捗: 残作業を0103（M3残作業）へ移管し管理上完了。未実施・未合格の受入条件は移管先で継続。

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

### 2026-12-08 Linux一括実ARM生成成功

[run 47963316869](https://github.com/hatolife/keycore/actions/runs/47963316869) はUbuntu 24.04上で `sh scripts/build-wsl.sh --install-deps --jobs 2 all` を実行し成功。生成commit `14eac31b2cb38e95e8eee324700a653f61563512`（main `f7f68d73ab7d3b7d4339a46d14f993b802bd1570`）。[artifact 16124264619](https://github.com/hatolife/keycore/actions/runs/47963316869/artifacts/16124264619)、ZIP SHA256 `bd69bb1272c34157d140e814cc23068d83446c19ae55a3dd158346044e4899ef`。

取得後、13/13 UF2のSHA256、RP2040 family ID、各ブロックのマジック・連続番号・総数、生成元パス13件、コミットと空のworktree-statusを照合した。予約領域検査はreserved 1865、split-v2 1865、history48 2257、initial-unified 2912ブロックPASS。生成専用workflowでホスト試験は実施していない。既存のbasic5/all13模擬試験と利用者のWSL基本4構成の手動生成実績を維持する。

これで一括スクリプトのLinux実ビルド・集約経路は検証済み。Ubuntu 26.04 WSLでの一括実行は未実施であり、環境固有の受入のみ残る。実機試験や評価版の製品有効化を意味しない。

### 2026-12-08 環境受入記録の自動化

`scripts/check-initial-environment.sh` によりOriginと実WSL basic/allの終了コード・ログ・commit・worktree状態・UF2全ハッシュを独立記録する。7件の模擬試験に合格（非WSLのBLOCKED、Origin失敗後もWSL継続、Origin成功、basic失敗によるall停止、ハッシュ破損、一覧欠落、旧latest再利用拒否）。`test-local.sh` に登録。実WSLおよび実ブラウザOriginの成功は未確認であり、状態は作業中を維持する。

受入スクリプトの実環境動作確認: 以前取得した固定ソース1cf57d0相当のローカルアーカイブにOrigin個別診断版（blob 6d6c84e7c0dc6cf72e8f44862efe327c9598fd06）と受入スクリプト（blob 519534a02da3163ade6a0f61e87309f040b1498a）を反映し、Git記録は独立したローカル試験用リポジトリとして実行した。mainの完全チェックアウトではない。実CMake構成・Manager試験バイナリ生成成功後、ChromiumのOriginナビゲーションはERR_BLOCKED_BY_ADMINISTRATOR。results.tsvはmanager-origin FAIL 1、wsl-basic BLOCKED 1、wsl-all BLOCKED 1、一括終了コード1を記録。ポリシー変更・実機操作なし。受入の成功は未確認。

## 2026-12-08 残作業の移管による完了（利用者指示）

本チケットの残作業・全未達条件・未実施試験の担当を[0103](0103-wsl-acceptance.md)（M4）へ移管した。これにより旧票は管理上完了とする。上記の未完了チェック・状態記録は移管時点の履歴として保持し、合格に変更しない。新規試験・製品有効化を行ったものではない。以後の実績・不具合・受入結果は移管先へ記録する。

2026-12-08 所属再整理: 移管先はM4からM3残作業の管理親[0112](0112-m3-remaining.md)配下に変更した。旧票の完了状態、試験履歴、移管した条件は維持する。

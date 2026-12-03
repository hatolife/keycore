# 0051 リポジトリ構成整理とSS44の移管

状態: 完了
進捗: 移管・外部CMake・ホスト試験・ARM生成確認完了、旧ブランチ保持

目的: SS44のKeyCore版をSS44リポジトリからKeyCoreリポジトリへ移し、共通実装と個別キーボードを単一リポジトリで管理する。共通フレームワークの独立性・外部利用可能性は維持する。

## 予定構成

```text
/
├── keycore/             共通ファームウェア
├── keyboards/
│   └── ss44/            SS44のKeyCore版ボード定義・実装・試験
├── .github/             リポジトリ共通workflow
├── issue/               リポジトリ共通チケット
├── AGENTS.md
└── README.md
```

共通管理・生成スクリプト・ホスト試験・PC側ツール・Configuratorはルートの既存配置に維持する。共通ファームウェアのCMakeとソースをkeycore/へ移動し、既存のルートCMakeは外部利用と共通ホスト試験の入口として維持する。

## 作業・完了条件

- [x] SS44 keycore-previewの最新の移行対象とコミットを固定し、対象ファイル・由来・ライセンス・個人設定の非混入を確認する。SS44の既存Vial版・基板・mainは移動も変更もしない。
- [x] 現行KeyCoreの共通実装をkeycore/、SS44版をkeyboards/ss44/に配置する。共通実装からSS44への逆依存を禁止し、外部プロジェクトのCMake利用を引き続き検証する。
- [x] CMake、ステージング、固定上流パス、テスト、文書リンク、workflowを新配置へ対応させる。SS44ビルドは同一リポジトリのコミットで再現できるようにし、別リポジトリのkeycore-preview checkoutを不要にする。
- [x] 移動前後のホスト試験とUF2/ELF生成・サイズ・予約領域検査を比較する。Actionsは生成専用とし、実機未検証は区別する。
- [x] 移行元のコミットと対応を記録し、移行先の保存と再現性確認後に旧keycore-previewの扱いを決定する。旧ブランチ削除は明示承認まで行わない。

今後のSS44固有の変更は原則KeyCore側へ集約する。次回のSS44固有実装を進める前に移管を優先し、移管前の旧ブランチへの新規実装は行わない。現在進行中の生成結果・過去のコミットへの参照は維持する。今回は起票のみで、ディレクトリ移動・ブランチ削除・workflow変更は行わない。

## 移管記録（2026-12-03）

- 移管元: hatolife/ss44 `keycore-preview` の `5e5829116b78734698ccb1a41c78143eaec07e7c` (`firmware/keycore/`)。
- 対象37ファイルを `keyboards/ss44/` に取り込み、移管前後の全ファイルのblob SHA・modeの一致を確認した。公開既定配列のGPL-2.0-or-later表記を保持。個人設定ファイル・基板・既存Vial版は対象外。ソースのキーワード検査を行ったが、全依存のライセンス判断は0062に残す。
- 元リポジトリ・旧ブランチは変更しない。次にCMake既定パス・生成workflow・ローカル試験を接続し、その後共通実装の配置を整理する。ホスト・ARM・実機検証は未実施。

## 同一リポジトリ接続

- SS44 host/slave CMakeの既定KEYCORE_ROOTを同一リポジトリに変更。明示指定は維持。
- 通常/実験RAM版の生成workflowから旧SS44 checkoutを除去し、同一コミットの `keyboards/ss44` を使用。通常版の生成情報にはSS44 subtree SHAを記録する。
- ローカル一括回帰のC++試験にSS44独立CMakeビルドを追加（GCC/Clang・サニタイザ構成にも適用）。
- 共通側の物理ディレクトリ移動と移管後のホスト・ARM検証は未実施。

## 共通ファームウェアの配置

- `auth/`, `examples/`, `include/`, `modules/`, `platform/` を `keycore/` 配下へ移動し、共通ターゲット定義も同ディレクトリのCMakeへ分離した。ルートのCMakeは従来の `add_subdirectory` 利用と共通ホスト試験の入口として残す。
- ステージングに渡すKEYCORE_ROOT、関連ホスト試験、Pico split生成経路を更新。SS44のCMakeは旧チェックアウトルートの明示指定も解決する。
- 旧SS44の実装ブランチは削除・変更しない。移管後のCMake実行・ARM生成・サイズ比較は未実施のためチケットは作業中。

ローカル試験環境への取得用に、追跡済み公開ソースのみを固定コミットからアーカイブ化する生成専用workflowを追加。Actionsでは試験を実施せず、UF2の配布は行わない。取得・照合・試験結果は別途記録する。

## キーボードの管理方針

SS44の位置付けは本家のサンプル・参照実装とし、利用者はFork側の `keyboards/` で固有の定義を管理する。詳細は子チケット [0075](0075-keyboard-repository-policy.md) に記録する。移管後検証の完了条件は変更しない。

## 移管完了確認（2026-12-03）

- 生成対象コミット `1eb32285fa75b8faabf6e899d2657503ca05dd2d`。ソースアーカイブSHA256確認後、ローカルで共通CTest 30/30、SS44 9/9を通常・GCC/Clang ASan/UBSan各構成で成功。Python 121件、Configurator 2件、オンライン6件成功。一括allは時間制限に達したため個別実行で補完。外部CMakeのルート・keycore/指定とも独立consumerビルド成功。
- [SS44通常/予約/v2/slave](https://github.com/hatolife/keycore/actions/runs/47013090912)、[SS44実験RAM](https://github.com/hatolife/keycore/actions/runs/47013090907)、[Pico基本](https://github.com/hatolife/keycore/actions/runs/47013090958)、[Pico実験書込み](https://github.com/hatolife/keycore/actions/runs/47013091029) の生成成功。SS44の旧版比較でFlash span/静的RAMは通常・予約・v2が476160/96888、slaveが15104/1908、実験RAMが477184/97252 bytesで一致。slave SHA256も一致、masterのハッシュは異なるためバイナリ同一とは扱わない。予約領域検査成功。
- 旧keycore-previewは保持し変更しない。移管元の公開既定配列表記を保持、全依存ライセンス判断は0062。実機は0064配下で追跡し、未実施。生成のみで配布・実機書込み・Actions上の試験は行っていない。

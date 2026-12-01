# 0003 認証単体 UF2 の生成

状態: 準備済み・未実行
対象: A03/A04

## 完了条件
- [x] 手動実行専用の生成物ビルドを用意する。
- [ ] Pico 1 の標準版・FIDO 中心版を生成し、取得版とチェックサムを添付する。
- [x] ローカルでスクリプトの事前検査を行う。
- [ ] 実際のビルドログ・成果物を確認する。

## 実施内容

- .github/workflows/build-uf2.yml を追加。workflow_dispatch のみ。push/PR/定期実行なし。
- 版固定した上流ソース、picotool、ARM GCC を用いて標準版と最小構成をビルドする。
- UF2、ソース版情報、SHA256SUMS を 7 日間保持する。テスト・リリース公開は実行しない。

## ローカル検証

- 全 4 シェルファイルの sh -n: PASS
- build-auth の不正モード、PICO_FIDO_DIR 未指定、PICO_SDK_PATH 未指定の拒否: PASS
- PyYAML BaseLoader による YAML 構造確認、手動起動のみ、読み取り権限、CTest なし、run ブロックの bash -n: PASS
- ARM GCC なし、GitHub DNS 解決不可。ビルド未実施。
- 利用可能な GitHub API 接続には workflow_dispatch 実行操作がないため、実際の生成は未実行。

## 再開地点

Actions の Build Pico 1 UF2 を手動実行し、成功ログと artifact を確認する。実機試験は別途行う。

## 追加作業

minimal に物理承認強制とFIDO HID限定を追加。integrated でKeyboard HIDを追加。固定版・作業ツリー検証後に別ディレクトリでビルドする。スクリプト構文・不正モード・環境変数検査成功。3種類のUF2生成は未実行。baseline は上流比較専用。

## GitHub連携からの明示的生成要求

workflow_dispatch APIが提供されないため、artifact-build ブランチかつ .ci/build-request.txt 変更時だけ生成を起動できるようにした。通常 main push・PR・定期起動はなし。生成確認では公開 artifact を保存しない。テストはローカルのみ。YAML構造・全runのbash -n検査 PASS。

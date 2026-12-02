# 0003 認証単体 UF2 の生成

状態: 完了
進捗: 生成確認完了
対象: A03/A04

## 完了条件
- [x] 手動実行専用の生成物ビルドを用意する。
- [x] Pico 1 の標準版・FIDO 中心版・統合版を生成し、チェックサムを記録する。
- [x] ローカルでスクリプトの事前検査を行う。
- [x] ビルドログの成功・UF2生成とハッシュを確認（バイナリ保存なし）。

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

## 2026-12-01 ビルド結果

[run 46595154279](https://github.com/hatolife/keycore/actions/runs/46595154279) / a6043f35396bdfb38483aed403ab0a93ee8be3ba。全3版の ARM リンク・UF2生成に成功。artifact upload は予定通り skipped。

```
edeaf91d2e994e41e4c4e8b22aaad6e8afc0ce0e35a7372800e290cd572022a1  keycore-pico-baseline.uf2
58f6ebb60344d4578f693c83bd0c607e129904ae66e062ea6d19299676c9f629  keycore-pico-integrated.uf2
0dee1d3a5bd2038027a10b26c41144a7ef716600207885517c7248f6ae026ea3  keycore-pico-minimal.uf2
```

実機未確認、認証試験未実施。上記はログに記録されたハッシュであり、バイナリ自体を取得したわけではない。

2回目の生成確認 [46597534416](https://github.com/hatolife/keycore/actions/runs/46597534416): baseline/minimal/integrated 全成功。設定HID追加版の統合SHA256は0010に記録。バイナリ保存なし。

[run 46707665830](https://github.com/hatolife/keycore/actions/runs/46707665830): baseline/minimal/integrated、および独立Pico split master/slaveの全5UF2生成成功。バイナリ公開保存なし。試験は実行しない。

[run 46963893106](https://github.com/hatolife/keycore/actions/runs/46963893106) Pico 5種成功。一括設定を含む統合版とUF2/ELFサイズ初回実測。詳細は0029。後続のUSB世代管理は未含有。

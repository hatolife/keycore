# RP2350のスタック予約と下限検査

[0133](../issue/0133-rp2350-stack-guards.md) の記録。通常の無署名評価版と、TrustZoneで分離する試験ではアドレスの用途が異なります。実機試験や機密機能の製品有効化は行っていません。

## 通常の認証評価版

対象は [Pico 2](../issue/0120-pico2-evaluation.md) と [SSS44左](sss44-auth.md) の認証を含む4構成です。SSS44の入力専用構成、RP2040の予約、Flash配置は変更しません。[FG16の発注・通電の停止条件](fg16-j1.md) を維持します。

| 領域 | 先頭 | 末尾の次 | 予約 |
|---|---|---|---:|
| 静的データとヒープ | 0x20000000 | 0x2007a000 | 488 KiB |
| core1のスタック | 0x2007a000 | 0x2007e000 | 16 KiB |
| core0のスタック | 0x2007e000 | 0x20082000 | 16 KiB |

従来のPico 2 minimalではcore0の予約は8 KiBで、起動時にMSPLIMを0にする命令だけが残っていました。今回は主RAM末尾24 KiBとscratchの8 KiBを両コアのスタックに使い、固定SDKの `PICO_USE_STACK_GUARDS=1` を有効にします。スクラッチの初期値やヒープとの重複をリンク時に拒否します。

- [ELFとUF2の照合](../scripts/check_pico2.py) に加え、[下限の検査](../scripts/rp2350_stack.py) で起動コード、Newlib、マルチコアと下限設定関数のコンパイル条件を確認します。MSPLIMへの設定命令、リセット後の初期化先、両コアの下限引数、core1の開始スタック、トランポリン、各コアの初期化との順序を検査します。固定SDKとArm GNU 14.2.1で確認した命令列に依存するため、ツール更新時は再照合します。
- SDKはcore0の初期化とcore1への引渡し後に各下限を設定します。リセットから設定までの短い期間、他のスタック、配列の範囲外書込み、別コアや周辺機器による書込みを保護するものではありません。CPUが下限に達した時の秘密消去や安全な再起動も別の要件です。
- [0129](assertion-authority.md)、[0131](vault-relay.md)、[0132](credential-creation.md) などの隔離試験で8 KiBを超えた実測値を踏まえて予約を広げています。これらの保護側コードと通常版の同時動作は未確認です。単一フレームの検査しきい値は引き続き8,192 B未満です。

## 再現と測定

固定した上流一式とArm GNU 14.2.1、picotool 2.1.1を使用します。生成時に各コマンドが示す `verified` の親を `EVALUATION` に指定します。下限の実行試験にはQEMU 10.0.13、更新試験には従来の [更新検証用依存](rp2350-security.md) が必要です。

```sh
export SOURCE_DATE_EPOCH=1798570362
sh scripts/build-pico2.sh minimal
sh scripts/build-pico2.sh integrated
sh scripts/build-sss44-auth.sh
sh scripts/build-sss44-ram.sh
sh scripts/test-rp2350-stack.sh "$EVALUATION"
sh scripts/test-pico2-update.sh --run-arm "$EVALUATION"
```

| 構成 | 通常のFlashページ合計 | ヒープのアドレス幅 | UF2のSHA-256先頭12桁 |
|---|---:|---:|---|
| Pico 2 minimal | 403,968 B | 404,752 B | `4a99042ef96c` |
| Pico 2 integrated | 410,624 B | 394,408 B | `70550d795031` |
| SSS44左・認証 | 395,520 B | 395,800 B | `ec9b53774143` |
| SSS44左・RAM編集 | 454,400 B | 386,308 B | `6ca8774aca9c` |

各2回の新規ビルドでELF、UF2、両レポート、シンボル表と評価情報が一致しました。通常ページの合計からE10用の特別な先頭ブロックを除いています。全構成でGCCが報告した最大単一フレームは6,784 B、上限不明の動的フレームは0でした。ヒープのアドレス幅から使用中の割当や断片化を差し引いていません。

[AN505の試験器](../tests/arm_stack/stage.py) は各構成でシンボル欠落や重複、命令・定数変更の51通りを拒否します。ELFとUF2の内容を照合してSDKの初期化関数を抽出し、命令と相対位置を保ったまま、スタックのアドレス定数4個をAN505の32 KiBへ移します。core1用の引数を積む関数とトランポリンも実行します。ROMとFIFOによる別コアの起動、SDKの後続初期化を試験器で置き換え、同じM33上で個別に実行します。両経路で下限レジスタを読み戻し、SPが下限と等しい場合と、超過時のUsageFault（CFSRのSTKOFだけがセット）を確認しました。実機の同時実行、最低余裕、割込み・例外・再起動経路は[0121](../issue/0121-m5-hardware-acceptance.md)で未検証です。

## TrustZoneで分離する試験

[0093の起動判定](rp2350-security.md#fg16-a4の初回引渡しの検査)ではcore1を停止し、保護側のMSPに16 KiB、通常側のMSPに8 KiBを割り当てます。初回に両CONTROLが0で、両下限と初期MSPが一致する必要があります。保護側は8 B整列で14 KiB以上を残すという評価条件を置きました。下限から14 KiBまでの範囲はサービスの書込み高水位に設けた暫定上限と同じです。初期化中のフレームは検査時点で2 KiB以内に制限します。この値には未計測の例外や同時動作の最悪値を含めていません。

```sh
sh scripts/test-cmse.sh "$EVALUATION"
sh scripts/check-fg16-arm.sh "$EVALUATION" --run-scp03
sh scripts/test-vault-tls-arm.sh --relay
sh scripts/test-vault-tls-arm.sh --concurrent
```

[認証の依存関係](credential-creation.md)と[保管庫の依存関係](vault-relay.md)をそれぞれ設定します。AN505では物理RAMに合わせて位置を変更します。初回の保護設定は鍵やTLSのテスト本体へ入る前に行います。試験中に浮動小数点レジスタを使うとCONTROL_NSのFPCAが1になる場合がありました。このため、起動直後に両CONTROLが0であることを検査し、試験中の再確認ではFPCAと保護側のSFPAを区別します。実機向けの初回判定条件は維持します。

- [分離試験](../tests/arm_stack/split.cpp)はSG経由の往復、両側の下限到達と超過、片側ずつMSPLIMを消した設定、保護側の残量不足を検査します。超過時にはそれぞれのUsageFaultでSTKOFだけが立ち、下限直前の番兵が保持されることを確認します。例外後は終了し、処理を再開しません。
- [保管庫の3接続](vault-relay.md)では保護側8,840 B、通常側1,140 B、単一接続では保護側7,736 B、通常側1,108 Bの書込みを観測しました。保存先との通信は認証用の先頭1 KiBを避けます。試験中は番兵で確認します。
- 模擬SE050の固定入力、[署名要求](assertion-authority.md)、[登録から認証](credential-creation.md)の保護側の最大観測値はそれぞれ9,568 B、9,344 B、9,360 Bです。試験器の初期化を分離したため、以前の試験とはリンクとスタックフレームが変わっています。認証の通常側は8 KiBの下限を強制していますが、書込み高水位は未計測です。

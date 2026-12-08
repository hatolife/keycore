# 0081 NKROモジュール（初期実装後）

親: [0023 その他の追加モジュール](0023-additional-modules.md)
状態: 完了
進捗: 選択式NKRO/Boot実装・ホスト試験・固定依存ARM/UF2照合完了。実機0065/0066/0073、最終回帰0022。

関連: [0060](0060-keyboard-modules-choice.md)、[0009](0009-vial-import.md)、[0024](0024-local-management.md)

初期版の完了条件には含めない。未選択時はビルド対象外とする。

## 実装範囲・完了条件

- [ ] 既存6KROを維持した上でNKROの選択を可能とし、Report/Boot Protocol互換を確保する。
- [ ] 入力処理段階と依存関係を明示し、既存モジュールへの影響・非搭載構成・設定形式の互換性を評価する。
- [ ] HID記述子、プロトコル切替、修飾キー、押下/解放、通信断・再接続、OS/BIOS互換性、複合USBのFIDO動作を検証する。
- [ ] 論理アクションからFIDO/設定許可の物理承認を生成しない。未対応Vial設定は明示し、黙って破棄しない。
- [ ] ローカルホスト試験、容量・遅延評価、必要なファームウェア生成を行う。実機検証は実装後に分離して追跡する。

具体的な上限・設定形式・処理順序は実装時に決定する。製品実装・試験は未実施。

## 2026-12-07 NKRO選択式統合評価版

7a961f5/de1e8af/51c9def: 既存Hidの参照カウントを共有しUsage 0x04〜0xdfの220bitと8bit修飾から29Bレポートを生成。Boot 8Bでは既存6KROのロールオーバーを維持する。NKROキューの形式切替では未送信履歴を破棄し現用状態を再送する。記述子はC/C++で共用、Report IDなし、LED出力1B、キーボードEP32B。GET_REPORTはキーボード入力のみ対応、FIDO/設定HID入口は既存経路を維持。SS44 Masterの出力にのみ接続し物理承認の入力源は変更しない。既定は6KROのまま。`KEYCORE_SS44_NKRO_PREVIEW=1 sh scripts/build-ss44-initial.sh` で独立したunified-nkro成果物を生成する。実験乱数構成との組合せは拒否する。

固定ソース49deb242のアーカイブと変更ファイルのblob SHA照合済み。GCC/Clang C++14 ASan/UBSanの共通NKRO試験、記述子の入出力ビット長、選択/非選択と依存検査、重複キー/修飾、キュー溢れ、Boot切替・再送に合格。SS44の左右4+4キー・取消・解放を含むClang ASan/UBSan CTest 31/31（従来30件は従来構成、新規1件のみNKRO選択）成功。Pythonモジュール選択5/5・ステージ2/2、固定上流の隔離コピーに通常設定HIDとNCMの両方でステージ成功。ARM生成・実USB/OS/BIOS・実FIDO同時動作・実レポート遅延は未確認。NKRO版は試験専用とする。

## 2026-12-07 共通処理・生成の進捗

NKRO固定依存ARM生成 [47729806405](https://github.com/hatolife/KeyCore/actions/runs/47729806405) 成功。生成専用commit 836d2fc8b7beb2a393df7c8dccfba1c4c5bd3146（main 479cd4d相当）、artifact 16021311644、ZIP SHA256 5674a7b827c2c9af2be2232b80cd82ee8e5847a0544d7b2d637116d7921f4383、UF2 SHA256 34cbc6647b97d0803ff9a1cd506e40ee4a15c7101d352f03a0625fac4f86799f を照合。48KiB予約領域2771ブロックPASS。Flash payload 709376/999424B、静的RAM 225988/270336B（未配置44348B）。実行時ピーク・実USB、OS/BIOS、FIDO同時動作は未確認。既定6KROを維持。

## 2026-12-08 完了範囲・残作業の整理

選択式SS44 NKRO評価構成の実装・ホスト試験・必要生成を完了とする。2026-12-07の共通NKRO試験、SS44 Clang ASan/UBSan 31/31、モジュール選択/ステージ試験、run 47729806405のUF2/SHA256/予約境界確認を根拠とする。既定6KROと評価版の区別を維持する。

- [ ] 実USB、Report/Boot切替、OS/BIOS互換性、入力遅延・再接続は[0065](0065-keyboard-hardware.md)。
- [ ] FIDO/設定通信との同時動作は[0066](0066-composite-hardware.md)。
- [ ] 実行時RAM/長時間負荷は[0073](0073-runtime-memory-hardware.md)。最新全体回帰は[0022](0022-pre-hardware-validation.md)、未対応Vial変換は[0009](0009-vial-import.md)。

実機検証は未実施で、NKRO評価版の通常製品への既定化は行わない。

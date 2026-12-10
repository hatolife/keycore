# 0118 USB経由のBOOTSEL切替

状態: 完了
進捗: 実装・ホスト試験・3構成のUF2生成と照合が完了。実機確認は0119に移管。

## 完了条件

- [x] KeyCoreの明示構成で、picotool互換のUSBリセットインターフェースを提供する。
- [x] FIDO物理承認、設定許可、既定構成から分離する。
- [x] ホストで正規要求、異常要求、USBリセットによる保留解除、認証・フラッシュ処理中の拒否を確認する。
- [x] Pico 1のminimal/integratedとWaveshare RP2350-ZeroのminimalのUF2を生成する。

## 作業内容と試験

- 独立したUSBクラスインターフェースで `picotool reboot -u -f` を受け付ける。認証とフラッシュが待機中で、USBステータス段階が完了した場合だけ、上流のRAM消去付きBOOTSEL再起動を呼ぶ。
- 固定Pico Fidoにminimal/integrated/既定minimalのステージングを適用し、既定minimalのUSBディスクリプタが不変であることを確認した。
- Cホスト試験はGCCとClangで確認。UF2検査はRP2040に加え、RP2350のARM Secure familyおよびE10対策の先頭ブロックを検証した。
- Pico Fidoの固定版ホスト単体試験5件が成功した。GitHubのソースアーカイブを展開したローカル検証用コピーでは共通CTest 139件が成功した。
- 初回ARM生成のプロトタイプ宣言漏れを修正し、[生成run 48676092954](https://github.com/hatolife/keycore/actions/runs/48676092954) で3構成を生成した。[成果物](https://github.com/hatolife/keycore/actions/runs/48676092954/artifacts/16469562416) のZIPとUF2全件のSHA-256を照合した。ローカル展開先は `build/usb-bootsel-0118/`。
- Flash占有はPico 1のminimal 447,744バイト、integrated 454,656バイト、RP2350-Zeroのminimal 415,488バイトで、各構成の予算内。
- 既定は無効。開発構成のUF2の書込み・USB列挙・認証動作の結果は [0119](0119-usb-bootsel-hardware.md) に記録する。実機は未実施。

# 0041 上流共有mutexを利用するRP2040 Flashポート試作 (D)

親: [0015 設定の二重スロット永続化](0015-keymap-journal.md)
状態: 完了
進捗: 共有mutexポート・予約版ステージング・模擬試験完了

- [x] 上流low_flash.cの共有mutexを利用するCポートを試作し、認証キャッシュ・core 1状態・予約境界を確認する。
- [x] 排他・割込み停止・消去/ページ書込み・異常時の停止をホスト模擬試験で検証する。
- [x] 固定版上流への接続方法と初期制約を明記する。製品ビルドの既定では有効化しない。

実機上のポート、実ARM生成、設定保存タスクへの接続とUSB転送完了判定は親0015の残作業。起動直後やcard_exit後のcore 1状態を推測して書き込まない。

## 実装結果

auth/flash/reserved_port.inc は固定版上流low_flash.cに取り込むC実装。既存mtx_flashをtry enterし、実容量・リンカー/認証領域、認証キャッシュの空き、USB側の認証コンテキスト・busy・両キュー、core1のlockout victim初期化を検査してから100ms上限のlockoutを要求する。成功後にキャッシュ・認証状態を再確認する。認証終了直後や起動直後を停止済みとは仮定しない。START/ENDタイムアウトは通常処理へ戻らないpanic経路とし、再起動まで再試行しない。SDKのタイムアウトで遅延応答が残り得るため。実機panic動作は未評価。is_busy/キュー空きだけで認証完全停止を証明するものではなく、実際のlockout成功を必須とする。core0外側タスク専用でISR、USB callback、再入は禁止。USBの転送完了や物理承認はこのポートでは判定しない。

予約領域・セクター跨ぎ・実配置を毎回検査し、SRAMバッファ限定、消去済みページのみprogram、整列したSRAMバッファを使用。SDKの物理消去/書込み中だけcore0 IRQを停止する。読み戻しは0040のReservedFlash側。C++アダプターも追加。

scripts/attach-reserved-port.py は既存prepare-firmware.pyによる統合ステージへ明示適用する試作用。固定版low_flash.cのblob SHAとUSBアンカーを確認し、.gitのあるチェックアウト・変更済みlow_flash.c・重複追加を拒否。予約版Pico 1に限定し外部ボードを拒否。通常build-auth.shからは呼ばない。保存タスクへの接続なし。実ARM生成は未実施。上流のライセンス条件は既存002/0012等の確認を継続する。

Linuxの匿名メモリによるXIP/SRAM模擬でC11 GCC/Clang -O2 ASan/UBSan各3実行（通常、START/ENDタイムアウトの模擬panic終了コード77）、C++14アダプター構文検査各1成功。再現: sh scripts/test-reserved-port-host.sh。固定版上流アーカイブのlow_flash.c/usb.c blob SHAを照合し、PICO_FIDO_DIRを指定したtests/test_attach_reserved_port.py 3/3 PASS。実際のマルチコア、Flash、USBの遅延、ARM、PANIC後の再起動は未評価。起動直後の保存・認証終了後の保存は現方式では拒否され得る。次は外側タスクへの安全な接続、初期復元、USB完了確認、明示オプションのARM生成。実Flash書込みは既定無効。

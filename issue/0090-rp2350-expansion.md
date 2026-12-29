# 0090 M5 RP2350で実現可能な機能・保護拡張

状態: 作業中
進捗: Pico 2の2構成、SSS44の認証・左右入力、M33分離・個体鍵・保管庫と相互TLSを試験。M4回帰・S5・実機は継続。

## 範囲と完了条件

- [ ] [0030](0030-entropy.md)・[0050](0050-runtime-memory.md)のTRNG・RAM受入と[0121](0121-m5-hardware-acceptance.md)での実機一括検証。
- [ ] [0083](0083-rp2350-board.md): Pico 2/新規基板、固定依存の移植、TRNG、USB/Flash/PIO、M4機能の回帰。
- [ ] [0093](0093-rp2350-security.md): Secure Boot、TrustZone、保護OTP、デバッグ制御、署名付き更新。
- [ ] [0096](0096-rp2350-vault.md): 大容量本体保管庫、高負荷暗号・外部連携。
- [ ] RP2040で成立しなかった構成の再評価と、実装・ホスト試験・ARM生成・実機評価の分離。

M4共通実装を再利用する。RP2350のSRAMは520KB、RP2040は264KB。Secure Boot/OTPのファームウェア版管理は頻繁なデータ更新用の独立アンカーと別（0092）。鍵保護の不可逆設定、新規基板、部品購入は別途判断する。既存の機密機能有効化条件を維持する。

参考: https://www.raspberrypi.com/documentation/microcontrollers/microcontroller-chips.html
参考: https://www.raspberrypi.com/news/raspberry-pi-pico-2-our-new-5-microcontroller-board-on-sale-now/

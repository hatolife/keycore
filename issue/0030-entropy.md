# 0030 RP2040の乱数生成強化・物理キー入力による追加エントロピー (A/C)

親: [0018 認証通信のローカル検証](0018-ctap-e2e.md)
状態: 作業中
進捗: 乱数経路調査・混合試作済み、仕様0059・製品乱数接続残り

## 背景

RP2040はRP2350のような専用TRNGを持たないが、ROSCのランダムビットを利用できる。キーボードと認証器を統合するKeyCoreでは、人間の物理キー操作の時間的揺らぎも追加エントロピー源として利用する案を検討する。

## 確認済みの上流実装

固定版Pico Keys SDK (7c5f4d9b95d5c17531a45c74c673822242d4d376) の src/rng/random.c と src/rng/hwrng.c を確認。Pico構成では get_rand_64() を呼び、board_millis() とXORしてFNV-1a風の64bit乗算混合を8回行う。結果を256バイトのプールに供給し、random_fill_buffer等から消費する。FNV風混合は暗号学的コンディショニングやCSPRNGの代用とはみなさない。上流の全暗号用途・実効エントロピー・予測耐性は未監査。ホストのrand()経路は実機の乱数強度を評価できない。

## 作業・完了条件

- [ ] 固定版Pico SDKのROSC、RP2350 TRNG、上流の全乱数消費経路、初期化・鍵生成・署名・PIN・認証情報保護を調査する。
- [ ] 明示的な乱数補強モードを検討する。初期セットアップや任意の再補強時に利用者が任意のキーを不規則に押す/離す。物理スキャン側で高分解能時刻を取得し、入力間隔を補助エントロピーとする。初期の認証専用構成でも既存の乱数源を維持する。
- [ ] 専用モードでは通常のUSBキー出力を抑止し、入力文字・キー列・生時刻をログ・設定ファイル・管理HID・USBに出さない。日常入力の常時収集は既定で行わない。通常のパスワード入力と分離する。
- [ ] デバウンス、走査周期、割込み、左右通信遅延、機械的入力、ホスト由来のイベント、マクロ等の相関・攻撃可能性を検討する。左右の未認証フレームやホストイベントに保証付きエントロピーを割り当てない。物理入力のみを候補とする。
- [ ] 既存のハードウェア乱数源を置換せず、標準の暗号学的コンディショニングと実績あるCSPRNG/DRBG（Mbed TLS等）を比較する。人間入力を予測可能な場合も既存の安全性を低下させず、適切な再シード、初期化、排他、内部状態の保護を設計する。
- [ ] キー回数や時刻の分解能から保証エントロピーを単純計算しない。測定と保守的な評価がない限り追加エントロピーの保証値は0とする。乱数源の異常・初期化失敗時は秘密鍵生成等を拒否する方針を検討する。キー操作をFIDOの物理承認や所有者認証と混同しない。
- [ ] ホスト試験で固定/反復入力、タイマー周回、キャンセル、再起動、並行処理、バッファ境界、状態・生入力の非公開を検証する。実機でのみ評価できるROSC・時間揺らぎ・最小エントロピー・ヘルステストは最終実機段階へ分離する。統計試験だけで暗号学的安全性を保証しない。
- [ ] RP2350への移行時は専用TRNGを主要源として利用する構成を検討する。追加機能のFlash/RAM増加を0029で監視する。

今回は調査と起票のみ。採用する乱数生成器・収集モードの必須化・UI・実装は未確定。製品の認証処理を変更していない。

参考:
- https://github.com/polhenarejos/pico-keys-sdk/blob/7c5f4d9b95d5c17531a45c74c673822242d4d376/src/rng/hwrng.c
- https://github.com/polhenarejos/pico-keys-sdk/blob/7c5f4d9b95d5c17531a45c74c673822242d4d376/src/rng/random.c
- https://www.raspberrypi.com/documentation/pico-sdk/high_level.html

## 追加調査・補助入力の試作

固定Pico SDKのpico_rand/rand.cとrand.hを確認。RP2040の既定構成は初期64個のROSCサンプル、実行時1個/ get_rand_64、時刻、バスカウンタ、初期RAMとボードID等をxoroshiro128**の128bit状態に混合する。これは暗号学的DRBGの代用とは扱わない。Pico Keys SDKのFNV風混合を加えても強度の保証はない。RP2350の既定構成では専用TRNGを混合するが、生成APIの暗号用途としての妥当性は別途評価する。

上流呼出し調査ではFIDO2/U2F署名、ECDH、認証情報の保護用IV、PINトークン、デバイス鍵等にrandom_fill_iterator/random_fill_buffer/random_bytes_getが利用される。cbor_client_pin.cやcredential.c等に戻り値を確認しないrandom_fill_buffer呼出し、fido.c等にrandom_bytes_getのNULLを前提としない呼出しがある。乱数源故障時の失敗伝播・全呼出し監査なしに単純なRNG置換を行わない。上流設定ではMbed TLS CTR_DRBG、SHA256、ENTROPYが有効で、HMAC_DRBGは既定無効。

TimingEntropy (auth/entropy/timing_entropy.hpp) を試作。明示start後の物理エッジ間隔だけを固定版Mbed TLS SHA256でドメイン分離して混合し、内部sinkへ補助入力として渡す。入力文字やキーIDは扱わず、時刻列の保存もしない。最後の時刻のみ保持。終了・取消でハッシュ状態をクリアし、出力バッファを消去する。間隔数はエントロピー量ではない。タイマー逆行は収集を中止し、同一時刻は追加しない。sinkは同期的で例外を投げない内部処理を想定する。

固定版公開ソースアーカイブ内のMbed TLS sha256.c/platform_util.c を使用したGCC/Clang C++14 ASan/UBSanホスト試験各1/1 PASS。Python hashlibで独立計算した既知ダイジェストと照合、時刻の平行移動・同時刻・タイマー逆行・キャンセル・sink失敗を検証。製品の乱数生成経路への接続、収集時USB出力抑止、DRBG・raw entropy source・再シード・ヘルステスト、実機測定は未実施。試作は通常ビルド対象外で容量増加なし（実際の統合時に計測）。

参考: https://github.com/raspberrypi/pico-sdk/blob/bddd20f928ce76142793bef434d4f75f4af6e433/src/rp2_common/pico_rand/rand.c

再現手順: `MBEDTLS_DIR=/path/to/pinned/mbedtls sh scripts/test-entropy-host.sh`。GCC・Clangの2構成でスクリプト実行済み。生成用CIには追加しない。

0033のSecretBufferを間隔/ダイジェスト一時バッファに接続し、last_もmbedtls_platform_zeroizeで消去する。既存の既知ダイジェスト試験をGCC/Clangで再実行し成功。製品の乱数生成器は未変更。

## 実機検証の分離（2026-12-03）

実機との連携・実機での合否確認は [0071](0071-entropy-hardware.md) で追跡する。DRBG・再シード・収集モード・異常時拒否を実装してから実機評価する。実機未試験。

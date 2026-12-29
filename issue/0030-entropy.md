# 0030 RP2350 TRNG移行と共通乱数処理の受入

親: [0090](0090-rp2350-expansion.md)
状態: 作業中
進捗: 専用TRNGを隔離版の共通CTR_DRBGへ接続。ホスト故障試験済み。実機の強度・応答時間と製品採用は未判定。

## 現行担当（2026-12-11）

RP2350 TRNGの接続・共通CSPRNG/DRBG・異常時拒否・暗号用途への接続を0093と連携する。RP2040 ROSC・物理キー補助入力固有の追加作業は凍結。共通のCA/証明書/通信接続は0025/0028/0024に保持。 旧実装・試験結果は[凍結ブランチ](https://github.com/hatolife/keycore/tree/frozen/rp2040-specific-delete-later)に保存。以下は履歴であり、旧完了条件は現行の作業指示ではない。実機はM5の一括受入で管理し、個別実機票を新設しない。

## 2026-12-30 RP2350の評価実装

- [RP2350 Datasheet 12.12](https://datasheets.raspberrypi.com/rp2350/rp2350-datasheet.pdf) と固定Pico SDK 2.1.1の `pico_rand/rand.c` を照合。SDKの通常経路は検査をバイパスし、非暗号用の生成器を使用する。隔離版ではSDKのシード・生成時のTRNGアクセスを無効にし、同一ロック内から専用レジスタへアクセスする。割込みからのブロッキング呼出しは拒否する。
- `keycore/platform/rp2350/trng.hpp` は起動時にソフトリセットし、192 bit幅・連続検査・自己相関検査の存在、デバッグ無効、検査非迂回、設定の読戻しを要求する。chain 0、100クロック、各収集50 ms未満かつ最大50万ポーリングは暫定設定。RNG_ISRのエラー3種を完了より優先し、TRNG_VALIDも要求。最終ワードを最後に読み、停止してから次回の収集を始める。初回を捨て全0・全1・直前と同一のブロックを拒否する。
- 主入力32 B、別のnonce 16 B、再シード32 Bの各要求で新たな192 bit×2を固定Mbed TLSのSHA-256で処理する。入力長やハッシュ出力長は実効エントロピーの証明ではない。異常時は出力を消去し共通ポリシーで停止。補助入力で復帰させない。明示初期化と新規シードが必要。
- `sh scripts/test-ctr-drbg-host.sh` でGCC 14とClang 19、ASan/UBSanが合格。模擬レジスタで設定逸脱、時刻停止・逆行、完了片側欠落、重複、読出し中の異常、各エラーと同時エラーを起動から必須再シードまで7位置で検査。`test-drbg-policy-host.sh` と `test-stage-entropy-host.sh` も合格。Linuxの隔離エミュレーターとswtpmで `ctap_entropy_smoke.py` と `vendor_entropy_smoke.py` の計45項目が合格。Linux側はgetrandomの故障を使う共通経路試験。
- Arm生成・組込みは[0120](0120-pico2-evaluation.md)。[0121](0121-m5-hardware-acceptance.md)で実際のRNG_VERSION、待ち時間分布、検査失敗率、個体・電源・温度・クロック別の最小エントロピー、再初期化、両コアとUSB入力への影響を確認するまで製品無効。RNG_VERSIONが想定と異なる場合は拒否を維持して根拠を確認する。

## 凍結前の履歴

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

## 0059の確定方針（2026-12-03）

[0059](0059-entropy-choice.md) の全7問決定済み。以下を製品実装・検証の要件に追加する。

- [ ] RP2040 ROSC・RP2350 TRNGの保守的なエントロピー評価と健全性検査、主要源・補助入力・DRBG・共通APIの分離。固定版Mbed TLS CTR_DRBGを第一候補とし、独自暗号アルゴリズムや非暗号用乱数へのフォールバックを禁止する。
- [ ] PC/ブラウザ乱数の共通受付・標準DRBG追加入力等への安全な混合。固定/反復/攻撃者選択値・大量入力・並行要求でも既存安全性を低下させない。保証エントロピー0の補助入力を初期シード・必須再シード・故障復旧の代替にしない。0024/0025と連携する。
- [ ] 物理キー収集は明示専用モードのみ。日常入力の常時/間欠収集を禁止する。通常USB出力停止、安定解放・取消・復帰、入力データ非公開、FIDO/設定許可との分離を検証する。
- [ ] 起動時初期シード、生成回数/単調時間上限による再シード、重要鍵生成前の再シード候補、手動要求を実装・評価する。補助混合のみで必須再シード期限を更新しない。
- [ ] 全暗号消費経路で初期化・乱数生成・再シード失敗を伝播する。異常時に新規秘密生成や乱数を必要とする認証を成功扱いしない。通常入力は可能な限り維持し、主要源健全性・再初期化成功で安全に復旧する。Secure自動降格なし。失敗注入・復旧・消去・容量・実行時間を検証する。
- [ ] 本体単独の構成で安全性を評価し、要求水準未達の構成は隔離試験用途に限定する。0071で実機評価する。具体的な安全性基準・上限・採用ライブラリは実装時に確定する。

既存TimingEntropy試作の試験結果を製品乱数生成の合格としない。製品実装・試験は残る。

## DRBG共通制御の試作（2026-12-03）

`keycore/auth/entropy/drbg_policy.hpp` にBackend/Lock/Clockを注入するC++14共通制御を追加。主要源・DRBG実体とは分離し、模擬Backendを製品乱数として使用しない。初期シード、明示再初期化、手動/重要操作/生成回数/時間による再シード、失敗時の状態破棄と有効な出力範囲のゼロ化、排他、単調時計逆行時の停止、補助入力のサイズ・頻度制限を実装。補助入力は必須再シードの期限・回数を更新しない。暫定値は1024生成要求、300秒、1要求256バイト、補助入力64バイト・1秒間隔。これらは安全性の評価済み基準ではない。実装は暗号アルゴリズムを独自実装せず、既存ライブラリをBackendに接続する前提。

`tests/drbg_policy.cpp` のGCC/Clang C++14 ASan/UBSan各PASS。初期化失敗、再シード失敗、生成途中失敗、混合失敗、主要源による明示復旧、固定補助入力、境界、時刻逆行、2スレッド計1200回の生成を模擬検証。GitHub上のヘッダーと試験のblob SHAはローカル検証対象と一致（e2807edbfce39a10635fc2b0f3944a77d4395f01 / 0ff5f3d621f077d4fb579962a94feffd5e2855d8）。再現: `sh scripts/test-drbg-policy-host.sh`。固定版公開ソースの旧artifact (15461498797) は今回取得時404、ローカルに固定版Mbed TLSソースなし。製品RNGは変更していない。

残り: 固定版CTR_DRBG Backend・主要乱数源の健全性検査と保守的な評価条件、全乱数消費経路の失敗伝播、物理収集モードとManager補助受付の統合、固定版ホスト回帰・ARM生成、実機0071。現在は共通制御のみの合格であり0030は作業中を維持する。

## 固定CTR_DRBGと隔離認証構成（2026-12-03）

- 固定Mbed TLS 3.6.7 (068ff080b369adfac81509f9b57b2afabaf82dc5) の公開ソースを再取得。生成run 47050566022 / artifact 15691553748。ZIP SHA256: 0d1b16f67423cf022182eb45ca0bcc46e0c6149e7f459fbf32ed5e8c9eb55b09。内包tar SHA256: b60fea1abb7385d26b63ef28cce935596cbe1ef4566924bed5217d0832155b6a。内部SHA256と固定上流のCTR_DRBGソース・ヘッダーblob SHAを照合。
- AES-256 CTR_DRBGバックエンド、C API、必須再シード・補助混合・最大1024バイトの一括生成と異常時全出力消去、Linux getrandom主要源を実装。GCC/Clang C++14 ASan/UBSanで各4試験合格（scripts/test-ctr-drbg-host.sh）。評価用生ビット検査・SHA256コンディショニング・RP2040 ROSCアダプターを追加。暫定の連続32ビット、512サンプル窓中同値384上限、起動1024サンプル、生成4096サンプル、1us間隔は評価用に選択した値で、エントロピー保証・SP800-90B適合を主張しない。
- scripts/stage-entropy.py は固定上流の作業コピーに限り適用する明示的な隔離評価パッチ。乱数プールから共通DRBGへ接続し、PINトークン/IV/鍵生成/ECDH/認証情報/Vault/デバイス状態等の直接乱数呼出しを監査・修正。認証初期化とコマンドの前後で異常を拒否。通常製品のprepare-firmware.pyとは未統合。OATH/OTP/EdDSA/PQC/LWIP/ESP構成は対象外。RP2350未実装。
- Linux最小隔離構成（上流の物理承認・PIN cleanup等の製品パッチは未適用）でビルド成功、上流CTest 5/5、CTAP/U2F正常・拒否・永続化18検査＋主要源障害2検査の計20 PASS。getrandomにEIOを注入し、MakeCredential拒否、障害解除だけでは復旧しないこと、再起動後の既存署名・登録件数・削除/再起動を確認。試験用TPM/loopback/一時HOMEのみ、TPMフォールバック警告なし。tests/ctap_entropy_smoke.py と tests/rng_fault_preload.c。ローカルとGitHubのstage script blob SHA 726ea0e99ddca4240ee95be78a0135413e4ca64f、CTAP試験 e2a97942471a14aa8734f37241a7c7928b2a1836、故障注入378d872cb2e9d18c5efcecff6c443fa0618ec346 が一致。
- 再現: 固定版公開上流の作業コピーに stage-entropy.py を適用し、従来のloopback限定・CCID無効Linuxエミュレーション試験構成で KEYCORE_ROOT を keycore/ に設定してビルドする。故障注入共有ライブラリは gcc -shared -fPIC tests/rng_fault_preload.c -o fault.so で生成し、ctap_entropy_smoke.py --emulator <pico_fido> --swtpm <swtpm> --preload <fault.so> を隔離依存環境で実行する。
- 残り: 製品パッチとの合成・全暗号消費経路と永続化途中障害の監査、実行環境での排他・ARM生成/容量、物理収集モードとManager受付の実配線、RP2350主要源。本体の安全性評価は0071。通常製品RNGは未変更、RP2040アダプターは未コンパイル。ローカルにarm-none-eabi-gccなし。実機未試験。作業中を維持する。

## 収集終了後の入力復帰境界（2026-12-03）

- 先行コミット96068baでPico 1の最小/複合版に限定した明示的ROSC評価ビルドのステージ合成経路が追加済み。通常製品に未評価の主要源を有効化しない。ARM生成・合成後回帰は未確認。
- EntropyCaptureModeでUSB接続世代をまたいで安定解放判定が成立する問題を再現。世代0を拒否し、接続世代変更時に安定解放時間を再計測する。終了要求・タイムアウトしたエッジの時刻も後続判定に反映する。
- 固定版Mbed TLS SHA256と実TimingEntropyを使用するtests/entropy_release.cppは修正前に失敗し、修正後のGCC/Clang C++14 ASan/UBSan各3試験（timing_entropy、secret_buffer、entropy_release）と最適化済み消去検査が合格。固定上流artifact 15691553748とKeyCoreソースartifact 15675712508の内包SHA256照合済み。変更した3ファイルのローカル/GitHub blob SHA一致を確認。
- コミット5447083、755ed94、9eb3aaa。再現: MBEDTLS_DIRに固定版Mbed TLSソースを指定し `sh scripts/test-entropy-host.sh`。物理スキャン・USB出力抑止・DRBG sink・Manager受付の製品統合、ARM生成、合成後CTAP回帰、0071は残る。

## Manager補助乱数の無応答対策（2026-12-03）

ブラウザの同一オリジン補助乱数送信で、応答を返さない接続が以後の要求を占有し続ける問題を修正。暫定10秒の送信期限を設け、AbortControllerで中断し、成功・失敗・停止時に期限タイマーを解除して送信バッファを消去する。既存の1秒間隔制限・並行要求拒否・60秒の定期供給・通信境界は維持する。補助乱数を必須乱数源にしない。

Node.js v22.16.0で既存entropy_supplier.jsと新規entropy_supplier_timeout.jsを実行し各PASS。新規試験は修正前のblob d65c10eefc0b19d81fdce362f5e83251bd93eabcで失敗、修正後のblob 3aa3101e5e4c234592b7ad3fd8d23013fa60ff6aで合格。試験blob bbb7ffa3929a393cf3f3aee9a6a0f2e33345c7beと既存試験blob 9a9f688b43daae7d8a00ceb7c125deb5c04208abの一致を確認。無応答・中断・再試行・送信バッファ消去を模擬検証。scripts/test-local.shに登録。実ブラウザ・USB/TLS・ファームウェア上のディスパッチャー統合は未検証。

コミット2357669、7ab785c、9a9823e。0030は作業中。

## 隔離評価ARM生成のリンク失敗・回帰検査（2026-12-03）

生成run 47054482799（9b9a586）では固定Mbed TLSのctr_drbg.c.oは生成されたが、mbedtls_ctr_drbg_init/seed等の未定義参照でリンク失敗。原因は固定Pico Keys SDKのconfig/mbedtls_config.hがMBEDTLS_CTR_DRBG_CをENABLE_EMULATION時にだけ定義していたこと。並行作業によるstage-entropy.pyの修正（blob 3f25670c6f48ebe452131ad8e9b03bfc41f731d9）が隔離評価コピーだけで有効化することを確認。

固定上流アーカイブとKeyCore source artifact 15693637595を使用。修正前の非エミュレーション設定でコンパイルしたctr_drbg.c.oは対象シンボルを持たず、修正後は生成することをnmで確認。新規scripts/test-stage-entropy-host.sh（blob 6799630b727ad0511b43dbbfd2e81e74dbb834a4）でprepare-firmware.py（blob 85128cf8637bd926fe82e2ed7efa6d7ed7e5ee49）との合成、minimal/integrated×GCC/Clangの4構成で必要9シンボル生成、上流設定非変更を確認し全4 PASS。scripts/test-local.shの固定上流試験に登録。再現: PICO_FIDO_DIRに固定上流を指定し `sh scripts/test-stage-entropy-host.sh`。コミット1d336f8、eae4859。ARMの再リンク・実機・CTAP統合回帰はこの検査の対象外で未確認。

## Pico物理収集・Manager補助受付と製品パッチ合成（2026-12-03）

- Pico 1の隔離評価複合版に物理収集の開始・終了・取消C APIを接続（381a234、5e711ae、31e171c）。認証要求・設定許可・設定トランザクション・未送信レポート・押下中は開始拒否。収集時はローカル物理エッジのみSHA256へ入力し、通常キー/設定HID出力を停止。USB切断・世代変更・認証要求時に取消、5ms以内の連続走査と20ms安定解放まで入力復帰を禁止。収集期限30秒、8〜128間隔は暫定値で、エントロピー保証は0。開始/終了は信頼済み管理操作からcore0で呼ぶAPIまでで、実利用者向け操作経路は未接続。
- tests/pico_entropy_capture.cpp（f828ac172ff1e7d0a1f51ddc7400a1e726b9c328）で実Picoキーボード処理を固定SHA256・模擬GPIO/USB/補助sinkに接続し、ダイジェスト一致・キー漏えいなし・設定HID停止・取消・走査欠落・再接続・再開を確認。scripts/test-entropy-host.sh（3af3fcd732ac48a2bae227e1e22bac82be0f2fbe）のGCC/Clang ASan/UBSan各4試験および最適化後消去呼出し検査に合格。変更したキーボード/fakeヘッダー/試験/scriptのGit blob SHAとローカル一致を確認。
- ManagerOperation::SupplementEntropyとmanagerHttpEntropyを追加（9e55da0、7fccff3、1163f9c）。既存HTTP検査・USB管理証拠・接続世代の権限判定を前提に、Basic HTTPまたはSecure検証済みHTTPSの64バイトPOSTだけを受理。Restricted・Paired・ConfigHid・未検証HTTPS等は拒否。既存操作権限は付与せず、乱数・内部状態を応答しない。ブラウザ補助供給は同一オリジンWebCryptoのみ、1秒間隔制限・60秒周期・並行要求拒否・取消・消去を実装。GCC/Clangのmanager_access、manager_http_entropy、entropy_capture、Node.jsのentropy_supplierに合格。0024/0025の実HTTPディスパッチャー・UI・セッションライフサイクルへの接続は未完。
- source artifact 15693637595（9b9a586）の内部SHA256照合。固定上流にprepare-firmware.py minimal → stage-entropy.py → prepare-host-emulator.py --minimalの順で適用して製品物理承認・PIN cleanupパッチ込みのホスト最小構成を生成。上流CTest 5/5、CTAP/U2F正常・拒否・永続化および主要源故障の20/20に合格。故障時MakeCredential拒否・解除だけで復帰しない・再起動後既存認証情報を利用できることを再確認。通常の製品ビルドや実USBの合格とはみなさない。
- 明示評価ビルドだけでPico 1 minimal/integratedのARM生成を行うworkflowを追加（e505590）。配布用UF2は公開しない。初回run 47054482799のCTR_DRBGリンク失敗を修正（720b6c7）。再生成run 47055259615（e7f8c404）の結果確認が残る。

残り: ARM再生成とFlash/RAM比較、SS44/通常製品の収集・入力復帰経路、実Managerディスパッチャー・UI、RP2350主要源、全製品暗号経路の失敗伝播・永続化監査、安全性評価（実機0071）。通常製品のRNG有効化・安全性の保証は行っていない。状態は作業中。

## 初期実装の対象範囲変更（2026-12-03）

利用者承認によりRP2350専用TRNGの実装・検証は[0083](0083-rp2350-board.md)へ移管し、0030/0014の完了条件から除外する。上記の過去記録は維持する。RP2040の実装・ホスト検証・必要な生成、および0071での実機評価は引き続き対象とする。未評価の乱数源は配布用に有効化しない。

## 隔離評価ARM再生成成功（2026-12-03）

- [run 47055259615](https://github.com/hatolife/keycore/actions/runs/47055259615)、生成コミット e7f8c404（main 720b6c7を含む）で初回リンク失敗を解消。Pico 1 minimal/integratedのARMリンク・UF2生成とも成功。配布用artifactは公開していない。
- minimal: Flashロード461056バイト（予算1MiBの43.97%）、RAM割当セクション91940バイト、UF2 SHA256 4fb9efb3d7bf0e73014b86b1005459e20d7a612a670f6dd5b823a0df3a2ff8c6。
- integrated: Flashロード472064バイト（45.02%）、RAM割当セクション94232バイト、UF2 SHA256 7a53580a0a2d39bd260feb26f416a9b16b610556d51fa3b5b79935d9effff23b。
- 容量警告なし。静的RAM割当であってスタック/ヒープ実行時最大値ではない。同一コミットの通常版との差分・実機は未測定。実利用者の収集開始/終了経路・Manager実通信接続・SS44・RP2350・全経路監査は残る。リンク成功は暗号学的安全性や実機合格を意味しない。

## RP2040収集・管理サービスの統合（2026-12-03）

- RP2350専用TRNGは利用者承認により0083へ移管（ace2a9c、f820f0f、da5163c）。0030と0071はRP2040を対象とする。
- SS44の実マスターにTimingEntropyとEntropyCaptureMode、開始/終了/取消C API、DRBG補助sinkを接続した。左側デバウンス済み物理エッジだけを混合し、収集中・復帰待ちの左右入力を通常処理に通さない。右側split v2の生入力解放証拠は復帰判定だけに用いる。USB世代・認証要求・設定HIDを分離し、解放完了まで出力停止、復帰時に空レポートを再同期。Pico/SS44評価版では収集中のFIDO物理承認を拒否する。未評価ROSCは明示評価構成（予約Flash・書込み・承認試作との併用禁止）だけに接続。6bb00e6、45be19d、7d69d86、63cdb1f、59f3682、848017c、76947f4、e583a13、485a8c8、0246ccb、4929915。
- Managerの検証済みHTTP受信枠を実keycore_rng_supplementへ接続し、受信枠の一回限り取得・終了消去、管理世代・通信番号・USB/TLS証拠、64バイト制限、未初期化拒否、再供給制限を検証。2581885、4948290、0ca2042。
- 物理収集の明示操作を所有者認証済みSecureのみに限定する暫定方針を採用。ManagerEntropyCaptureは/api/v1/entropy-capture-begin、-finish、-cancel（空本文）と補助入力受付を扱う。同一TLS接続・管理世代・所有者ログイン世代に拘束し、ログアウト・切断・モード変更で取消。BasicにはPC補助入力だけを許可。生データを返さない。2a3f221、872d47e、3d74f60、d216ad8。実USB/TLS・本体Web UIへの配線は0024/0025の共通基盤が未完成なので未接続。
- source artifact 15695631039（生成コミット0f58237、main d216ad8を含む）を取得し、内部SHA256一致を確認。固定版Mbed TLSを使用し、scripts/test-entropy-host.shのGCC/Clang各6試験・最適化消去検査各1、test-ctr-drbg-host.sh各5、test-drbg-policy-host.sh各1、SS44入力隔離各1、Node.js既存/期限試験各1をローカル実行し全合格。合計28機能試験＋2最適化検査。SS44実マスター（blob a2d87fa39a46ebb51388b3926646998465e7f68a）と共通runtime（ad0764f7aa445bd21065afd97644bdcb5b910623）の並行変更合成後も合格。固定上流stagingのminimal/integrated×GCC/Clangシンボル検査4/4も合格。
- 最新の評価用Pico/SS44生成とソース取得をartifact-build 0f58237で要求。ソース取得済み、ARM run 47057777922は確認時実行中。旧Pico評価版run 47055259615は生成成功済み。実機・乱数品質・通常製品での有効化は未評価。
- 残り: 最新ARM生成結果/容量、0024/0025で提供する実USB/TLS・UI・接続ライフサイクルへの配線、通常製品の全暗号消費経路・永続化途中故障の監査と統合回帰、0071実機評価。未評価主要源を通常製品に有効化しない。0030は作業中を維持する。

### 最新ARM生成結果

run 47057777922（artifact-build 0f58237 / main d216ad8）成功。Pico minimal/integratedおよびSS44 RP2040-Zero split v2の隔離評価版3構成を生成。

| 構成 | Flashロード | RAM割当セクション | UF2 SHA256 |
|---|---:|---:|---|
| Pico minimal | 461056 | 91940 | 1bf923220845437748e1bc869aeaf110f4593894d02e8975baffdfc5bcb5c675 |
| Pico integrated | 472064 | 94232 | b04a80875c2b586ff4b78ce3b819c698ea526539168417d912c8e244c4476c1c |
| SS44 integrated split v2 | 483072 | 96296 | 49e3a91490d516607d8c03ff904acbcb76e4069d897a48159ff060d7a9c0c878 |

容量警告なし、配布用UF2未公開。実行時RAM最大値・実機乱数品質は未評価。実ManagerのHTTP/TLS・UI・ライフサイクルと有効な全暗号経路の失敗伝播/永続化途中障害は未完。通常製品への暗黙有効化は禁止。

## 認証情報変更時の乱数障害回帰（2026-12-03）

現行stage-entropy.py（blob c63fc962221e4d58e7b548ed45b0068b04dd0919）に、認証情報の登録・削除・利用者情報更新・インポート前のdev_state_update失敗確認が入っていることを確認。世代更新の乱数故障時に対象認証情報の変更へ進まない。世代更新後の保存故障では保守的なキャッシュ無効化を許容する。複数レコードの原子性や電源断耐性を保証するものではない。

- tests/ctap_entropy_smoke.pyを拡張（6250ae4、e5c562e）。登録失敗では既存とは異なる利用者IDを使い、件数検査の識別力を上げる。利用者情報更新時の主要源故障を独立したエミュレーター起動で注入し、失敗のラッチと再起動後の元情報・認証情報ID保持を確認する試験を追加。正常な利用者情報更新・再列挙も対照として追加。故障注入で起動した全プロセスをTPMフォールバック検査に含める。
- 今回の追加試験は未実行。実行環境のGitHub直接取得がDNS解決失敗、固定上流・エミュレーター・python-fido2が未取得。GitHubへのテストコード反映のみ確認済み。前回の20/20を今回の試験の合格とみなさない。
- 残り: 最新ステージのCTAP故障注入回帰、PIN/初期化/Reset等を含む永続化途中障害・全暗号経路監査、0024/0025の実通信・UI接続、最新ARM生成と0071。0030は作業中。

## PIN・初期化の乱数失敗と永続化境界（2026-12-03）

- 固定Pico Fido 6ffcb81191c7f4e44337e0eaecc788ba6db03b75 のPIN処理を確認。初回PIN設定は必須再シードと形式3の鍵暗号化をRAMで完了してからPIN・鍵の順に保存する。PIN変更は新PINの方針検査と通常/永続トークン更新を先行し、新セッション鍵と形式3を生成してから鍵とPINを保存する。通常のPIN変更で中間形式1をFlashへ書かない。旧形式移行の戻り値も確認する。cf2451f、00963f9、3886d04。
- 認証初期化で必須ファイル欠落、証明書生成結果0、証明書/カウンタ保存失敗、認証トークンの不正長を成功扱いしない。証明書生成の一時鍵を使用後消去。隔離評価のステージに限定し、通常製品に未評価ROSCを接続しない。
- tests/ctap_entropy_smoke.py に初回PIN設定、PIN変更、Reset開始前の主要源障害と再起動後の既存PIN/認証情報保持試験を追加（2927826、ac05238）。Resetの消去前再シードは既存実装。消去後の新規鍵生成途中の乱数障害は別途対策が必要。PINの複数レコード更新も電源断/Flash書込み故障に対する原子性を保証しない。
- 固定上流artifact 15691553748、KeyCore source artifact 15695631039 をGitHub連携で取得し、両内包tarのSHA256照合に成功。ローカルのstage-entropy.pyを最新変更と同一blob（8a274a46f74367f459be1d075ff680fb52bae94b）に再構成。test-stage-entropy-host.sh（f3ec0618186a07c5f2b7bf2281df52b24ebe3285）、pin_wrap_fault.c（2215648dfd5e1bd3020586c3b2ea3afce0157e94）もGitHubと一致。minimal/integrated×GCC/ClangのCTR_DRBGシンボル4/4、実ステージfido.c・cbor_client_pin.c・cbor_reset.c・crypto_utils.cのGCCコンパイル、実鍵保存関数の模擬暗号/Flash障害4ケースが合格。局所試験はアプリ登録constructorを除いた試験用オブジェクトに限り、正常・CBC失敗・AEAD失敗・保存失敗を確認する（354e6ce、688a852）。実暗号強度・複数レコードの原子性を検証するものではない。
- 取得済みソースの固定版Mbed TLSでtest-ctr-drbg-host.shのGCC/Clang各5試験、test-drbg-policy-host.sh各1試験も合格。最新版のエミュレーター全体ビルドはTPMヘッダー tss2/tss2_esys.h 不足で停止。swtpm、python-fido2も未導入。TPMフォールバックで試験合格扱いしない。追加CTAP回帰・最新ARM生成は未実施。
- 残り: Reset消去後の新規乱数失敗対策、PIN/認証情報の複数レコード保存の整合性、全暗号消費経路監査、最新CTAP故障注入回帰とARM生成、0024/0025の実通信・UI、0071実機。0030は作業中。

## Reset前の乱数依存データ準備と障害境界（2026-12-03）

- 隔離評価用reset_fido.inc、stage_entropy_reset.pyを追加。CTAP Resetの物理承認・起動後時間制限を変更せず、新規P-256デバイス鍵・証明書・認証トークン2種・デバイス状態を消去前に生成/暗号化する。一時領域は動的確保し全体を消去して解放。準備失敗時には既存Flashおよび既存PIN状態を変更しない。09be600、d3d9947、4626bd2。
- 準備成功後に旧PIN/ECDH/認証セッションと鍵キャッシュを破棄して既存論理Resetを実行。同期、空レコード確認、7レコード保存、同期、再走査・内容照合を行い、生成禁止モードのscan_files_fido_checked(false)で再開する。消去後の新規乱数生成を除去。Flash同期を実行できないRP2040 core0では消去前に拒否（a21892b、ARM未検証）。管理APDUのReset失敗をSW_EXEC_ERRORに伝播（7027efe）。500ms同期上限は既存PIN試行回数保存に合わせた暫定値。
- 固定上流にminimal/integratedのステージ合成を実行、GCC/Clang CTR_DRBGシンボル4/4、fido.c・cbor_client_pin.c・cbor_reset.c・management.c・crypto_utils.cのGCCコンパイル成功。実Reset実装を取り込んだtests/reset_entropy_fault.cは正常1、消去前準備失敗9、消去後同期/書込み/読込み失敗10の計20ケースをGCC/Clang C11 ASan/UBSanで各PASS。既存PIN鍵保存局所試験4ケースもPASS。暗号/Flashは模擬境界であり実機・実暗号の試験ではない。3ff3487、772c0a7、f8fd8d5。
- ローカル試験対象とGitHub blob SHA一致: reset_fido.inc 1802e16a7b42966a51394ed6e8c3b3f97946e41c、stage_entropy_reset.py 994c4b12f65224d10c8387384757398a8d5916bb、stage-entropy.py 0a477ef53eb2e20a0ad26950ae8d54c673aed438、reset_entropy_fault.c 06fcdb9ed33d0bb95502ffd14c18e7e9ad15be43、test-stage-entropy-host.sh 92d0a0d0eabe5d680ab106c4ab7997e220f60ce1。再現: PICO_FIDO_DIRに固定上流を指定し sh scripts/test-stage-entropy-host.sh。
- 正常Reset、旧認証情報拒否、新規登録・再起動後署名をCTAP試験に追加（c84d785）。TPM開発ヘッダー・swtpm・python-fido2・ARMツールチェーン不足のため最新CTAP/ARMは未実施。物理Flash消去、複数レコードの原子性、消去後Flash障害/電源断からの復旧、他コアでの乱数障害発生時の全体状態は保証しない。通常製品への有効化はしない。
- 残り: PIN/認証情報の複数Flashレコード更新の整合性、他の暗号消費経路の失敗伝播監査、最新CTAP回帰とARM生成、0024/0025の実通信/UI、0071。0030は作業中。

## PIN・デバイス鍵の組保存と再起動時の復旧（2026-12-03）

- 固定上流のFlash書込みには同一サイズのインプレース更新があり、PINと鍵の個別保存だけでは整合性を確保できない。隔離評価版専用に新しいPIN検証レコード35バイトと形式3暗号化鍵61バイトを、識別子4バイト・HMAC-SHA256 32バイト付きの132バイトの一時レコードへ保存する方式を追加。固定上流で未使用のFID 0x1104を割り当て、静的内部EFとする。既存のPIN/鍵形式は維持する。d4acc37、8ffdef2、212bc4a。
- 新PINの暗号処理を永続化から分離し、一時レコード同期・照合→鍵同期・照合→PIN同期・照合→一時レコード消去・同期・再走査の順に処理する。成功後にPINトークンのFlash参照を更新する。障害発生時は同一起動内の再開を禁止し、鍵キャッシュ・セッションPINを消去、FIDO/管理APDUを拒否する。再起動時は通常初期化前に残存一時レコードを検証し、新しい組へロールフォワードする。旧PINや試行回数を復元する処理は設けない。不正な一時レコードは自動復旧せず拒否する。RP2040の同期不能core0は開始前に拒否する。正常な初回PIN設定は形式1の鍵を前提とし、その他の形式は拒否する。
- tests/pin_pair_fault.cでRAMキャッシュと永続データを分離し、正常1・更新中障害8・復旧中障害6・破損ジャーナル1の16ケースをGCC/Clang C11 ASan/UBSanで各合格。正常終了後のPIN試行回数を再起動で戻さないことも検査。鍵ラップ準備のみの試験3ケース、既存Reset20ケース×2、minimal/integratedのCTR_DRBGシンボル4構成も合格。合計79ケース。合成後fido.c、cbor_client_pin.c、cbor_reset.c、management.c、crypto_utils.cのGCCコンパイル成功。097c0a1、a7cfe78、b711c4f。
- ローカル試験対象とGitHub blob一致: pin_pair.inc 69439a7fce7e1430499322322f6165b5b5b31f29、stage_entropy_pin_pair.py d76daa9064812562e760702e3d6066182254fd61、stage-entropy.py 0b25f459de7e0cfa3a00602fdf800f613d387f02、pin_pair_fault.c 268a423917fc447a88285ba87c545fe3490af5c7、pin_wrap_fault.c cc9898453e4c25b5466937d2eb38e74770547a7a、test-stage-entropy-host.sh 06a774ff363ff0bc68f46f5549654e8c7a74b8c3。再現: PICO_FIDO_DIRに固定上流を指定し sh scripts/test-stage-entropy-host.sh。
- これは同期境界をモデル化した局所試験。HMACは実装では固定Mbed TLSを使用し、試験側は模擬タグ。ジャーナルも上流と同じFlashプールにあり、セクタ消去途中の電源断・ファイルチェーン破損・ジャーナル消失・古いイメージの再注入を防ぐ保証はない。OTPなしのkbaseによるタグは物理攻撃者への改竄耐性を保証しない。消去済み物理Flashの残留・旧形式PIN移行、PIN以外の複数レコード、トークン更新とPINポリシーの同一トランザクション化も未対応。最新版CTAP結合・ARM生成は未実施。
- 残り: 上流旧形式PIN移行と認証情報の保存経路を監査し、乱数失敗対策と汎用Flash原子性の責務を整理する。全暗号消費経路、0024/0025の実通信/UI、最新CTAP/ARM、0071実機評価は未完。通常製品には未評価ROSCを有効化しない。0030は作業中。

## 旧形式PIN・デバイス鍵の移行（2026-12-03）

- 固定上流のPIN変更/認証トークン取得では、34バイト旧PIN検証レコードからの移行時に鍵を一度形式1へ保存し、PIN検証レコード・形式3鍵を別々に更新していた。load_keydevにも読込み時の形式2→3暗黙書込みがあった。隔離評価版ではこの中間保存と暗黙書込みを除去し、PIN照合成功後に旧KDFで読込み、新KDF/形式3の鍵をRAMで準備して前回の132バイト組保存ジャーナルへ渡す。現行PINで形式1/2の鍵が残る場合も同じ処理を使用する。通常形式3では試行回数の同期保存のみ。準備失敗時はトークン権限・セッションPINを破棄し、新規のPIN/鍵組を保存しない（照合前に同期した試行回数減少は保持）。7d63646、8f6de7c、d0fc63c。
- load_keydevの33/61バイト形式と長さの不整合・未知長を拒否。旧式外部鍵バックアップの32バイト前提バッファに対し、新形式の鍵が渡る経路を検出。AUT_ENABLEおよびBACKUP importで互換性のない長さを拒否し、UNLOCKで60バイト暗号化レコード長を検査、復号失敗時にキャッシュを消去する（358723c）。新形式対応の外部鍵機能は未実装で、従来の外部鍵の移行を無条件に許可しない。旧PINと外部鍵のみの組は自動移行せず拒否。外部鍵の複数レコード原子性・互換性の結合試験は残り。
- tests/pin_migration_fault.cは正常/障害を25ケースずつGCC/Clang C11 ASan/UBSanで実行。旧PIN+形式2、現行PIN+形式2/1、旧PIN+32バイト鍵、現行形式3、外部鍵のみの処理を模擬。再シード・鍵読込み・鍵ラップ・組保存失敗、試行回数保存失敗を検査。局所試験の暗号・Flash・組保存は模擬境界であり実鍵での互換性を保証しない。dbaf6c8、fb11967。
- PICO_FIDO_DIR=/tmp/kc-up/pico-fido（固定上流取得済み）でscripts/test-stage-entropy-host.shを実行、終了コード0。CTR_DRBGシンボル4構成、PINラップ準備3、Reset 20×2、PIN組保存16×2、旧形式移行25×2の計129ケース合格。実ステージCソース7ファイル（fido、client_pin、reset、management、config、vendor、crypto_utils）もGCCコンパイル成功（f74b534）。config/vendorの追加ガードは合成・コンパイルのみで実コマンド試験未実施。
- ローカル試験対象とGitHub blob一致: pin_migration.inc d29392fb7680282c7ddf642deba88908a93998cd、stage_entropy_pin_migration.py f0dbbee7188ddafcec394d5c1e5a3247517db17a、pin_migration_fault.c 5dd5db1ce913847a6ec62aab0561112bd10ef3ec、stage-entropy.py 77efdf67456d3df02ca77c0ba97d77cf38afc58b、test-stage-entropy-host.sh 8d0775c37ce44da625bac5e1041daa40911ea88c。
- 残り: 誤PIN時の乱数による再鍵生成と試行回数/電源再投入要求の順序監査、認証情報/外部鍵/トークンの複数レコード保存と全暗号経路の失敗伝播、実旧形式移行を含むCTAP結合回帰、最新ARM生成、0024/0025実通信/UI、0071実機。CMakeはTPM開発ライブラリ不足を警告しておりCTAP結合・ARM・実機は今回未実施。汎用Flashの物理電源断耐性は別途必要。通常製品には未評価ROSCを有効化しない。0030は作業中。

## PIN試行回数の乱数障害対策と実CTAP結合回帰（2026-12-03）

- 誤PIN処理のトークン権限剥奪、鍵アンロック解除、セッション消去を再鍵生成より先に実行。3回目の誤PINで再投入要求を同期保存してからECDH鍵再生成とトークン更新へ進む。保存失敗は当該起動中の認証拒否をラッチし、再鍵生成失敗では古いECDH状態も破棄する。試行回数レコード全体を同期後に照合。fe17423、6b7525b、226e9d2、5ac648f、8ecafda、853669c。
- 実CTAP回帰で検出した形式3の正常PIN照合後のU2Fアンロック不備を修正。実鍵の復号・整合確認成功後に試行回数リセットを確定する。U2F APDU入口と出口にも乱数/初期化/PIN保存障害の拒否条件を適用。e554aef、3f0c9ad、3125f71。
- 認証情報作成/検証の鍵導出・ChaChaPoly設定・silent tagの失敗を伝播し、途中の鍵を消去。HMAC/largeBlobKeyの導出失敗も伝播する。認証情報変更世代は実変更前に同期保存する（失敗時は保守的に変更を拒否）。救済鍵の新規作成/暗号化前に再シード、救済署名/公開鍵取得の前後で主要源の故障を確認する。0033によるoutk宣言の消去属性を保持したままステージを合成する。c24e3e9、4ba7b97。
- 局所回帰: GCC/ClangのCTR_DRBG構成4、PIN鍵ラップ3、Reset 20×2、組保存16×2、形式移行26×2、誤PIN制限32×2、合計195ケース成功。固定上流とGitHubの製品prepare-firmware.py（f207fbb5a16ad06d22b66b7dbbdda8654d29b96f）を一致させて再試験し合格。
- 0018で取得した依存artifact 15674594155（ZIP SHA256 6a375e5f72459b63d9484b0320e6349e6299473e6eb3641103a8f33b6bb19aab、内部SHA256SUMS照合済み）を隔離展開し、TPM開発ヘッダー/ライブラリ、swtpm、python-fido2不足を解消。システムへのインストールなし。固定上流、製品最小パッチ、隔離乱数パッチ、loopback専用エミュレーターを合成して全138ビルドステップ成功。上流CTest 5/5、実CTAP/U2F 33/33成功（1f5a1f9）。PIN設定/変更、誤PIN、MakeCredential/署名/列挙/更新/削除、Reset/再起動、U2F署名・attestation、主要源障害時拒否と回復、3回目の誤PIN時のEIO注入で再起動後残り5回とロック情報保持、正しいPINで8回に復帰を確認。試験用TPMと一時認証情報のみ使用し、TPMフォールバック警告なし。認証情報/救済鍵追加ガードと現行0033/SS44製品パッチ合成後にもLinux全体ビルド・CTest 5/5・CTAP 33/33を再実行して成功。救済APDU自体、実旧形式PINデータ、外部鍵/Vault全経路の故障注入は未実施。
- 主要な試験対象blob: stage-entropy.py 6cb2c32162199b55874737abf6e9c17fac0eddb0、stage_entropy_credential.py dfccfa7986031e125b6b24b2077a31c42a153c95、stage_entropy_pin_reject.py 03f657758020036c444df2a756e9669d0cf61ec9、pin_reject.inc 31d503fcc43ff73f14b5568ccfef5e0a43f7cf18、pin_migration.inc a4a3ad1c795257afc3658e2db5d6f79f48b7b2f6、pin_reject_fault.c 29a8e37b636d2abf5ecd1a3c3c2f66020dbbc153、pin_migration_fault.c bbddf095ff58b0efcae774c853d4927eb687b790、test-stage-entropy-host.sh 977f3e9a4705f5d31d3701fc1c5f162c0c279a5e、ctap_entropy_smoke.py 0b69da0003766098b271b8c3c64ec62ff4e6013c。
- ARM隔離生成CIをmainからも専用要求ファイルの更新時に限り起動するよう変更（7a744c9）。初回run 47072835649は並行0033パッチのoutk宣言変更との競合で失敗、修正後549c8c8でrun 47074288592を起動。結果・容量確認は別途必要。配布用UF2は変更しない。

### 現時点の完了判定

| 項目 | 状態 |
|---|---|
| RP2040主要源の隔離評価実装・共通DRBG・補助混合・物理収集 | 実装およびホスト試験済み。品質測定は0071 |
| PIN/Reset/主要認証情報処理の失敗伝播 | 局所195ケース、Linux CTAP/U2F 33ケース、CTest 5件成功 |
| 最終ARM 3構成・容量/実行時評価 | run 47074288592実行中。結果未確認 |
| 全経路監査・実旧形式/外部鍵/Vault/救済等の故障注入・物理Flash原子性 | 未完。通常製品での全経路合格を主張しない |
| Manager実通信とUI | 0024/0025の実USB/HTTP/TLS統合に依存。共通権限/サービス/実ボードのAPI結合まで実装済み |
| RP2350 | 0083へ分離済み |
| 実機 | 0071へ分離済み。未評価ROSCの通常製品有効化は禁止 |

0030は作業中を維持する。残存する条件を削除して完了としない。

## 2026-12-06 固定上流と隔離乱数回帰

固定上流の製品最小パッチとstage-entropy合成でCTAP/U2F 33/33、CTest5/5。固定版Mbed TLSのtest-ctr-drbg-host.sh、test-entropy-host.sh、test-stage-entropy-host.sh全成功。隔離乱数ARM生成run 47625853255成功。1839392の物理承認競合取消を局所試験と共通107/107で確認。ROSCの実機評価、通常製品への組込み、全残存消費経路とManager補助受付の製品結合は未完。隔離評価版の合格を製品の乱数品質保証としない。

## 2026-12-08 ROSC健全性・負試験追加

3a073f2/1643efa: ROSCのENABLED/STABLE/BADWRITEとREF/SYSのCTRL/SELECTEDを各サンプル前後で確認。REF=XOSC、SYS=REFまたはPLL_SYS/PLL_USB/XOSCの明示許可経路に限定する。ROSC駆動、切替中、外部入力クロック、異常な選択状態を拒否。GCC/Clang ASan/UBSanで65,536組合せ、起動1,024・収集4,096の故障位置、実評価しきい値（比例384/512と連続32）の境界、実ExperimentalBinarySource/CTR_DRBGの初期化・再シード失敗、1,024B生成中の必須再シード失敗による全出力消去、再初期化までの拒否を確認。各6試験PASS。補助入力・秘密バッファ消去・DRBG方針の回帰も両コンパイラ合格、最適化Releaseの消去呼出し確認。合成ビット列は故障伝播の検証専用で実機エントロピー推定ではない。実ROSC採取・統計・温度/電源/個体差・クロック切替実機検証は0071に残す。

隔離3構成のARM生成 [47869435223](https://github.com/hatolife/keycore/actions/runs/47869435223) 成功。ただし0050でCTAPフレームに対して従来のcore1スタック予約不足リスクを発見したため、これらのUF2を実資格情報で使用しない。スタック拡張評価版生成 [47872436185](https://github.com/hatolife/keycore/actions/runs/47872436185) を要求済み、合否未確認。乱数評価版を製品に配布しない。

追記: 修正版のARM生成は4構成すべて成功し、SHA256・新リンカー境界（core0=8192B/core1=16384B）・SS44のFlash予約境界を照合済み。詳細は[0050](0050-runtime-memory.md)。SS44のヒープアドレス範囲24912B。実機評価・製品既定化は未完了。

2026-12-08: M4の管理上の親を[0089](0089-expansion.md)へ統一する。旧親[0018 認証通信のローカル検証](0018-ctap-e2e.md)は先行作業・履歴として参照する。技術上の依存・完了条件・状態・試験結果は変更しない。

## 2026-12-08 Vault X448の乱数障害処理

- 隔離版のX448鍵生成前に主要源の必須再シード、共有秘密生成前に乱数利用可否検査を追加。鍵生成・共有秘密生成・出力長異常時に出力全体を消去し拒否する。通常製品の乱数経路は変更しない（03a574c）。
- 固定上流ソース生成run 47991991314、artifact 16137597627を取得。ZIP SHA256 02eb6f0bdfef8ccb90fd62a23c33b92fd6ebcac21ff6ddd111d744df4bad5b13、内部tarのSHA256照合成功。上流vault.c blob e03040e607fc8dace7bc7374ad642278c29655e1。
- 実ステージのX448関数を抽出し暗号APIを模擬する故障注入19ケースをGCC/Clang C11 ASan/UBSanで各合格（859479d、5b63739、cbab6dd）。minimal/integratedのCTR_DRBGシンボル4構成、実vault.cを含むCソースのGCCコンパイル、PIN/Reset既存局所回帰も成功。再現: PICO_FIDO_DIRに固定上流を指定し `sh scripts/test-stage-entropy-host.sh`。ローカル試験対象とGitHubの4ファイルのblob SHAを照合済み。
- これは暗号API境界の局所試験であり、実X448の暗号強度・Vault全コマンドの結合試験ではない。TPM開発ライブラリ不足のため最新CTAP全体・ARM再生成・実機は未実施。残る救済/外部鍵/Vaultの結合障害試験、Manager製品統合、0071実機評価を継続する。0030は作業中。

## 2026-12-08 外部鍵MSE・救済署名と結合回帰

- 外部鍵MSEの新規P-256鍵交換前に主要源から必須再シードを実行する。ECDHのセットアップ・鍵生成・座標取込み・共有秘密・HKDF・CBOR応答作成の戻り値と出力長を検査。失敗時はECDHコンテキストと共有秘密・MSEセッション状態を消去し、完全な応答の作成と主要源の利用可否確認後にのみセッションを有効化する。救済署名のr/s書出し失敗時も部分応答を消去し拒否する。隔離評価用パッチのみ（1b5551d）。
- 実ステージのMSE関数の暗号・CBOR障害注入17ケースをGCC/Clang C11 ASan/UBSanで各合格。固定上流minimal/integratedのCTR_DRBGシンボル4構成、実rescue.c・cbor_vendor.c等のGCCコンパイル、Vault X448 19ケース×2・既存PIN/Reset局所回帰も成功（f51a9b9、4f6dd8b、8a287d3）。再現: `PICO_FIDO_DIR=<固定上流> sh scripts/test-stage-entropy-host.sh`。
- 旧依存artifact取得404に対し依存生成run 47993518973、artifact 16137963595を取得（ZIP SHA256 8d59f4f99fc6f10a7ed2c79dc2e4b226fe8ea8d764a95a87fe118915524bd32a、内包SHA256SUMS照合）。Debian 13のTPM関連パッケージ・python-fido2を隔離展開し、システムへインストールしない。固定上流・製品最小パッチ・隔離乱数パッチのloopback限定エミュレーター138ステップ生成成功、上流CTest 5/5。実MSE正常、必須再シード時getrandom障害の拒否とラッチ、再起動後正常復帰を追加したCTAP/U2F回帰36/36合格（34099e7）。TPMフォールバック警告なし。試験用資格情報のみ。救済APDU自体、実外部鍵のバックアップ/解除全体、Vault全コマンドの結合障害試験は未実施。
- ローカル検証対象のGitHub blob照合: stage_entropy_credential.py b854ff90a046bf77f38a9dbb0e1ce89e1c9879cf、test-stage-entropy-host.sh 74ebed8615789da27fd9ae2ee57eb6656131d388、test-mse-entropy-host.sh 39430f9c86219122fcf3c1ed82f689840d090bb7、mse_entropy_fault.c de455c497a4fd5c6617a0d2465dbafe731d25e65、ctap_entropy_smoke.py db2217b82e9e06cf1e36adfaa9b63ddc47d45487。KeyCore source artifact 16138520354の内包SHA256照合と主要ステージ/乱数サービスの一致を確認。
- 隔離評価ARM生成run 47993562873成功、artifact-build 393aa6c8e959981a787266b3c5f065dfed9943fb、artifact 16137203447（ZIP SHA256 8c78dcd6002579464f409cac9e7183345a020381a679184177f122cc43d9c0df）。Pico minimal/integrated・SS44 split v2のUF2 SHA256 3/3一致。Flashロード465664/474368/497920B、ALLOC RAM106308/108588/110688B、リンカーcore0=8192B/core1=16384B、ヒープアドレス範囲155832/153552/151452B。容量警告なし。これらは48KiB履歴保存版や実行時高水位の測定ではない。
- 残り: 救済/外部鍵/Vault等の未実施の結合障害試験、全経路監査とManager製品結合（0024/0025/0101）、0071の実機評価。評価版を通常製品へ有効化せず、実資格情報で使用しない。0030は作業中。

## 2026-12-08 Vault登録・救済APDU・外部鍵解除・Managerルートの追加回帰

- da2ce05/985e003: Vault鍵保存・エクスポート前の必須再シード、登録応答完成前の有効化禁止、登録開始後の異常時状態消去を実装。実CTAPの登録開始、不正完了拒否・空保存庫保持、主要源障害の拒否・ラッチ、再起動回復を追加。
- 877545a/a26ed93/06482ff: 救済署名・公開鍵計算前の必須再シード、異常応答消去を実装。隔離乱数ステージ限定のホスト専用CCID構成と実救済APDU試験を追加。ローカルswtpmで公開鍵・署名の独立検証、乱数故障時拒否・ラッチ、再起動後同一鍵による署名の4項目PASS。通常配布版のCCID構成を変更しない。
- 12daf0f/73ada07: ManagerEntropyCaptureの共通HTTP Router接続を追加。応答を通信番号・管理世代・所有者セッションに拘束し、収集開始応答未配送、ログアウト、モード変更、チャネル切断時の取消を検証。Basicは補助供給のみ。GCC/Clang C++14 ASan/UBSan各PASS。通信・認証状態は模擬、実USB/TLS・製品ページ未接続。
- 20343ca/22bc5df: 外部鍵解除失敗時のMSE一回限り状態消費・復号データと鍵キャッシュの消去・ChaChaPoly鍵設定失敗伝播を追加。固定上流の隔離版Linuxビルド138ステップ、上流CTest 5/5、実CTAP/U2F回帰40 PASS（Vault登録およびMSEの不正長・不正タグ後の再利用拒否を含む）。TPMフォールバックなし。旧外部鍵形式の新規拡張・本番CAを要するVault登録成功からエクスポート/インポートまでの全体試験は未実施。
- ローカル試験対象のblob照合: stage-entropy.py bd50c75a3289167ac23ea1e12e80ca17bb795b15、stage_entropy_credential.py 484b0156344c07ccef2cdb6cb2821e36525e75ce、prepare-host-emulator.py ee62104f690dfb3830ab89dcbb34ee59e5782a53、ctap_entropy_smoke.py e0b8500d5644410f9cada3e87e8d8cd99077a294、rescue_entropy_smoke.py c6cdce7c0131ce13961768ed229767983526fa1d、manager_entropy_capture_dispatch.hpp 5d118d64555219efa4e900bd25ae58caf28a9d65、manager_entropy_capture_dispatch.cpp 2289a4927b415cc7e31fda9af76a425b0e042b1c。
- Vault/救済追加後の隔離ARM [47997054654](https://github.com/hatolife/keycore/actions/runs/47997054654) 成功、artifact 16139317295、ZIP SHA256 47998c6a0c7a16c75482abb5a1c0f3daca98826bac90cc9426f20dccd368c7af、UF2 SHA256 3/3一致。Pico minimal/integrated/SS44 split v2のFlashロード466176/474880/498688B、ALLOC RAM106308/108592/110872B。外部鍵解除の追加修正後はartifact-build d5ca60eに生成要求済み（この時点では結果未確認）。
- 残る非実機条件: 外部鍵旧形式/Vaultの全結合と残存暗号経路の最終監査、0024/0025/0101での実Manager通信・UI・製品統合。独立アンカー0092未成立および評価専用ROSCとLWIP/製品保護構成の併用禁止を維持する。未評価乱数源を配布用構成で有効化しない。0071は実機評価専用。0030は作業中。

## 2026-12-08 Vault正常系・外部認証CSR・旧形式降格拒否

- f2acad4/b431761: 正常なX448証明書が既定検証プロファイル（BAD_KEY）とSAN先頭要素の見落しで拒否される問題を修正。既定プロファイルへX448のみ追加し署名・信頼CA・有効期限の検査を維持する。証明書長境界、インポート前の必須再シード、確保した秘密鍵の消去も追加。ホスト専用の一時ECDSA P-256 CA・X448 leafで登録、4暗号方式のエクスポート/インポート、復元資格情報の独立署名検証を含む9項目合格。不正SAN/未信頼CA/改竄タグ/登録保存・export・importの主要源故障を拒否。試験CAのファームウェア混入をコンパイル時に禁止し、製品CAは変更しない。再現は `tests/vault_entropy_roundtrip.py prepare` と `run` を参照。
- 2819cf6/19d7cc2: CSR生成前の必須再シード、暗号API戻り値検査、コンテキスト解放と秘密データ消去を追加。現行PIN保護レコードから旧外部鍵形式への降格を拒否しMSE状態を消費。旧形式暗号化のnonce生成前再シード、ChaChaPoly鍵設定失敗伝播と消去を追加。`tests/vendor_entropy_smoke.py` の実CTAP5項目（CSR署名・公開鍵維持、現行形式降格拒否、正しい暗号文でも外部鍵未登録なら拒否、乱数故障ラッチ、再起動回復）合格。既存旧形式レコードでの正常な有効化/復号/復元とFlash原子性は未確認。
- 固定上流の本番Vault CAはEd448で、固定Mbed TLSで実DERを解析すると -9774 (-0x262e、未知署名OID) となる。試験用CAの合格は本番CA互換の証拠ではない。信頼CAの変更・署名検証省略・独自暗号追加は行わない。Ed448対応の依存と資源の調査が必要。
- ソースartifact 16141465478の内包SHA256照合済み。stage-entropy.py ccc26dc5eb0fac43e48a3fd4ecebec70768df4de、stage_entropy_credential.py f4609cd5c368104de407d8f766dfa3cd8986ee0d、vault_entropy_roundtrip.py 9d5d2adf181fc552a1209740c1debc0d56d30cff、vendor_entropy_smoke.py 27a52144e9def4681c3e6f7e9822407e69c2d79b。固定上流からクリーン再ステージし実Cファイル照合、ホストエミュレーター再ビルド、CTAP/U2F40・Vault9・外部認証5・上流CTest5合格、TPMフォールバックなし。局所回帰はminimal/integratedのGCC/Clang各CTR_DRBGシンボル、Vault19・MSE17・Reset20・PIN pair16・migration26・reject32ケース各2構成合格。
- 前回の外部鍵解除修正後の隔離ARM run 47997633903、artifact 16140370201、ZIP SHA256 a4d15059750dfcd3716c326be441fc1eee90aec2950e2ede85d734bc97d60aad は3/3成功・UF2 SHA256一致。今回の隔離ARM [48000631109](https://github.com/hatolife/keycore/actions/runs/48000631109)、artifact 16140814583、artifact-build cddaf4ddd58f39baa5b4485800f9b0f8be4c7e29、ZIP SHA256 914a33b2be1608359268c837eab104470954b3d3ef112397a0406dd247457162。UF2 3/3照合。Pico minimal/integrated/SS44 split v2 のFlashロード466688/475648/499712B、ALLOC RAM106308/108592/110880B、ヒープアドレス範囲155832/153548/151260B、core0/core1予約8192/16384B。容量警告なし。実行時高水位と48KiB履歴保存構成は別途評価。
- 残り: 本番Ed448 CA互換・旧外部鍵形式の正常経路とFlash確定・残存暗号経路監査、Manager共通UIと0024/0025/0101の製品通信/配線、0071実機評価。隔離評価版を通常製品へ有効化しない。0030は作業中。

## 2026-12-08 Manager物理収集UIの独立実装

- 6ea286c: 所有者ログイン済みSecureページから明示的にマウントする `configurator/manager-entropy-ui.js` を追加。開始・混合終了・取消、同一オリジン空本文POST/CSRF、応答の型・長さ検査、収集開始操作から30秒・通信10秒上限、重複操作拒否、応答消失時の成功表示禁止・自動再送禁止、画面失効/pagehide時の要求中断を実装。生入力の収集/表示やエントロピー量推定を行わない。混合完了応答と通常キー再開は別とし全キー解放を案内する。ブラウザ側の中断だけで本体取消を保証せず、本体の期限・世代/チャネル/所有者失効・安定解放判定に従う。
- `node tests/manager_entropy_ui.js`、既存 `entropy_supplier.js` / `entropy_supplier_timeout.js` の3試験合格。新規回帰はscripts/test-local.shに登録。ローカル/GitHub blob一致: UI f9860631ba0615f2cf16b72a7f2f817076642742、試験 f0302537de213d4142953dde89fba1575fa5ff3b。HTTPS/CSRF拒否、期限、要求中断、開始/終了応答不明、異常本文、二重操作を模擬検証。実ブラウザ・製品Secureページ・実USB/TLSは未接続。製品側でルートと同時に明示有効化し、他の所有者操作との排他とログアウト/モード遷移時のclearを配線する必要がある。
- 本番Vault CA互換の候補として固定上流のENABLE_EDDSAが指定するMbed TLS fork `polhenarejos/mbedtls` の v3.6.7-eddsa を GitHub連携で確認（fc39404125e93ee00e6758605e6c6f2c8db440f1）。oid.cのEd448署名OID/曲線対応とx509_crt.cのEdDSA署名検証分岐を確認した。ただし固定標準版とは別依存であり、実証明書解析/検証、乱数消費経路、Flash/RAM、セキュリティ評価は未完。既存の隔離版ENABLE_EDDSA禁止と通常製品の依存を変更しない。

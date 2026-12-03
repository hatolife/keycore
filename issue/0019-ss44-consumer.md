# 0019 SS44外部プロジェクト導入 (E)

親: [0014 A〜G 実機不要作業](0014-prehardware-a-g.md)
状態: 作業中
進捗: 移管・RAM・起動時復元ARM成功、Flash書込み・製品物理許可・追加設定残り

- [x] 既存SS44 keyboard.json、AGENTS、キーマップを確認。左右各22キー、4x6、COL2ROW、GP29通信。
- [x] SS44の独立ブランチ [keycore-preview](https://github.com/hatolife/ss44/tree/keycore-preview/firmware/keycore) にボード定義、マスター・スレーブのホスト実装、外部CMake利用と試験を追加。
- [x] GCC C++14 ASan/UBSan CTest 1/1 PASS。Vial行優先キー順、Layer-Tapの左右連動、通信断、欠損セルを検証。
- [x] RP2040 GPIO/PIOと実機向けmaster/slaveソース、外部ボードCMake接続を追加。
- [x] GPIO・公開既定配列のGCC/Clang C++14 ASan/UBSanモック各1/1 PASS。
- [x] 固定版Pico SDKによるRP2040-Zero左右ARMビルドとUF2生成。
- [ ] 設定許可/永続化、実機試験。

SS44側コミット ac2f23517388a1c956cb021071dba2289124de56。従来のmain・Vialファームウェア・基板は変更なし。実際の個人設定はコミットしていない。GP5は既存マトリクス列でありPico試作版の設定許可スイッチを流用不可。ボードIDと物理設定許可方式は暫定/未確定。

SS44 keycore-preview 311a95f376caab25d0e0b8c65944f08978874744。左masterはFIDO/Keyboard/Config HID（設定読み取り専用）、右slaveは走査・単線通信のみ。RP2040-Zeroの既存GP29を使用、LEDと競合しないPIO1。UART/CDC標準出力は無効化。公開既定配列を変換し、マウス・QK_BOOTは無効化。個人設定は含まない。KeyCoreに外部ボード接続機能を追加し、生成専用workflowを作成した。実機は未試験。

[run 46710025169](https://github.com/hatolife/keycore/actions/runs/46710025169): KeyCore bb2ae6f760235b92d3e17d8d152ec928dc754533 と SS44 311a95f376caab25d0e0b8c65944f08978874744 の組み合わせで両UF2生成成功。

- ss44-master.uf2 SHA256: `c0a0c8c45458113e0fca8b625105190463449130bcc939416f5018401f634a39`
- ss44-slave.uf2 SHA256: `e4a0f88ad81ba6f057099c06aa365b2d69423faac50ad4c80e5a35a3181a6e05`

生成確認専用。バイナリ保存・公開配布・実機書き込み・Actions上のテストは行っていない。

Board ID対応版 b21af9a6e84fa575ce68bdad0063e8764c45c104 で通常master/slaveおよびFlash予約版masterの再生成成功 (run 46959016966)。設定HIDは引き続き読み取り専用。0015にハッシュを記録した。

設定HIDの接続世代管理・物理許可/左右停止条件の整理を [0048](0048-ss44-configuration-session.md) で追跡する。従来版は読み取り専用を維持する。

0048: 左右の生入力安定解放証拠を任意v2で交換する機能を接続し、既定v1を維持。run 47001535414で通常/予約/v2予約masterとslaveの生成成功。物理設定許可の状態管理はホスト試験済み。GP8候補の所有・LED競合検証、RAM設定許可、Flash永続化・実機は残る。

0048/0049: GP8専用スイッチ・LED競合防止・実SET完了証拠を使う単一キーRAM設定を明示実験版に接続。ホスト統合試験成功、通常版は読取り専用。ARM初回はCプロトタイプ不足で失敗し修正・再生成要求済み。一括設定、Flash永続化、実機は残る。

## 移管方針

[0051](0051-repository-layout.md) に従い、今後SS44のKeyCore版はKeyCoreリポジトリの `keyboards/ss44/` で管理する。次回のSS44固有実装前に移管を優先する。既存の試作ブランチと生成記録は移管元として維持する。専用認証ボタンは必須としない（設定許可用スイッチとは別の話）。既存のBOOTSEL承認は当面維持する。

## 残作業の整理（2026-12-03）

run 47004607991修正版SS44明示RAM版生成成功。0048/0049完了。0051移管・一括設定・Flash永続化を継続する。実機は [0065](0065-keyboard-hardware.md)、[0067](0067-flash-hardware.md)、[0068](0068-split-hardware.md)、[0069](0069-configuration-hardware.md)。

## SS44一括RAM設定接続（2026-12-03）

0051完了後、実験RAM版にPico共通のKeymapTransaction/TransactionFeatureを接続。全220アクション896 bytesのKCKMを使用し、正常commit、CRC不一致、Board ID違い、SET完了証拠なし、物理許可・右側生入力解放証拠・USB世代失効、並行Setを模擬検証した。通常/GCC ASan・UBSan/Clang ASan・UBSanでSS44 CTest各9/9成功。通常版は読み取り専用。Flash未接続、ARM再生成・実機時の割込み停止時間評価は残り。

## SS44起動時復元（2026-12-03）

一括RAM版のARM生成 [47014270937](https://github.com/hatolife/keycore/actions/runs/47014270937) 成功。明示オプション KEYCORE_EXTERNAL_FLASH_RESTORE=1 を既存の予約/v2/実験RAM版かつ移管済みSS44に限定して追加。起動時だけ共通StartupRestoreで全220アクションを復元する。未保存・異機種・容量不一致・core1・初期化後を拒否、正常復元、Flash変更なしを通常/GCC/Clang ASan・UBSan CTest各10/10で確認。通常版と従来RAM版を維持。ARM生成・固定版ステージング試験は残る。

SS44の物理許可は5ms以内の継続サンプル、左右入力停止証拠も鮮度制限がある。Flash消去中の停止による証拠失効を無視して書込みを許可してはならない。消去後の安全な再検査・実行分割の設計/模擬検証は残るため書込み経路は未接続。実機は0067。

## 起動時復元ARM生成結果（2026-12-03）

[47014980012](https://github.com/hatolife/keycore/actions/runs/47014980012) 成功。予約Flash・v2・RAM実験構成の読取り専用復元のみ。SS44の実行時Flash書込み、製品用Tap Dance追加設定、実機は未完了。

## 0058の確定方針反映（2026-12-03）

[0058](0058-ss44-permission-choice.md) の7問を決定済み。製品向け共通物理許可モジュールを実装し、SS44は左側ローカル生物理キー組合せを既定候補とする。専用GPIO/BOOTSELを選択可能とし、既存GP8実験構成を維持する。許可期間・操作単位・物理キー・長押し・同時押し・通知・RAM/Flash承認条件を設定可能とし、保護設定を通常キーマップと分離する。0025の共通権限・Secure再認証を適用し、Secure一般設定のみ追加物理許可を無効化可能、Basicは物理許可必須。未認証右側入力・合成イベント・起動時押下・古い承認からの許可生成を拒否する。FIDO認証と書込みを安全な境界で排他し、Flash中の証拠失効・電源断でも旧確定データを維持する。0015・0063と連携し、0069/0067等で実機検証する。製品実装・ホスト/ARM/実機試験は残る。

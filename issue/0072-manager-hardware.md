# 0072 Managerと実認証器の連携検証

親: [0064 実機検証](0064-hardware-validation.md)
状態: 完了
進捗: 残作業を0110（M3残作業）へ移管し管理上完了。未実施・未合格の受入条件は移管先で継続。

関連: [0024](0024-local-management.md)、[0025](0025-manager-access.md)、[0026](0026-passkey-management.md)、[0027](0027-passkey-metadata.md)、[0028](0028-manager-authentication.md)、[0032](0032-credential-inventory.md)、[0034](0034-keymap-history.md)、[0031](0031-encrypted-backup.md)、[0035](0035-selective-backup.md)

## 前提

Manager・OS認証・CTAP接続・個体照合・履歴実装後。試験用デバイスのみ。

## 完了条件

- [ ] 実CTAP一覧・個別削除・誤PIN・権限不足・誤個体・切断・古い選択の拒否を確認。
- [ ] 台帳照合・メモ・ラベル・復元・RAM試験適用と明示復帰を確認。
- [ ] OS認証とデバイス側PIN/UV・物理承認の独立性を確認。
- [ ] 試験対象コミット・UF2 SHA256・基板版・手順・期待値・実測・合否を記録する。

Pico 1 NCM評価版の初回実機試験を実施済み。失敗時は原因を記録し、実装チケットの再開または修正起票を行う。実アカウント・秘密を使用しない。

## 0061に伴う追加検証

- [ ] Managerで本体履歴・プロファイルの各上限変更、変更前後のFlash概算・残量・増減表示、容量不足の拒否、縮小時の明示確認、別PCからの本体履歴/プロファイル読出し・復元を確認する。実装は0034/0015。

## 2026-12-06 Pico 1 Manager NCM評価版（Windows）

- 利用者報告: USB Composite Device、FIDO HID（MI_00）、Keyboard HID（MI_01）はOK。Network Interface（MI_02）はError、Get-NetAdapterではNot Present、IP未割当。
- ProblemCode 10、ProblemStatus 0x80000005（STATUS_BUFFER_OVERFLOW）、Service UsbNcm、INF usbncm.inf、Class 02/SubClass 0d/Protocol 00。DHCP/HTTP/GP5起動の実通信は未到達。
- 固定TinyUSB 86ad6e56 のNCM NTBパラメーターのwNdbInDivisor/wNdbOutDivisorは1。上流 [#3913](https://github.com/hathach/tinyusb/issues/3913) のWindows互換障害に対する [#3914](https://github.com/hathach/tinyusb/pull/3914)（merge 7b787daa）を既存ステージング処理にバックポートし両方4へ変更。上流の報告とはNTSTATUSが異なるので同一原因と断定しない。固定依存自体は変更しない。
- 単独/保存併用のステージ試験fixtureを更新。回帰実行、修正版ARM/UF2生成、USB再試験、実際の試験ビルドコミットとSHA-256の採取は未実施。

### NTB修正後の再試験とMAC文字列修正（2026-12-06）

- `522d69e` 修正後の利用者報告でもNetwork InterfaceはError/Not Present、MAC表示なし、IP未割当。FIDO/Keyboard/複合USBの列挙はOK。修正後ProblemStatusと実ビルドSHAは未採取。
- 固定Pico Keys SDK `7c5f4d9b` の `tud_descriptor_string_cb` はindex 5で12桁MACを生成した後、共通処理が文字列 `MAC` を追記して15文字（32byte）を返す。Microsoft公開NCMホスト実装 `host/device.cpp` のMAC読取りバッファはWCHAR[12]。初回のSTATUS_BUFFER_OVERFLOWと整合する有力候補。
- `stage-manager-basic.py` でMAC生成直後に長さを設定してreturnし、26byteの文字列記述子を返す。Pico/SS44 NCMステージに限定。固定上流の対象アンカー1件を照合、両構成のfixtureを更新。NTB互換修正は維持する。実機での原因確定・再生成・全回帰は未実施。

## 2026-12-06 Basic NCM評価開始条件

SS44 NCM評価版のARM生成・予約領域検査は完了（run 47629521384）。[SS44 README](../keyboards/ss44/README.md) に生成・接続・承認手順を記載。評価用機材でNCM列挙/DHCP、初期Restricted、物理入場、FIDOと設定操作の排他、RAM適用の読戻し、別承認付きFlash保存、電源再投入復元、切断/期限切れ/配送喪失、実行時RAM余裕を検証する。実行未確認。Secureの前提未成立のため実機のみ残る状態ではない。

### MAC文字列修正後のNCM再試験（2026-12-06）

- 利用者から `f9995f2` 修正後としてWindows PowerShellの実測結果を受領。Network InterfaceはOK、ProblemCode 0、ProblemStatusなし、Get-NetAdapterはUp、MAC取得成功（ローカル管理ユニキャスト）、LinkSpeed 12 Mbps。
- DHCPにより192.168.7.2/30（PrefixOrigin/SuffixOriginともDhcp、AddressState Preferred、有効期間約1時間）を取得。NCM初期化およびDHCPの実通信を合格とする。個体MAC値は記録しない。
- MAC文字列修正前は開始失敗、修正後は成功したことから当該不整合を障害の有力な原因と判断する。NTB修正も維持。USBトレースによる直接確認、実際のビルドコミット・UF2 SHA-256は未採取。
- GP5物理操作によるBasic開始/停止、HTTP画面・キーマップAPI、タイムアウト・切断失効、ネットワーク隔離およびFIDO/Keyboard並行動作は未確認。完了条件は維持する。

### Pico 1 NCM評価版の物理操作変更（2026-12-06）

- 利用者報告: 192.168.7.1へICMP 4/4応答、損失0%、RTT 0〜1ms。GP5長押しを試みた後もTCP 80は接続拒否。操作の継続成立は未確認であり、HTTP側障害との切り分けは未完了。
- 利用者の希望によりPico NCM評価版に限り設定操作をGP5（物理7番）からGP1（物理2番、隣接3番GND）へ変更。keyboard.cppとmanager_ncm_preview.cppで共通ピン定義を使用し、入力・プルアップ初期化と乱数収集排他も一致させる。GP1を使用するため同構成のみUART標準入出力を無効化。通常Pico構成はGP5、SS44は従来定義のまま。
- 3秒長押し、安定解放後の新規操作、FIDO/乱数収集排他、5分期限は変更しない。ステージ試験にUART設定の構成分離の検査を追加。回帰実行・ARM生成・実機試験は未実施。

### 2026-12-06 HTTP切り分け用の自動開始診断版

- GP1/GND操作へ変更後も利用者から接続失敗の報告。物理操作成立とHTTP待受障害を分離するため、Pico NCM読取り専用評価版に限り `KEYCORE_MANAGER_NCM_AUTO_START=1` で自動開始診断UF2を別出力する。通常版・SS44では無効。USBリンク同期後、既存FIDO/乱数の適格性が成立したUSB世代につき一度だけBasicを選択する。5分期限と切断失効を保持し、同一世代で自動再開しない。物理承認試験の合格には使用しない。
- 通常物理操作版は従来GP1の3秒長押しを維持。Basic有効中は既存LEDタスクで1秒周期の2連点滅（150ms点灯×2）。USB/FIDO表示と既存一時点滅を優先。LEDはBasicモード成立の表示であってTCP/HTTP成功ではない。
- 既存読取り専用API以外は追加しない。診断用ビルドは物理入場を省略するため、実資格情報のない試験専用Picoのみで使用。回帰実行、ARM生成、実機試験は未実施。

### 自動開始版の失敗と独立診断（2026-12-06）

- 利用者報告: 自動開始版もHTTP接続不可、LEDは従来の1秒周期。物理操作を省略しても失敗するため、Basic開始の適格条件（NCM世代、乱数、FIDO処理、収集排他）とHTTP待受を個別に検査する。
- 明示自動開始診断版だけ、管理専用netifの8080で固定診断HTTPを提供する。GET /の起動状態コードのみを返し、設定や認証情報は読み出さない。暗号乱数・Basicの許可を必要とせず、既存80番Managerの認可・乱数要件は変更しない。1接続・1024byte受信上限・5秒期限・USB世代失効を適用。診断版以外には含めない。
- LEDコード: 2=Basic有効かつ待受中（物理操作版ではBasic有効）、3=乱数不可、4=FIDO処理、5=乱数収集排他、6=Basicだが待受なし、7=Restricted、8=リンク未成立。既存USB/FIDO表示優先。診断版以外では異常コードを表示しない。ARM/実機未試験。

### 診断版再試験とLED間隔改善（2026-12-06）

- 利用者報告: 8080/80ともTCP接続タイムアウト（各約5秒）。今回のビルドでのDHCP/ICMPは未再確認。点滅回数は判読困難（約2Hzとの目測）で状態コードは未確定。
- LEDコード2〜8は全て250ms点灯・250ms消灯の2Hzに統一し、最後の点灯終了から次の列まで1000msの完全消灯を入れる。コード変化時は列を先頭から開始。自動診断版に限り未マウント表示中も状態コードを表示可能とする。FIDO処理・suspend・既存一時点滅の優先は維持。物理操作版はBasic有効時のみ同じ2連点滅。HTTP・乱数の認可条件は変更しない。
- LED式の点灯数・最終消灯長についてコード2〜8の全周期を検査。ARM生成・実機表示は未確認。

### TCP経路の不整合修正（2026-12-06）

- 利用者報告: LED 2連点滅（診断コード2）、NCM Up、192.168.7.1 ICMP 4/4応答・損失0%、8080 TCP接続は5秒タイムアウト。80番の今回の再接続結果は未採取（前回はタイムアウト）。
- 固定SDK `7c5f4d9b` の `src/usb/lwip/lwipopts.h` は `LWIP_SINGLE_NETIF=1`。固定Pico SDKのlwIP `0a0452b2` では `NETIF_FOREACH` はdefault netifだけを参照し、`netif_add` は一覧登録を省略する。KeyCoreの `ManagerNcmNetif` はdefaultを設定しないため、`tcp_bind_netif` のindexを `tcp_route` → `netif_get_by_index` で解決できず、TCP送信経路が失敗する。DHCPの明示netif送信、ICMP応答は成功し得る。コード上の不整合を確認したが実機での原因確定は再試験待ち。
- Pico/SS44のNCM隔離ステージのみ `LWIP_SINGLE_NETIF=0` に変更。default netif、gateway、IP_FORWARD、管理インターフェース拘束・認可は変更しない。通常版・固定上流ツリーも変更しない。ステージfixtureに3構成の確認を追加。ARM・実機未確認。

### 2026-12-06 本体HTTP配信成功・キーマップ読取りの再試験

- 利用者報告: `ee9fca5` 修正後の自動開始診断版でLED 2連点滅、8080 GET / はHTTP 200・status=2、80 GET / はHTTP 200・HTML 2177byte。ブラウザーで本体UIが表示され、Read keymap操作でRead failed表示。TCP経路修正後のGET配信を合格とする。POSTの実際のヘッダー・応答・UF2 SHA256は未採取。
- HTML応答のReferrer-Policy no-referrerとPOST Origin完全一致検査に不整合の可能性がある。Fetch仕様のOrigin付加規則に合わせHTMLに限りsame-originへ変更。バイナリ応答no-referrer、CSP、Host/Origin/CSRFの完全一致検査、単一論理チャネル、物理承認・期限は維持。Origin nullは拒否する。
- 既存ブラウザー試験はfetchを模擬していたため、ブラウザー自身が生成するOriginを確認する回帰ケースを追加。ローカルChromiumでHTTPナビゲーションを試みたが管理ポリシーで拒否されたためブラウザー実行・ARM・実機は未確認。現時点でPOST障害の原因は確定していない。

### Referrer-Policy修正後の再試験（2026-12-06）

- 利用者のDevTools画面では本体HTMLは200、Read keymap操作のfetchは約5msでfailed、0.0kB。HTTPステータスや要求ヘッダー、詳細エラーは画面から読み取れない。前回修正のみで解消したとは判定しない。試験ビルドSHAは未採取。
- 次は実際のOrigin/Content-Length/Content-Type/CSRFヘッダーの有無と詳細ネットワークエラー、およびUSB再接続後にcurlでGETから同一論理チャネルのPOSTまで連続実行した結果を比較する。CSRF値自体は記録しない。認可条件は変更しない。

### POSTのcurl再現とFIN処理修正（2026-12-06）

- DevToolsのOrigin/Host/Content-Length 0/Content-Type/CSRF形式は正常。利用者のcurl試験でもGETで32桁のトークン取得後POSTがRecv failure: Connection was reset (56)。HTTP応答未取得。ブラウザー固有の原因ではない。トークン値は記録しない。
- Basic TCP受信処理でFIN (p=nullptr)を一律異常切断扱いしていた。GETの最終ACKとFINが同じ受信処理に到着すると、配送完了poll前に論理チャネルが失効し得る。完全な要求の受信後の正常FINは受信方向終了として扱い、既存の応答・ACK・期限・権限検査を継続する。未完成要求のFINやRSTは従来どおり拒否。実際の障害原因は再試験待ち。
- 8080診断応答に80番の受理・配送完了・正常FINカウンターと最終イベントを追加。event: 0未処理、1TCP受理拒否、2論理受理拒否、3受理、4受信不正/途中、5サイズ超過、6要求拒否、7解析完了、8応答準備失敗、9送信失敗、10配送成功、11配送完了失敗、12未完成FIN、13TCPエラー、14受信枠失効、15ACK不整合。秘密値・要求本文は出力しない。
- 最終ACK直後・配送poll前のFINを模擬する回帰試験、診断応答の固定フィールド検査を追加。ARM・実機未確認。

### FIN修正後のGET/POST実機成功（2026-12-06）

- 利用者報告: `8055101` 修正後として、自動開始診断版でGET後 status=2、http_event=10、accepted=1、delivered=1、peer_fin=1。取得したCSRFでPOST /api/v1/keymapを実行し、HTTP 200 OK、application/octet-stream、Content-Length 40、curl終了コード0。POST後 status=2、http_event=10、accepted=2、delivered=2、peer_fin=2。正常FIN処理修正後に従来の接続リセットが解消し、GETから別TCP接続のPOSTまで実機通信成功と判定する。
- 応答長はPico既定2層3キーのKCKM形式（16+4*2*3=40）と一致。実際の応答本文・CRC・Board IDと各アクションの照合は未実施。ブラウザーのRead keymap再試験は未実施。物理操作版の入場/停止・異常系・認証/キーボード並行動作・ビルドSHAとUF2 SHA256も未確認。完了条件は維持する。CSRF値は記録しない。

### ブラウザーによる本体キーマップ読取り成功（2026-12-06）

- 利用者からKeyCore Managerの `Board 5049434f / 2 layers / 3 keys` 表示画面を受領。自動開始診断版のRead keymap操作が成功し、既存JavaScriptのHTTP成功・Content-Type・Content-Length・KCKM magic/version・寸法・CRC32検査を通過したと判定する。Board IDと寸法はPicoの既定値と一致。
- 各キーのアクション値は画面に表示されないため、全アクション内容の照合は未確認。物理操作必須版の入場/停止・期限・負試験、FIDO/Keyboardとの並行動作、書込み/永続化、Secure、SS44、実ビルドSHA/UF2 SHA256も未確認。0072の完了条件は維持する。

### 物理入場失敗とGPIO観測（2026-12-06）

- 利用者報告: 自動開始を無効にした構成では初期から連続点滅（約2Hz）、物理2－3番を1/3/5秒短絡しても変化なし、Web接続不可。初期Restrictedの待受禁止は仕様どおりだが物理入場未成立。原因は未確定。
- Pico NCM物理操作版のLEDを、Restrictedかつリンク成立・操作可能な通常時に1回点滅（250ms点灯、1000ms消灯）、GP1 Lowの間は連続点灯、Basic入場後は2連点滅とする。既存FIDO表示を優先し、認可・ジェスチャーの3秒保持/5ms走査/20ms解放条件は変更しない。
- 明示的な `KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC=1` は物理入場必須の別UF2とし、8080でGPIO番号、生/安定入力、適格性、入力遷移、最大Low観測期間、最大走査間隔、Low中最大間隔、Lowかつ不適格のサンプル数、ジェスチャー成立/Basic選択回数を返す。診断値は認可に使用しない。80番の待受はRestricted中禁止、自動開始/SS44と併用不可、通常構成に8080を含めない。最大Low観測期間は連続電気的Lowの証明ではない。
- ステージ分離と診断固定応答の試験を追加。ARM・実機未確認。

### 物理操作診断版の再試験報告（2026-12-06）

- `a1478e1` の物理診断版の試験案内後、利用者から `Board 5049434f / 2 layers / 3 keys` の表示画面を受領。ブラウザー読取り・CRC・寸法の成功を示す。実際のUF2、物理短絡による入場、LED変化および8080の `fired` / `selected` は画面だけでは確認できないため、物理承認は合格とせず確認待ちとする。
- 初期Restricted、停止、再入場、切断失効、期限、負試験は引き続き未確認。完了条件は維持する。

### 物理入場の診断実測成功（2026-12-06）

- 利用者の8080診断実測: status=2、http_event=10、accepted=2、delivered=2、peer_fin=2、gpio=1、raw=0、stable=0、eligible=1、edges=24、max_low_ms=4602、max_gap_ms=3、max_held_gap_ms=2、blocked_samples=0、fired=1、selected=1。
- 自動開始と排他的なGPIO診断構成の出力および長押し成立・Basic選択の各1回を確認。前回のブラウザー読取り成功画面と整合し、同構成の物理入場と読取りを合格とする。最大観測走査間隔は5ms以内。短絡中の接触不安定は過去の失敗原因候補だが、edgesは複数操作を含み得るため断定しない。長押し/走査条件は維持する。
- LEDの実際の表示変化、停止・再入場、初期/切断/期限失効、短押し拒否、非診断物理版、並行動作、書込み・永続化、Secure、SS44および実ビルドSHA/UF2 SHA256は引き続き未確認。0072全体は作業中とする。

### Pico物理診断版の状態遷移試験（2026-12-06）

利用者の明示的なチェックリスト回答に基づき、以下8項目を合格とする。

- [x] 物理2－3番を4秒短絡するとManagerが停止する。
- [x] LEDが1回点滅に戻る。
- [x] 停止後は80番ポートに接続できない。
- [x] 約1秒の短絡ではManagerが起動しない。
- [x] 4秒短絡すると再入場できる。
- [x] 再入場後にRead keymapが成功する。
- [x] USB抜き差しでRestrictedに戻る。
- [x] 5分経過でManagerが自動停止する。

同じGPIO診断構成での先行試験（物理入場、KCKM読取り、CRC検証）と合わせ、Picoの読取り専用Basic管理経路の基本状態遷移を合格とする。停止後の8080診断カウンターは未採取。非診断物理版で8080が存在しないこと、事前押下保持、FIDO/Keyboardとの並行動作、古いCSRFの再利用拒否、書込み・永続化、Secure、SS44、ビルドコミット・UF2 SHA256は未確認。0072全体の完了条件は維持する。

### Pico非診断版・複合動作試験（2026-12-06）

自動開始・GPIO診断を無効にしたPico NCM評価構成について、利用者の明示的なチェックリスト回答に基づき以下8項目を合格とする。

- [x] 初期状態では80番に接続できない。
- [x] 8080番の診断HTTPに接続できない。
- [x] 4秒短絡するとManagerが起動する。
- [x] Read keymapが成功する。
- [x] Manager利用中もキーボード入力できる。
- [x] Manager利用中もFIDO2認証できる。
- [x] 4秒短絡するとManagerが停止する。
- [x] 停止後もキーボード・FIDO2が動作する。

診断HTTPなしの読取り専用Basic管理経路とFIDO/Keyboardの共存を合格とする。8080への接続不可は実測であり、バイナリからの診断コード除去の独立検証とは区別する。認証待ちとHTTP要求の厳密な重複、物理承認の相互誤認防止、CSRF再利用拒否、書込み・永続化、Secure、SS44、試験ビルドコミット・UF2 SHA256は未確認。実験乱数の安全性評価も未完了。0072全体の完了条件は維持する。

### 非診断版UF2識別と静的メモリ計測（2026-12-06）

- 対象: Pico 1 NCM非診断読取り専用評価版 `build/pico-integrated-entropy-evaluation-manager-ncm-preview/pico_fido.uf2`（直前の8項目合格構成として利用者から報告）。
- SHA256: `92d304843ca39ae838ce438de1108111112419ac6864d959e48b0e6a92ccbecc`。
- UF2: 1138688 bytes、Flash payload/span: 569344 bytes、最高アドレス `0x1008afff`、gap 0、auth予算1048576 bytes、余裕479232 bytes、使用率54.297%、warning none。
- ELF RAM: 容量270336 bytes、配置済み123832 bytes、未配置146504 bytes。内訳 `.ram_vector_table` 192、`.uninitialized_data` 32、`.data` 11468、`.bss` 110092、`.stack1_dummy` 2048 bytes。Flash mapped sections 557640 bytes、その他配置セクションなし。
- ELFのVMA集計は実行時スタック/ヒープ高水位ではない。動的余裕・長時間安定性・厳密な同時負荷は未評価。ビルド時のKeyCoreコミットと実機Flashの独立照合は未採取。UF2ハッシュは報告されたファイルの値として記録する。

[0073](0073-runtime-memory-hardware.md) に静的メモリ基準値を記録。0072全体の完了条件は維持する。

## 2026-12-08 残作業の移管による完了（利用者指示）

本チケットの残作業・全未達条件・未実施試験の担当を[0110](0110-manager-acceptance.md)（M4）へ移管した。これにより旧票は管理上完了とする。上記の未完了チェック・状態記録は移管時点の履歴として保持し、合格に変更しない。新規試験・製品有効化を行ったものではない。以後の実績・不具合・受入結果は移管先へ記録する。

2026-12-08 所属再整理: 移管先はM4からM3残作業の管理親[0112](0112-m3-remaining.md)配下に変更した。旧票の完了状態、試験履歴、移管した条件は維持する。

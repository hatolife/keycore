# 0089 M4 RP2040で実現可能な機能拡張

状態: 作業中
進捗: 0118の16項目中14項目を評価。0082の既定化、0031のagent・Windows試験は未完了。実機は0113で保留、独立保存は0114。

## 現行方針（2026-12-11）

[0118 M4残作業](0118-m4-remaining.md)を現行の作業順・凍結・完了条件の正本とする。旧順序・範囲は履歴。0089は非実機作業と0118の完了をもって完了にできる。実機受入は0113で独立管理し、未検証を合格扱いしない。

## 方針

初期統合版のソース・ホスト検証・ARM生成は到達済み。SS44初期実機受入はM3の0104、追加実機評価はM4の0113に残し、実機合格とはしない。利用者の2026-12-06の指示でMilestone 4に着手する。新規機能の有効化は既存の物理承認・権限・記憶領域境界を維持する。

## 当面の作業順

2026-12-06指定の1 → 4 → 5 → 6 → 3 → 2を維持する。2026-12-08再編により旧第7項目は能力別にM4〜M6へ分割する。

- [ ] 1. 設定永続化・履歴/プロファイルの統合（0015/0034/0082）。既存48KiB構成・各3枠・可変上限を維持する。
- [ ] 2. パスキー管理・TOTP/HOTP（0024/0021等）。
- [ ] 3. 暗号化バックアップ・復元・移行（0024/0031等）。
- [ ] 4. 入力拡張（Combo/Macro/One Shot/Key Override/NKRO、0077〜0081）および未対応のVial設定。
- [ ] 5. Secure通信・所有者認証・機密データ保護（0025/0028/0031/0033）。
- [ ] 6. セキュリティ負試験・乱数評価・秘密寿命・RAM計測（0030/0067/0071/0073/0074等）。静的RAM未配置約32.6KiBを基準とし、実行時余裕は別計測。
- [ ] RP2040対応追加候補: 単色LED（0085）、手動失効支援（0076）、限定保管庫（0036）、周辺機器（0094）、外部認証器/クライアント（0095）、保護保存成立性（0098）。未確定候補は必須としない。
- RP2350固有範囲は[0090 M5](0090-rp2350-expansion.md)、両MCU単体で困難な範囲は[0091 M6](0091-advanced-expansion.md)へ移管する。

この順序を主作業の優先順位とする。パスキー管理・OATH・暗号化バックアップの実装に不可欠な認証・保護ストア・暗号・乱数・検証は必要最小限の前提作業として先行可能だが、Secureの成立前に機密操作をBasicへ降格・公開しない。前提が不足する場合は独立して実装・検証可能な範囲を先行し、製品有効化は必要条件が成立するまで保留する。既存チケットの親子関係は変更しない。初期実機受入は0104、M4追加実機評価は0113で追跡する。Milestone 4は継続的な拡張段階とし、全候補を一括で完成扱いしない。

## M4の範囲（2026-12-08再編）

RP2040で実装できる共通機能、既存安全条件を満たす製品構成、ホスト/ARM検証を対象とする。Secure・パスキー・OATH・バックアップの実装を継続し、高頻度独立アンカーは0092、RP2040外部候補の成立性は0098で追跡する。前提未成立の機密機能は無効のまま、未達範囲・移管先を記録する。共通実装完了と製品有効化を混同しない。RP2350固有保護・容量拡張は0090、両MCU単体で困難な保証は0091。既存試験結果と状態を維持し、実機は0064。外部部品・不可逆設定は別途判断する。

## 最初の統合作業（2026-12-06）

SS44の既存Basic編集ページとNCM実配線に `/api/v1/history-diagnostic` の読取り専用ルートを追加。設定編集・明示保存と同じアクセス・共有Coordinator・HTTP交換を使う。op20/21/22以外は拒否し、FIDO中の取得を拒否、読取りによるFlash操作なし、保存後の改訂・件数更新と旧改訂の拒否を確認。既存履歴JSのfetchはsame-originに修正して生成HTML/CSPハッシュを同期した。初期統合生成ソース996e98e（変更前6ファイルのGit blob一致）に差分を適用し、Clang ASan/UBSan SS44 CTest 30/30、Node.js履歴通信試験、HTML生成同期検査が成功。現用編集ページへの履歴一覧UI、個別履歴操作の製品配線、ARM生成と実機確認は未実施。固定応答バッファ・Flash予約容量は変更しない。

### 検証の追加と次の実装境界

実装コミット `1f90efda21d89c87788dd5afbb3bae2263d06490` の変更6ファイルはローカル試験済みblob SHAと一致。共通C++のmanager_http_history_ui 1/1と、その実HTTP応答を標準入力に用いるNode.js生成ページ試験も成功。ARM生成は [run 47642165263](https://github.com/hatolife/KeyCore/actions/runs/47642165263) に要求した（記録時点で生成中、成否未確定）。

次は現用編集ページと既存履歴UIの結合、一覧取得と編集・保存の排他、ページ失効時の消去。現用HTMLは16358/16384B。既存履歴JSをそのまま追加すると上限を超えるため、固定応答枠を無条件で増やさず、静的HTMLのFlashからの分割送信等と比較する。現在の実装はAPI接続までであり一覧UI統合は未完了。

## 2026-12-06 履歴管理の製品統合

- cfecf86: Basic編集画面と履歴画面を別ページで接続。CSRF付きPOSTによる明示終了の配送成功時だけ旧チャネルを失効させ、新規GETで別トークンを発行する。未保存編集・予約・通信中は画面切替不可。旧予約取消、旧トークン拒否、失敗配送時の旧チャネル維持をホスト検証。実ブラウザTCPタイミングは未試験。
- 1a3917c: 名称変更・複製・保護・現用切替・履歴復元・削除・容量変更を既存history-prepare/commit/status/cancelと共有物理承認へ接続。実SS44クラスと模擬Flashの結合試験で改訂照合、未保存RAM・無承認・現用/保護削除の拒否、応答未配送時の書込み禁止、確定後キーとTap Danceの切替を確認。
- 8c39c94: 履歴専用管理画面を生成。操作内容・変更前後の容量概算・削除対象を表示し、明示予約後の物理承認を要求。確定通信失敗時は再送せず結果確認。生成JSの模擬DOM/HTTP試験で保護削除拒否、縮小時選択、予約取消、通信失敗・結果照会、画面切替を確認。既存読取り専用ページは維持。HTML本文は編集16368B、履歴編集14587B、旧履歴11573B（上限16384B）。応答RAM枠・Flash予約領域は変更なし。
- Clang C++14 SS44 ASan/UBSan 30/30、共通HTTP関連GCC C++14 3/3、Node.js履歴通信・旧配信ページ・新管理画面・設定編集画面の模擬試験、HTML生成同期合格。試験した差分のGit blobを照合済み。前回のAPIのみのARM生成 [47642165263](https://github.com/hatolife/KeyCore/actions/runs/47642165263) は成功。今回のARM生成 [47644260569](https://github.com/hatolife/KeyCore/actions/runs/47644260569) は要求済み、記録時点で成否未確定。

残りは履歴からのFlash非書込みRAM試験適用・差分確認、実ブラウザ通信・実機保存復元/電断、実行時RAM等。復元確定はRAM試験適用とは区別し、実機合格を宣言しない。実機は0064配下で追跡する。

## 2026-12-06 静的Flash分割送信

68c9ed0: SS44 Basic Managerの静的本文をFlashから借用し、ヘッダーとCSRFをRAMに構築して順次送信する。静的本文上限は256KiB（暫定、Flash予算・通信期限は別制約）。応答RAM枠16896→5120B。動的APIは従来の16KiB論理上限と実バッファ上限を維持し、SS44の実効本文容量は4608B。既存Pico/TLS連続応答、CSRF/CSP・送信直前許可・ACK/配送完了・失効時消去を維持。個別CSS/JS配信は未追加。模擬TCPで32768Bの静的送信と途中失効・ACK待ちを確認。ARM生成 [47645277845](https://github.com/hatolife/KeyCore/actions/runs/47645277845) 成功（実装68c9ed0、生成e6891e6）。比較対象の履歴管理ARM [47644260569](https://github.com/hatolife/KeyCore/actions/runs/47644260569) も成功。両ZIP SHA256、内側UF2 SHA256、48KiB予約境界を照合。Flash payload 700928→701952B、静的RAM 237020→225252B（11768B削減）、未配置領域45084B。実行時ピークと実USB/ブラウザは未測定。

## 2026-12-06 OATH登録形式の共通化

5c7bfc1: KCOA v1の672B登録候補をJSから生成しC++14で検証する。方式・HMAC種類・桁数・周期/カウンター、16〜128Bシード、issuer/account各256B以内の正規UTF-8・制御文字禁止、未使用領域ゼロを検査する。C++は借用ビューのみ、JSは呼出し元が候補を消去する。秘密の平文永続保存・外部APIは追加しない。GCC/Clang ASan/UBSan、Node→C++相互運用試験成功。製品固定ID・保護保存・Secure登録・出力処理は未接続。

## 2026-12-06 履歴RAM試験適用API

800a5ca: 確定済み履歴/プロファイルの画像を改訂とIDで指定して取得するhistory-imageをSS44の設定管理に接続。共有Flash読取り排他・保存状態・世代/権限を検証し、失敗出力を消去する。取得したKCHIを既存の比較付きRAM適用と物理承認へ渡す。実SS44クラス＋模擬Flashで過去設定に切替、元の画像へ復帰、キー/Tap Dance切替、Flash書込み回数・確定改訂不変、旧改訂/FIDO競合拒否を確認。共通109/109、SS44 30/30 Clang C++14 ASan/UBSan成功（ローカル、変更blob一致）。履歴画面の試験適用/差分/取消操作は未接続。最新変更のARM生成・実機は未確認。

利用者の追加指示により主優先順位は保持しつつ、依存しないパスキー・OATH・バックアップ・入力拡張も並行して進める。機密処理はSecure・保護保存が成立するまで有効化しない。

## 2026-12-07 履歴のRAM試験適用UI

5566d29/86d2ccc: 履歴画面で現用RAMと選択履歴画像を取得し、共通KCHI Codecで検査・差分表示する。既存の比較付き予約・物理承認・RAM適用・全画像読戻しを再利用する。試験中は確定履歴操作を禁止し、元のRAMへ復帰するか、試験設定を維持して明示保存可能な編集画面に移る。結果不明時は確定を再送せずRAM読取りで確認する。画面離脱で元画像を失う旨を表示し、再起動による確定設定復帰を案内する。履歴画面は約26KiB、静的分割送信を利用し応答RAM枠を増やさない。模擬DOM/HTTP試験成功。送信回数上限を旧ページ前提の150回から静的上限に基づく値へ変更後、SS44 CTest 30/30成功。共通CTest 109/109成功。生成同期検査と変更ファイルblob照合済み。前回ARM生成 run 47646434295 成功。今回の最新ARM生成・実ブラウザ通信・実機試験は未確認。実行時RAM評価、Flash電断/寿命等は別途追跡する。

## 2026-12-07 OATH保存レコードの一覧とカウンター境界

6030cfc: KCOAの登録候補と保存済みレコードを区別し、HOTPの最終カウンターから枯渇状態への遷移を許容する。枯渇値での新規登録・コード取得用カウンター更新は禁止する。シード・内部カウンターを含めない一覧用メタデータへの投影、旧値比較付きの一時画像更新を追加。GCC/Clang C++14 ASan/UBSan、JS登録形式相互運用を確認。暗号化保存の原子性・認証・世代拘束は既存保存庫/取得処理が担当し、単独の画像更新を永続化成功と扱わない。製品APIは追加していない。

## 2026-12-07 OATH取得処理の共通結合

000eb9a: OathRecordOutputを追加し、認証済み固定IDの借用レコード、出力権限・5秒間隔・生存検査とHMAC計算コールバックを結合。HOTPは同じ保存世代と旧カウンターを照合し原子的な保存が確定した場合だけ出力可能。保存不明時は出力せずカウンターを巻き戻さない。TOTPは推定ミリ秒時刻の誤差区間がステップ境界を跨ぐ場合に拒否する暫定安全側方針。桁数範囲、不正形式、未選択方式、カウンター枯渇、保存中の権限失効を検査する。GCC/Clang C++14 ASan/UBSanの局所試験合格。計算・認証済み保存庫は模擬であり、実HMAC/AEAD/永続CASおよび製品HTTP/HID入口は未接続。既存OTP計算・保存庫を再利用する接続が次工程。

## 2026-12-07 独立CMリースのFIDO世代拘束

2c967ed: CM認証成功時の標準FIDO世代を保持し、別のFIDO開始以降は同じ所有者セッションでもgrant/leaseを利用不能とする。借用中のstillAuthorizedは破壊的な消去をせず拒否し、poll/lease/grantForでProviderをinvalidateする。再CM認証を要求し、FIDO競合中は再認証も拒否する。GCC/Clang C++14 ASan/UBSanで独立単体試験合格。共通CTestに登録。既存Mbed TLS依存のCM backend試験の期待値を修正したが、固定版依存がローカルにないため同試験・実CTAP再試験は未実行。製品Provider・全FIDO入口の結合と実鍵消去は未完成。実ユーザーの認証情報には触れていない。

## 2026-12-07 単一履歴の認証付きバックアップ読取り境界

a68c177: ManagerHistoryBackupSourceを既存SS44 HistoryApprovalStoreのreadCommittedHistoryEntryへ結合。VerifiedHttps・所有者セッション・ExportBackup専用の一回限り再認証・改訂/対象ID・個体・30秒期限・FIDO世代に拘束し、共通Coordinatorの読取り排他下でKCEを暗号化Sinkへ借用する。平文作業枠は呼出し側の2032Bを使用し成功/失敗とも消去。Sinkは信頼済み内部処理のみ、候補公開はwithEntry成功後、失敗時は破棄する。HTTPルートは未登録、全履歴の大容量出力を追加せず、平文ファイル保存・機密シード/鍵出力なし。実SS44クラスと模擬Flash、模擬SinkのClang ASan/UBSan試験合格（Basic・未認証・再認証不足・別接続・再送・FIDO世代変更・期限・旧改訂・途中ロック拒否、Flash書込みなし、平文消去）。実OpenPGP接続・製品通信・全履歴輸送・部分復元の原子的反映・実機は未完成。

## 2026-12-07 履歴RAM試験UIのARM生成確認

[run 47725353923](https://github.com/hatolife/KeyCore/actions/runs/47725353923) 成功、生成専用commit 49deb24237e3067727eba1f469be866b35af7de1（main 6625509相当）。artifact 16019307840、ZIP SHA256 334510cfee5bd3ab9c223dd838fe0d01dad0eebb206a31692bb64e5379643774、UF2 SHA256 0d8c2c4948e9aea9cbdd5e1c035e64491d96234ca93ca08ccf14dd4dba8fc8a1。一致を確認。48KiB予約境界2799ブロックPASS。Flash 716544/999424B、静的RAM225260/270336B（未配置45076B）。実ブラウザ通信、実機の保存・復元、実行時ピークは未確認。

### 今回の回帰

前回生成ソース49deb242のZIP・内側SHA256を確認し展開、今回3実装の変更blobを照合して反映したローカルソースでClang C++14 ASan/UBSan共通CTest 111/111、SS44 CTest 30/30 PASS。新規OATH/CM単体はGCCでもASan/UBSan PASS。Node.js Manager履歴/設定・OATH登録・パスキーUI・バックアップ文書、JS/C++ KCOAとPython/C++ KCH/KCE相互運用、HTML生成同期PASS。実暗号依存のCM backend/実CTAP、OpenPGP暗号往復の再実行は今回対象外。今回の内部機密サービスは製品に未登録であり、ARM生成や実機での機能動作を保証しない。

## 2026-12-07 NKRO選択式統合評価版

7a961f5/de1e8af/51c9def: 既存Hidの参照カウントを共有しUsage 0x04〜0xdfの220bitと8bit修飾から29Bレポートを生成。Boot 8Bでは既存6KROのロールオーバーを維持する。NKROキューの形式切替では未送信履歴を破棄し現用状態を再送する。記述子はC/C++で共用、Report IDなし、LED出力1B、キーボードEP32B。GET_REPORTはキーボード入力のみ対応、FIDO/設定HID入口は既存経路を維持。SS44 Masterの出力にのみ接続し物理承認の入力源は変更しない。既定は6KROのまま。`KEYCORE_SS44_NKRO_PREVIEW=1 sh scripts/build-ss44-initial.sh` で独立したunified-nkro成果物を生成する。実験乱数構成との組合せは拒否する。

固定ソース49deb242のアーカイブと変更ファイルのblob SHA照合済み。GCC/Clang C++14 ASan/UBSanの共通NKRO試験、記述子の入出力ビット長、選択/非選択と依存検査、重複キー/修飾、キュー溢れ、Boot切替・再送に合格。SS44の左右4+4キー・取消・解放を含むClang ASan/UBSan CTest 31/31（従来30件は従来構成、新規1件のみNKRO選択）成功。Pythonモジュール選択5/5・ステージ2/2、固定上流の隔離コピーに通常設定HIDとNCMの両方でステージ成功。ARM生成・実USB/OS/BIOS・実FIDO同時動作・実レポート遅延は未確認。NKRO版は試験専用とする。

## 2026-12-07 OATH実暗号化保存庫との接続

75c1912/c676316: KCOAアルゴリズム番号を固定Mbed TLSの既存HMAC実装に接続。OathVaultRecordStoreは解除済みDEKと許可を借用し、認証済みスナップショットから対象固定IDだけを選ぶ。HOTPは同一借用内で一度だけ旧値・保存世代を照合し、既存VaultAnchoredSnapshotStoreの比較交換で確定後に出力する。失敗/結果不明なら出力しない。固定上流アーカイブ15977154501のSHA256SUMS照合・内側upstream-lock一致。Mbed TLS 3.6.7をソースから生成。RFC HMAC/TOTP 3種とHOTPをGCC/Clang C++14 ASan/UBSanで合格。暗号化スナップショット結合では実AES-256-GCM/HKDF/HMACを使用し、模擬Flash・アンカーで書込み中断、旧値拒否、結果不明後の停止、再起動後の確定カウンター、旧Flash画像拒否、他レコード保持、シード平文非収録を確認。乱数・Flash・独立アンカーは試験用。全体のアンカー巻戻し耐性や実行時RAM、HOTP毎回保存のFlash寿命は未保証。製品登録管理・Secure/HID/時刻同期・実ストア結合は未完成。

## 2026-12-07 CMバックエンド再試験

2c967edの変更ファイルblob一致を確認し、固定上流アーカイブ15977154501のMbed TLS 3.6.7をローカル生成。実暗号ライブラリを用いたmanager_cm_backend.cppはGCC/Clang C++14 ASan/UBSanともPASS。Provider/CTAP接続は既存の模擬契約のまま。実CTAPと製品Secure通信の再試験は未実施。

## 2026-12-07 NKRO生成と残る入力拡張の共通実装

38632cb: 最大64物理キー、最大16組合せ、各2〜4キー、期限1〜100msの固定容量暫定仕様。レイヤー条件、左右共通キーID、期限切れ・途中解放・無関係キー押下時の通常入力転送、取消時に未確定タップを生成しない処理と確定出力解放を実装。重複する組合せ（同じレイヤー）を拒否し、同時に1組だけを判定する。保留キーの時刻は転送時刻とするためTap/Hold判定の遅延評価が必要。下流へ古い時刻を逆流させない。入力前段への接続・物理承認経路の分離・動的設定・Vial移行・ARM/実機未実施。

4a7958d: 最大64命令、同時8論理アクション、1待機5秒・総待機20秒、全実行30秒の暫定制限。開始前に押下解放の整合を検証し固定領域へコピー、送信準備時に最大1出力/tick、取消時に自身の押下分だけ解放。未選択時は対象外。通常マクロに機密情報を保存する仕様は追加しない。SS44トリガー・実HIDペーシング・通信断接続・定型文/繰返し・動的設定/Vial/ARM/実機は未実施。

b54d005: OneShotBindingでレイヤーの一時解決と通常キーへの修飾合成、OneShotで予約・期限・取消を実装。複数修飾を合成、レイヤーは最後の指定。対象キー決定と押下解放のBinding保持はボード側の責務。既存レイヤー参照カウントを維持。SS44トリガー/Mod Tap/Tap Dance競合と動的設定・Vial・ARM/実機は未接続。

b54d005: 安定出力スロット単位で押下時に修飾/レイヤー条件を評価し置換を固定、解放時に同じ論理出力を解放。置換中の修飾抑制と強制修飾、複数スロット、取消を共通化。ボードの出力スロット割当とレポート修飾への適用、モジュール間順序、動的設定・Vial・ARM/実機は未接続。

NKRO固定依存ARM生成 [47729806405](https://github.com/hatolife/KeyCore/actions/runs/47729806405) 成功。生成専用commit 836d2fc8b7beb2a393df7c8dccfba1c4c5bd3146（main 479cd4d相当）、artifact 16021311644、ZIP SHA256 5674a7b827c2c9af2be2232b80cd82ee8e5847a0544d7b2d637116d7921f4383、UF2 SHA256 34cbc6647b97d0803ff9a1cd506e40ee4a15c7101d352f03a0625fac4f86799f を照合。48KiB予約領域2771ブロックPASS。Flash payload 709376/999424B、静的RAM 225988/270336B（未配置44348B）。実行時ピーク・実USB、OS/BIOS、FIDO同時動作は未確認。既定6KROを維持。

固定ソース836d2fcの取得ZIPと内側SHA256を照合し展開。4モジュール8ファイルおよびCMake・選択試験のblobはmain 38632cbの対象内容と一致。各モジュールGCC/Clang C++14 -Wall -Wextra -Werror -pedantic ASan/UBSan合格、Pythonモジュール選択6/6（選択構成の4実行テスト・NKRO含む）合格。Clang ASan/UBSan共通CTest 111/111、SS44 CTest 31/31（NKRO選択時）合格。SS44に新4モジュールの実入力処理を接続した試験ではない。今回の変更は新規共通処理と選択設定のみ。

次はSS44で既存Tap/Hold/Danceの入出力と接続し、共通設定画像とManager/Vial移行へ結合する。未対応の設定は明示する。機密サービスの製品公開はSecure/保護保存を満たすまで行わない。

## 2026-12-07 SS44入力統合

da80027/ca3a41a: Combo/Macroを選択式SS44入力処理・評価起動割当・USB送信制御へ接続。a29fb4e/d3ffda2: 通常/Tap Dance/Macroの安定論理出力スロット、One Shot予約参照、Override元修飾の分離。1c8e0a8: One Shot/Key OverrideのSS44入力統合、単独および全5モジュール併用ホスト試験。One Shotは非Dual通常キーのみ消費、最大8トリガー・Override最大32ルール。機密サービス未変更。

固定取得ソースと対象変更blobを照合しローカル試験。GCC/Clang C++14厳格警告・ASan/UBSanで単独/併用試験合格、Clang ASan/UBSan共通112/112、SS44 34/34合格。既定構成は変更しない。設定保存画像・Manager動的設定・Vial移行は未統合。

Combo/Macro/NKRO評価ARM生成 [47774861994](https://github.com/hatolife/KeyCore/actions/runs/47774861994) 成功。生成専用commit abb314686801345ed8e367f46d875c9520a20471（main ca3a41a相当）、artifact 16039927476、ZIP SHA256 9b9f058d7305b75a888108658fe3a42b8e71001227e57db682303dca6aee78b2、UF2 SHA256 413188ded7da071354d5af6740cab908f988c9103a895c4408f54de8ca7f5599、48KiB予約境界2810ブロックPASS。Flash 719360/999424B、静的RAM 227348/270336B（未配置42988B）。One Shot/Override統合後の生成ではない。実機・遅延・実行時RAMピーク未確認。

## 2026-12-07 全5入力拡張の評価ビルド

5046394: One Shot/Key Overrideの明示選択CMake・起動割当・生成スクリプトを追加。右ID30はOne Shot Shift（1000ms）、基本レイヤーのShift+H（ID29）をF15へ置換する。評価割当のみで通常版・保存画像・物理承認経路は変更しない。f1dd0ac: USB世代失効/FIDO承認開始でOne Shot予約を破棄し、押下中の重複イベントで再予約しない試験を追加。

固定ソース07436b6のZIP SHA256と内側チェックサム、9変更blob/モードを照合。Clang C++14厳格警告・ASan/UBSan SS44 CTest 34/34成功。追加修正後は変更2blob一致、Clang対象2/2・GCC対象4/4合格。シェル構文検査合格。実機未確認。

全5機能評価版の固定依存ARM生成 [47778463071](https://github.com/hatolife/keycore/actions/runs/47778463071) 成功。生成専用commit 07436b66ed50418fafcd3789e10bc9e06a357f07（main 5046394相当）、artifact 16041782452。ZIP SHA256 6e9e826c21ad504d90afd8d9e906aba3d6843c05f077a6f2b93371ef6b835da1、UF2 SHA256 81e55fb97875e0bbcfb26830250802c021b23c5f76620fd6e8a9b66922c5ba88 を照合。48KiB予約境界2831ブロックPASS。Flash payload 724736/999424B、静的RAM 228428/270336B（未配置41908B）。実行時ピーク、実USB・入力遅延、物理承認との同時動作は未評価。世代失効修正後の再生成 [47779058593](https://github.com/hatolife/keycore/actions/runs/47779058593) は要求済み、記録時点で成否未確定。Manager動的設定・設定画像・Vial移行は未接続。

## 2026-12-07 入力拡張の動的設定・可変長履歴の基盤

前回のUSB世代失効修正版ARM生成 [47779058593](https://github.com/hatolife/keycore/actions/runs/47779058593) 成功。生成専用commit 7a0aae05e2c4e36ad55206e96b639e68b9a3adc8（main f1dd0ac相当）、artifact 16040694954。ZIP SHA256 4224bfe65cd630ad6172418dbb9494ce90460b6296a86648bbc93313309e92eb、UF2 SHA256 a2aeb2b992f9ac01a4e9df600dba942e3ec8ff481979aae310117df08a6e7c9b、48KiB境界2829ブロックPASS。Flash payload 724224/999424B、静的RAM 228428/270336B、未配置41908B。実行時ピークと実機は未確認。

cc23388/dacb960/344364d: KCIX v1（24〜1112B）の共通C++/JS形式、全件検証、一括RAM適用と全設定読戻し。旧Macro→新Comboなどの割当交換を検証後に実行し、同一文脈・全入力停止・承認済みを前提とする。設定用物理キーは固定除外、実効FIDO承認キーは信頼済み呼出し側で指定する。NKROはビルド時選択。実行状態・物理承認・機密情報を画像に含めない。HTTP入口、世代/権限の実配線、Vial移行は未接続。

489950a: 既存20KiB×2バンク＋旧8KiBの配置、20192BジャーナルPayloadを変えない可変長KCH v2候補。64Bの管理情報にKCKM/KCTD/KCIXの実サイズを詰め、枠数と総バイト数を別検査する。旧10枠のID・名称・保護/復旧フラグを維持してRAM変換し、旧形式では拡張なしと扱う。最大設定6枠18704B、7枠21816Bは容量超過として拒否。10枠の旧空Dance例9792B。自動削除・製品Flash更新・自動移行はしない。新形式確定後に旧ファームウェアが読めないため移行・復旧/ダウングレード方針を別途確定する。

固定ソース7a0aae0のZIP SHA256/内側チェックサムを照合し、実装各コミットの変更blobとローカル試験ソース一致を確認。GCC/Clang C++14厳格警告・ASan/UBSan KCIX、相互運用、可変長履歴の局所試験合格。Clang SS44 CTest 34/34、GCC/Clang拡張4/4、モジュール選択8/8合格。旧KCH v1からv2への模擬ジャーナル保存を105段階の境界（0〜105）で中断し、確定前は旧、確定後は新Payloadが読み取れることを確認。実Flash/電断・寿命、製品保存・履歴編集・バックアップ接続と実行時RAMは未確認。新規実装のARM生成 [47784074364](https://github.com/hatolife/keycore/actions/runs/47784074364) 要求済み、記録時点で未確認。

### 入力拡張設定基盤追加後のARM・回帰確認

[47784074364](https://github.com/hatolife/keycore/actions/runs/47784074364) 成功。生成専用commit 092c2ba64816dfd7ac2059f4bdd260fa05f20e09（main 489950a相当）、artifact 16044420225、ZIP SHA256 8cde267e6eb585724562c7d21bb89aef0f9112f0fd1ddecc6ef511db86624022、UF2 SHA256 b3b2881033d8742e24f0dbfd9fce2ad9e79ca3a427eb03f74c25263fb42f5e3b を照合。48KiB予約境界2827ブロックPASS。Flash 723712/999424B、静的RAM 228428/270336B（未配置41908B）。同runの固定ソースartifact 16044141794のZIP SHA256 911008a8cd5b73d7fea07bd54131fe4da9790185bd3ccf70ee98278834656872、内側チェックサムを照合し、12変更実装/試験ファイルがローカル試験ソースとバイト一致することを確認。Clang C++14 ASan/UBSan 共通CTest 112/112、SS44 34/34、モジュール選択8/8、チケット一覧再生成blob一致。KCIX内部適用・KCH v2候補は製品入口から未使用であり、統合後のRAMピーク/Flash保存/実機動作を保証しない。

## 2026-12-07 可変長履歴の保存・復元基盤

- 5c7060a: KCH v1借用ビュー、同一Payload内の明示移行、既存二重バンクへの段階保存、改訂照合、履歴保持。容量超過や履歴満杯で自動削除しない。最新の外側有効画像が意味的に不正な場合は旧画像へ黙って戻さない。
- 623829c: SS44実MasterのKCKM/KCTD/KCIX一括復元・適用・比較。旧形式の拡張なしでは固定評価割当も解除する。稼働中は入力停止と上位承認が必要。
- 75fd842: 履歴編集規則を共通化し、v2の名称/保護/複製/切替/復元/削除/容量変更を実装。実バイト超過拒否、明示削除、KCIX保持を確認。
- a8c70da: 既存HistoryBankFlash・共有Flash排他と接続。実SS44旧保存コードで作成したv1を移行し、KCIXを保存、再起動相当の復元と入力出力を確認。コミット後の排他解除失敗はCommitUncertainとして再起動まで書込みを停止する。
- 22071f9: 全履歴のKCIX長が0の場合だけ明示承認と改訂照合によるv1復帰を許可する。拡張データを削除して戻す操作は提供しない。10枠の往復で改訂以外の旧画像バイト一致、旧SS44保存コードで復帰後の読み書き、v2のまま旧保存コードを使った際の書込み拒否を確認。

検証: GCC/Clang C++14 ASan/UBSan対象試験合格。Clang共通CTest 112/112、SS44 35/35、モジュール選択8/8。既存106中断条件試験も維持。各実装commitの変更blobはローカル試験ソースと一致。ARM回帰生成はartifact-build 97d95eca17321e60d7a15fa3948261e67aa5c645（main 22071f9相当）に要求。

未完了: 現行製品のmaster.cppは旧HistoryApprovalStoreを使用している。新サービスは模擬Flashでの結合試験段階であり、空Flash・旧8KiBのみの導入、製品起動/共有承認Coordinator/Manager接続、保存後のRAM切替、バックアップ/Vial、実行時RAM・実Flash/電断は残る。v2の実機保存や更新を許可したものではない。

## 2026-12-07 初期化・全設定承認とManager接続基盤

- fc202f3: ジャーナルの正常/未確定/異常を区別。空Flashと旧8KiBからの明示初期化、初回保存中断後の再試行、破損/I/O異常時の拒否、旧領域保持を確認。
- e1381cd: SS44可変長履歴の保存制御を追加。RAM設定拘束、確定画像の全読戻し、履歴切替後RAM反映、CommitUncertain時の再起動までの禁止を試験。
- d28deab: KCHI v2承認画像(SS44 3072B)と通常保存予約。KCIXだけの変更でも再承認が必要。旧版への暗黙フォールバックなし。
- 2a16303: 全設定RAMトランザクション。基準画像/接続世代/候補画像の検証、実Masterの入力出力をホストで確認。
- 1ed9fb2: KCHI v2のHTTP準備を基準3072Bと候補3080Bに分割。4096B上限維持。候補全体の受信と検証、同一チャネル/世代/FIDO世代、基準応答配送、期限の検査後だけ物理承認を予約。従来画像の経路は維持。
- d308515: 確定履歴の診断情報、ManagerHistoryWriteとの編集/容量変更接続。確認番号と全確定画像/編集内容/改訂を拘束し、再使用やRAM変更を拒否。別の全履歴バッファは追加しない。

検証: Clang C++14 ASan/UBSan 共通112/112、SS44 35/35、モジュール選択8/8、GCC/Clang対象結合試験PASS。旧8KiB/空Flash/移行/復元は模擬Flash。前回のARM回帰生成 [47791620118](https://github.com/hatolife/keycore/actions/runs/47791620118) は成功。今回の実装はまだ製品master.cppから選択しない。実際のHTTP通信/USB/Flash/電断、RAMピーク、新形式の画面/明示移行操作、履歴画像の読出し、Vial/バックアップは未完了。旧製品ストアの通常動作を変更しない。

## 2026-12-07 SS44可変長履歴評価構成とManager UI

- 4646328/a960aed: 個体ID拘束、確定履歴KCHI v2読出し、SS44 master/NCMに明示評価構成を接続。通常構成は維持する。
- 6f7e1d4/63adcc5/f41c852: KCHI v1/v2編集と分割HTTP、KCIX JSON編集、物理承認付き移行・復帰、実使用容量表示。v1のVial変換画像を読み込む際は現用KCIXを保持する。Vial拡張の直接変換は未実装。
- b0ed12a/1793751: 拡張HTMLの全応答ホスト試験容量を16384Bへ更新し、5120B分割配信を検証。実機の応答作業領域は拡張しない。

検証: Clang C++14 ASan/UBSan 共通112/112・SS44 35/35、モジュール選択8/8、生成UI整合性と新旧Node模擬画面試験PASS。最初の統合ARM生成 [47814878543](https://github.com/hatolife/keycore/actions/runs/47814878543) 成功、Flash 724736/999424B、静的RAM 222892/270336B、予約領域境界2831ブロックPASS。画面・移行追加後のARM生成は要求済み（artifact-build c3ca9d2）。実際のUSB通信・Flash電断・実行時RAMピークは未検証。通常版への既定化、Vial拡張直接変換、バックアップ、機密経路は残る。

## 2026-12-07 Vial入力拡張直接変換と評価ARM確定

- 753313b: SS44用KCHI v2のオフラインCLI。通常キー/Tap Dance/Combo/Macro/One Shot/Overrideを一体生成。非対応機能は黙って落とさない。旧インポータを維持。
- ef9354a: オフラインHTMLのKCHI v2出力を追加。CLIと実Chromiumの画像・レポート一致、原本・順序表保持、挙動差の明示承認を確認。
- 検証: 新CLI 6/6（GCC・Clang C++14 ASan/UBSanの実Codec）、旧KCKM 8/8、旧KCHI 7/7（Clang実Codec含む）、Chromium 5/5、KCIX/生成Codec同期、Manager新設定/履歴Node試験合格。Vial対応範囲は [移行手順](../docs/vial-import.md) を参照。今回の変更はオフラインツールでありFWを変更しない。
- 前回の画面統合ARM生成 [47817438054](https://github.com/hatolife/keycore/actions/runs/47817438054) 成功。生成commit c3ca9d27d63ae96ac48b291c19d6efb8fa471719（main 1793751相当）、artifact 16058254444、ZIP SHA256 dd9d6f582a911fddd4fb73e71ebca03815387b662285b04edda208cb7125d474、UF2 SHA256 363e8dd873669158a939ccb8aa3b9d635bbfe5636d1b75eccd7d426746eb4981。予約領域境界2941ブロックPASS。Flash 752896/999424B、静的RAM 222892/270336B（未配置47444B）。
- 残り: 対応範囲外のVial機能、一般設定、Macro拡張、実ブラウザHTTPとSS44実機、実行時RAMピーク、通常版への既定化。Milestone 4の次の優先対象はSecure通信・所有者認証。

## 2026-12-07 Secure初回登録・認証排他の結合

- f5d008a: 真正なVirginを信頼済み内部ストアが検証した場合に限り、VerifiedHttps/Secureで初回登録専用予約を生成。一般書込み/再認証とは区別し、新規物理承認・FIDO/読取り/書込み排他を要求。
- 03ee9c7: 初回登録HTTPルート。準備応答配送、新規物理承認、パスフレーズ入力、復旧キー一回配送、再入力照合、別の物理承認、確定要求の配送を要求する。HTTP内で初回保存せず、外側の信頼済み書込み実行区間へ渡す。接続/FIDO世代/期限/応答配送失敗で破棄、結果不明時は再試行しない。登録成功でログイン権限を発行しない。
- 60acf56: 実PBKDF2/HKDF/AES-GCM/HMACと既存ペア保存を用い、登録、再起動、誤入力の試行数保存、ログイン、独立の保存庫解除、復号、ロック、配送失敗/切断による失効を結合。保存庫破損時の所有者画像読取り拒否も確認。
- 06dd3fa: ログイン/解除の試行消費・資格情報照合を共有Coordinatorの認証専用即時排他に拘束。物理承認・一般書込み権限は発行しない。既存試行ID/論理チャネル/世代と一致する内部操作のみ許可し、FIDO/書込み予約等との競合を拒否。認証プロバイダーは同一Coordinatorを必須とする。
- 検証: GCC/Clang C++14 ASan/UBSanでmanager_write_coordinator、manager_http_enrollment、manager_paired_enrollment、manager_owner_store合格。固定Mbed TLSコミット068ff080b369adfac81509f9b57b2afabaf82dc5（取得artifact 16040513334、ZIP SHA256 9a20f10c43320d04a73f6828146d52721d6dae3019c53f2538c521fa0448bf41）からローカルRelease生成。manager_tls_mbedtls/manager_lwip_https_mbedtlsもGCC/Clangで合格。ライブラリ自体はサニタイザー未計装。新登録ルートの通信/Flash/アンカーは模擬、既存ログイン/解除は実TLSと模擬TCPで回帰。実lwIP、製品ARM、全体回帰、実機は今回未実施。
- 残り: 個体証明書の別経路信頼登録、独立した耐巻戻しペアアンカーと真正な初期状態の根拠、製品Flash排他/乱数源、SS44物理承認・TLS実配線、登録/復旧UI、操作別予約と再認証の統合、RP2040 KDF時間とRAMピーク。通常ログイン/解除の即時排他は既存書込み予約を保持した操作別再認証の代替ではない。製品Secureは有効化せずBasicへ機密操作を降格しない。

## Secure所有者UI・個体照合・操作別再認証の結合

- 4dd1c3e: Secure限定の初回登録、復旧キー表示/再入力確認、二段物理承認、確定結果照会/取消、ログイン/ログアウト、保存庫解除/ロック画面。既存CSP/CSRF/同一オリジン/配送検査を利用し、Secureページは登録・認証・解除の11経路だけを登録する。失敗時の自動再送なし、秘密入力/所有するバイト配列の消去、画面失効時に操作を停止。ブラウザやOS側の全コピー消去・本体の即時失効を保証しない。明示ログアウトと本体期限/切断を使用する。
- b3e5ea9: HTTPSの静的HTML分割配送を既存Exchangeへ接続。5,120B応答枠を維持し、実Mbed TLS・模擬TCPで全HTML/CSRFを配送後、同一論理チャネルのログイン・解除・ロックを確認。従来の分割非対応Serviceも維持。
- bb4f96f: 別経路で確認された個体ID・証明書DERのSHA256・登録改訂と実ECDSA鍵ペアを照合するManagerTlsIdentityGate。誤個体/証明書/鍵、旧改訂、未確認を拒否。再接続時も証明書指紋を照合し、不一致・TLS開始失敗で失効する。外部の登録根拠・永続改訂の真正性/巻戻し拒否と証明書/鍵の所有・不変性は呼出し側の責務。OS/ブラウザへの信頼登録を証明するものではない。
- 3c476fe: 元の書込み予約に一致した操作別再認証の間だけ、予約・元の期限・物理承認を維持した共通排他を取得。別接続/用途/対象・FIDO/同時処理を拒否。実KDF/試行数保存と接続し、誤認証や許可失効で元の予約も破棄。成功時も実操作は別の単回許可を消費する。一般操作の再認証用HTTP/UIの発行経路は未接続。
- 3920814: Secure Context外では秘密入力欄も無効化。既存の配信側Secure/VerifiedHttps強制は維持。

検証: GCC/Clang C++14 ASan/UBSanで所有者ページ/共通Coordinator/所有者ストア/初回登録HTTP/ペア保存/実TLS単体/HTTPS結合を各合格。固定版Mbed TLS 068ff080b369adfac81509f9b57b2afabaf82dc5（前回取得16040513334）使用、ライブラリ本体はサニタイザー未計装。Clang共通CTest113/113、SS44既定30/30、拡張5/5、Node生成画面・CSP同期合格。変更blobを試験済みローカルと照合。新UIはNode模擬DOM、TLSは実ライブラリ/模擬TCP、保存は模擬Flash/アンカー。全体Python/ブラウザ/実lwIP/実機は今回未実施。追加ストア試験では従来の16枠模擬ログが満杯になったため、新規シナリオを独立した模擬ログで再試験。製品保存容量変更なし。既存SS44評価版のARM回帰生成 [47852718412](https://github.com/hatolife/keycore/actions/runs/47852718412) を要求（3920814相当、artifact-build 4247bfd）。生成時点で成否未確定。

残り: 独立復旧キーを用いた認証再設定のHTTP/画面（試行数永続化を含む）、操作別再認証の製品操作発行、別経路の個体信頼登録・失効/更新、耐巻戻しペアアンカー・個体鍵/証明書の製造/保護、実Flash許可/乱数/SS44モードとTLS配線、KDF時間/RAMピーク、実USB/ブラウザ/実機。新Secureページ/個体ゲートは製品に未登録。Basicへの機密操作降格は禁止する。

## Secure独立復旧キーによる認証再設定・個体証明書RAM生成

- d2b3596: 登録済み最新所有者ストアを前提とする復旧専用予約とHTTP経路。二度の新規物理承認、論理チャネル・接続/FIDO世代・期限・配送を拘束する。復旧試行数消費と最終確定はいずれもHTTP応答配送後の外側writeReady/writePermitted区間で実施する。復旧開始時に所有者とManager/機密機能鍵リースを失効し、復旧処理の間はログインを停止する。試行数は復旧専用で通常の所有者試行数から独立。新復旧キーは一度だけ配送し再入力を照合する。保存結果不明時は同じ実行中の復旧を停止する。
- c0db855: Secure所有者画面に復旧準備、旧復旧キーと新パスフレーズ、試行結果照会、新復旧キー取得/再入力、二度目の物理承認と保存結果照会を追加。復旧専用7経路を限定ルート表に登録。全ルート未接続のページは配信しない。自動再送なし。旧復旧キーは保存完了まで保管するよう案内。正常復旧で自動ログインしない。
- f0f396d: 復旧開始時の両鍵リース消去、Flash許可拒否、期限切れ、別チャネル、復旧キー配送失敗と再配送拒否を実Mbed TLS暗号・模擬ペアFlashとアンカーで確認。
- fe8fc23: 実Mbed TLSと模擬TCP/所有者RAM比較交換ストアを使い、複数のTCP交換にまたがる復旧、二段物理承認、試行数、再ログインと保存庫解除を確認。実Flash試験と区別する。
- f1f2807: 個体別P-256鍵、非CA自己署名証明書、SHA256署名、IP SAN、digitalSignature/serverAuth、乱数シリアルをMbed TLSでRAM内生成する候補。明示許可・信頼済み乱数・有効期間を要求し、失敗後の候補消去、生成済み候補の差替え拒否、公開証明書と指紋だけの取得、個体照合Gateを介する接続を実装。SS44管理IP 192.168.7.1での実TLS、誤IPの検証失敗、異なる個体の証明書指紋、乱数異常をホスト検証。試験有効期間は製品既定値ではない。独立信頼登録や永続鍵保護、OSへの証明書登録は未実装。

検証: GCC/Clang C++14 ASan/UBSanでmanager_paired_enrollment（復旧HTTP/追加負試験含む）、manager_http_owner_ui、manager_lwip_https_mbedtls、manager_tls_mbedtls各PASS。固定版Mbed TLS 068ff080b369adfac81509f9b57b2afabaf82dc5、ライブラリ本体未計装。Clang共通113/113、SS44既定30/30、入力拡張5/5、Node模擬画面と生成CSP同期PASS。追加ペア試験を一度実行時間上限で分割し、GCC/Clang両方の成功を確認。変更blobをローカル試験結果と照合。前回ARM回帰生成 [47852718412](https://github.com/hatolife/keycore/actions/runs/47852718412) 成功（3920814相当、artifact 16076196541、ZIP SHA256 dcb24d975f71c80277f3d247d1cb6bda076d01b07664b05e3551ee5516dc3a63、Flash 753920/999424B、静的RAM222892/270336B、境界2945ブロック・UF2チェックサムPASS）。新規復旧・証明書生成は未選択の製品経路なのでSecure ARM成功を意味しない。

残り: 独立した個体証明書確認・信頼登録/失効、永続鍵保存と信頼済み有効期間の供給、耐巻戻しペアアンカー（通常RP2040 Flashのみでは代替しない）、実Flash/乱数/USB/TLS配線、操作別再認証の発行経路、製品ARM・実行時RAM/KDF時間・実ブラウザ/実lwIP/実機。認証再設定は同じDEKの再ラッピングで最新の認証済み画像に対する旧資格情報を拒否するもので、物理的な旧Flashコピーや漏洩済みDEKを失効させるものではない。全データ再暗号化は独立操作として残る。製品Secureを有効化しない。

## 2026-12-08 個体TLS鍵の暗号化初回保存と独立登録署名の評価

- 67eb27a: ManagerTlsIdentityStoreは既存ManagerOwnerAnchoredLogとVaultDataのHKDF/AES-256-GCMを再利用する。専用保護鍵・MAC鍵・独立アンカーを外部契約とし、個体ID/登録改訂/証明書指紋/独立登録確認/真正なVirgin/物理承認を含む許可に拘束する。KCTI v1平文1336B、KCVD外側1397B、256Bページの認証付きログ1536B/領域。秘密鍵DERはSecretBuffer内部のみ、公開鍵取得APIに秘密鍵を追加しない。初回保存のみで更新/失効は未実装。復元は空の候補に限定し、認証暗号・個体/改訂/指紋・鍵ペアを再照合する。結果不明では同一インスタンスを停止し、再起動後も独立アンカーで確定した画像だけを採用する。
- 494785d: 独立登録局P-256公開鍵によるKCTR v1（52B、個体ID/登録改訂/証明書DER SHA256）のECDSA署名検証と、公開証明書指紋を独立確認値と照合して署名対象を作るオフラインCLI。真正性と最新性を分離し、現用登録情報は独立した信頼済み経路から渡す。参照実装であり、登録局方式を製品必須とする決定ではない。CLIは証明書構文/PC信頼ストアを検証・変更せず、原本/出力を上書きしない。
- 89d53ea: 保存途中の許可/登録記録失効を全確認境界で拒否し、復元後の最終確認で失効した候補を破棄する試験。既存test-local.shのファイルモードを元に戻した。

検証: 固定Mbed TLS 068ff080b369adfac81509f9b57b2afabaf82dc5を使用し、GCC/Clang C++14 ASan/UBSanでmanager_tls_mbedtls各PASS。実ECDSA署名を保存/復元確認に接続し、誤登録局・誤個体/改訂/指紋/保護鍵、初回許可拒否、8書込み中断位置、許可/登録記録の全確認境界、復元失効、結果不明（旧/新アンカー両方）、認証済み画像破損/空Flashへの物理巻戻しを検査した。独立アンカーが現用のままの場合の拒否であり、アンカー自体の巻戻し耐性は模擬に依存する。再起動復元鍵による実TLS/IP SAN検証PASS。Python CLI 3/3、Clang共通113/113、SS44既定30/30、SS44拡張構成35/35 PASS。暗号ライブラリ本体は未計装、Flash/アンカー/TCPは模擬。変更blobを照合。前回ARM回帰生成 [47856557967](https://github.com/hatolife/keycore/actions/runs/47856557967) 成功（e40f3ad相当、artifact 16076703191、ZIP SHA256 6e0cb0c6192663eb31342957929f7ee7739b3ca8df9fe0f05c995a0de54cbfd4、UF2 SHA256 c1111e230ba75d8e94ae9a1c63687a6c412c7d0a9e75ee8c00c65eb7c3010551、境界2945ブロックPASS、Flash753920/999424B、静的RAM222892/270336B）。今回の未選択Secureヘッダーは製品ARM未検証。

残り: 信頼済み個体指紋の取得/PCへの登録経路とその失効、登録局鍵を使う場合の真正な初回固定と最新改訂管理、TLS専用保護鍵/用途別MAC鍵の実機保護、真正なVirginと耐巻戻しアンカーの実装、実Flash割当/排他/乱数、証明書有効期間/更新、操作別再認証発行、SS44 Secure製品接続とARM/実行時スタック・RAM評価/実機。現行RP2040通常Flashだけを独立アンカーとして代用しない。追加ハードウェア等の選択は未決定で、機密機能の有効化条件を緩和しない。独立して進められる負試験・乱数・RAM評価は並行可能。

## 2026-12-08 優先6: 乱数・秘密寿命・RAM評価

3a073f2/1643efaでROSC故障・実CTR_DRBGの再シード失敗と全出力消去の負試験を追加、両コンパイラ合格。8cca89d/06ccbd0でリンカー・GCCフレーム計測を追加。CTAP関数フレーム6792Bに対しcore1予約2048Bの不足リスクを発見、cbd6eb26/367a931で16/8KiB評価構成とRAM/Flashリンカー指定の分離を実装。修正版ARM生成要求済み、実機高水位・乱数強度は未確認。旧UF2を実資格情報で使用しない。Secureの独立アンカー条件は維持。詳細は0030/0050/0071/0073。

追記: 修正版のARM生成は4構成すべて成功し、SHA256・新リンカー境界（core0=8192B/core1=16384B）・SS44のFlash予約境界を照合済み。詳細は[0050](0050-runtime-memory.md)。SS44のヒープアドレス範囲24912B。実機評価・製品既定化は未完了。

## 2026-12-08 優先6/3: 実行時計測・暗号化バックアップ

8d2d893/a9acc23で実行時計測版SS44生成・リンク境界を確認（0050/0073）。1463499/d7be3dc/b3cb96eでKCH/KCE v2とPC側検証・GnuPG暗号化往復を追加しホスト合格（0031/0035）。Secure製品有効化・実機のRAMピーク/乱数強度・復元書込みは未完了。次は復元・移行と認証済み操作の結合。

## 2026-12-08 完了範囲・残作業の整理

0017 Tap Danceと0081 NKROの実装範囲を完了とし、実機検証を0065/0066/0073へ移管する。M4の入力拡張では、既存上限を超えるTap Dance割当/タップ数・時間範囲・容量/遅延の追加評価、他モジュールとの競合/組合せ、未対応Vial設定（0009）、NKROの受入後の採用判断、全体回帰（0022）を引き続き追跡する。実装完了した評価構成を通常製品の既定に変更しない。

## 2026-12-08 完了範囲・残作業の整理

作業中チケットの整理により0006/0008/0015/0017/0018/0034/0081の完了範囲を確定し、0014の初期対応範囲の先行管理を完了した。0019/0021/0022/0082を0089の直接の子とする。残作業は以下で追跡し、初期対応範囲の未検証を合格扱いしない。

| 主担当 | 残作業 |
|---|---|
| 0019/0024/0025/0028/0031 | 保護設定・Secureの製品配線、ボード固有追加統合 |
| 0082 | 可変長KCH/KCHI v2、製品既定化、移行、履歴/全設定保存・復元、Manager、Vial/バックアップ |
| 0009/0077〜0080/0089 | Vial未対応・Tap Dance追加仕様/組合せ・その他入力拡張 |
| 0007/0030 | 複合認証・追加物理承認・乱数全経路の製品結合 |
| 0022 | 最新構成のホスト/CTAP/ARM回帰、依存不足で未実施の試験、初期/履歴Manager実ブラウザHTTP |
| 0064配下 | 実機受入（Tap Dance/NKRO、Flash、RAM、USB/認証等） |

過去の完了範囲を維持し、製品での有効化・安全性保証・新規試験の成功とは区別する。

### 2026-12-08 ManagerからHID配送への共通接続

- [work/0089-oath-hid](https://github.com/hatolife/keycore/tree/work/0089-oath-hid) の [51ff420](https://github.com/hatolife/keycore/commit/51ff420bdef9e70fe94067da386bc0f113ac9730) の変更をmainに統合。表示・コピーと同じ取得ゲート、所有者再認証、物理承認、USB接続世代、HOTP保存確定、書込みから読取り排他への引継ぎを結ぶ内部経路。既存HTTPではHID要求を引き続き拒否し、製品機能を有効化しない。
- 配送セッションと実ManagerWriteCoordinatorを結ぶ追加試験をGCC/Clang C++14、警告エラー化、ASan/UBSan付きで局所実行し両方PASS。再認証・物理承認後の排他引継ぎ、FIDO競合拒否、チャネル切断による配送中止・排他解放を確認。試験ソースblob 71cb26307bd145fd38e1663bdabb02346d755e7fを照合。
- Managerサービス結合試験も同条件で両方PASS。模擬Store/USB/計算処理を使用し、HOTP保存確定後の送信、表示・コピー・HID共通取得間隔、認証・物理承認、USB世代変更拒否、TOTP配送中止、再実行拒否を確認。試験ソースblob f9fb60da133b78653b5a23b0f498936efd5e4ea5を照合。Mbed TLSの消去関数はホスト既設3.6.5を使用し、固定依存ソース試験とは区別する。
- 未完了: 全体CMake/固定依存ホスト回帰、製品USB・物理キー・保護Store接続、ARM生成、実機受入。共通接続の局所検証完了と製品有効化を区別する。

## 2026-12-08 物理OTP出力の用途限定解除世代

[b341a4f](https://github.com/hatolife/keycore/commit/b341a4f045f423d92dd0074a251c1981f9d66c89) でManagerSecretLifecycleに用途限定解除ごとの64bit識別番号を追加。ロック・期限切れ・設定変更・接続失効では解除番号を無効化し、再解除で旧番号を復活させない。旧番号指定での鍵借用は現在の解除を破棄せず拒否。番号の確認だけでは無操作期限を延長しない。既存の別用途鍵分離・切断時ロック設定を維持する。新規manager_feature_lease試験を固定依存用スクリプトに登録。

GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic のASan/UBSanおよびRelease各PASS、既存OATH Managerサービス結合試験も両コンパイラASan/UBSan PASS。ホスト既設libmbedcrypto.so.16の消去関数と宣言用ヘッダーを使用。変更ヘッダーと新規試験のblobをローカル試験対象と照合済み。固定依存スクリプト全体・ARM・実機は未実施。物理選択から共有Flash排他・同一解除世代・HID配送への製品接続は残る。製品Secure/OATHは有効化しない。

## 2026-12-08 物理キーから共通OTP取得・HID配送への接続

- [0a78dd3](https://github.com/hatolife/keycore/commit/0a78dd3e4feed123425d75606de6fdefad326912): 共有Coordinatorに信頼済みローカルOTP専用の同期排他を追加。Secure限定、一般Manager予約を消費せず、FIDO・読取り・書込みと排他。実行中の最終Flash許可にも同じ内部ガードを使用し、失効後の再許可を拒否。CTestにphysical_otp_fenceを登録。
- [cd0e822](https://github.com/hatolife/keycore/commit/cd0e822acaa3d39f2bb0b5c5a103eb78960baab8): OathManagerServiceの同じOathRecordOutput/OathClockから物理HIDを取得。単独押下・全解放の内部証拠、USB/用途限定解除/FIDO/割当/アクセス世代とレイヤーに拘束。用途限定鍵借用・HOTP保存確定・読取り排他引継ぎ後に配送。Managerと物理キーは同じ5秒取得制限を維持。旧Manager専用tickは物理配送を許可せず、物理対応構成は両出力元の共通tickを使用する。
- 実ManagerAccess/Owner/Coordinator/Lifecycle/KCVS Codec、模擬Store/HMAC/USBの局所試験。GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSanでoath_manager_service（物理追加と既存Manager）、oath_hid_session、manager_feature_lease、physical_otp_fence 各PASS（8/8）。既設Mbed TLS 3.6.5共有ライブラリのzeroizeと宣言ヘッダー使用。変更した共通ヘッダー・試験ソースのGit blob照合済み。固定依存全体・ARM・実機は未実施。
- 製品側はOATH専用台帳の同じDEKを用途別の許可済み鍵提供経路から借用できることが必要。一般Manager保存庫の鍵流用・別台帳のHOTPカウンター分岐は不可。実暗号化Store/鍵提供、デバウンス済みローカル走査の専用捕捉・通常アクション抑止、割当認可と永続化、TinyUSB転送通知、全体回帰・ARMが残る。製品でSecure/OATHを有効化しない。

## 2026-12-08 TinyUSBキーボード転送番号の照合

[11cd2c8](https://github.com/hatolife/keycore/commit/11cd2c8ac231a074e81fd65023dbbb6fcf016022) でOathTinyUsbKeyboardとOathUsbTransferを追加し、固定版TinyUSBの隔離ステージへ選択式転送番号を接続。送信受付・IRQ/イベントキュー投入時の番号・タスク側の同一番号/endpoint/成功/転送長を照合。別endpoint、重複、失効前にキュー投入された旧番号を拒否。短い転送、失敗、受付結果不明では配送を完了扱いせず、既存OathKeyboardPortの全解放処理を維持する。IRQ側ではレポート内容を保持しない。KEYCORE_OATH_HIDを全関連翻訳単位で明示選択したときだけ追跡状態・キューの追加フィールドを持つ。現行製品構成には同定義を追加しない。

GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSanのoath_tinyusb_keyboard（実Port/Backend/フックと模擬TinyUSB）各PASS、既存usb_save_hooksをKEYCORE_OATH_HID=0/1で両コンパイラ各PASS、stage-tinyusb-saveの模擬上流5/5 PASS、C11ヘッダー構文検査PASS。変更8ファイルのGit blobを照合済み。固定版86ad6e5のdcd.h/usbd.cのblobと全置換アンカーの一意性も照合。実固定依存を用いたARMコンパイル、IRQ/DCDと実ホスト間の配送、TinyUSB内部/HWバッファの秘密残留は未検証。

残り: SS44/Picoの実記述子からinterface/endpointを供給し、通常レポート・物理キー走査を排他、USBタスクから周期配送/排出を接続。用途別鍵提供とOATH専用の共通暗号化台帳・独立アンカー成立条件、割当認可/保存、製品HTTP入口、全体ホスト回帰・ARM生成・実機を追跡する。実機での合格や製品有効化を宣言しない。

## 2026-12-08 初期範囲の分離

0009の対応範囲の移行完了後に残る一般タイミング設定・未対応割当は[0099 Vial追加設定移行](0099-vial-extended-import.md)へ分離する。0011の追加製品Manager GUIは0024で継続する。実機・未実施の回帰は0022/0064の担当を維持する。

## 2026-12-08 初期統合後の作業分離

0007/0019の初期対応範囲は実装・ホスト・固定依存ARM生成を完了。追加物理承認は[0100](0100-presence-expansion.md)、SS44追加製品統合は[0101](0101-ss44-expansion-integration.md)を継続担当とする。0022の最終回帰・0064配下の実機受入は未完了。先行完了を製品全体の合格と扱わない。

## 2026-12-08 SS44の物理キー捕捉・通常入力との競合制御

- [0e5c127](https://github.com/hatolife/keycore/commit/0e5c1274268bf5756a498f1bada7ce5f53cca6a2): OathLocalCapture/OathScanを追加。既存捕捉器を共有し承認を優先、所有権切替時に旧押下・解放を再利用しない。左側の現用レイヤー割当を対象とし、設定開始/承認・呼出し元指定の予約キーと重複した場合はレイヤー全体を拒否する。右側割当も拒否。生入力と安定状態の競合・走査鮮度・割当世代を検査し、全解放後のみ選択を確定。通常HID送信前に配送・排出を処理して排他を維持する内部入口を追加。
- [95daa62](https://github.com/hatolife/keycore/commit/95daa62ae5cc812ad2f24b128afb3b89bcd74f6b)、[1cf57d0](https://github.com/hatolife/keycore/commit/1cf57d06e7eee0b8ff3de0db2b9565800a6973e4): SS44 Masterの選択式SS44_OATH_HID_PREVIEWで実捕捉器を共有。通常承認とOTPで実走査サンプルを単回かつ別経路消費する。FIDO条件付き承認は入力待ちを含む要求全期間でOTP捕捉を拒否する。未選択のMasterに追加状態を持たせない。評価用コンパイル定義はホスト試験だけに設定し、製品を有効化しない。
- GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSan局所試験: ss44_oath_scan（実デバウンス/捕捉器/物理選択、模擬Master/サービス）2/2、oath_manager_service（実共通サービス、模擬Store/USB/HMAC、既設libmbedcrypto.so.16のzeroize）2/2、ss44_oath_master（実Master/Matrix/TapHold/LayerMap/ReportQueue、模擬サービス・右側解放・USB配送）6/6（6KRO、6KRO+FIDO、NKRO+FIDOを各2）、既存SS44ホスト通常入力6/6（未選択、通常捕捉選択、OTP捕捉選択を各2）。計16/16 PASS。取得依存・変更ソース・試験のblob照合済み。CTestへ新規試験登録済み。全CMake、固定依存、ARM生成、実機は未実施。
- 製品前提: master.cppの実周期呼出し・通常HID送信経路・実USB記述子接続、OATH専用保護Store/用途別鍵提供、割当認可と永続化、実行時RAM、全体回帰。左右通信では応答待ち中にremoteRawReleasedがfalseになるため、現状の厳密な解放条件では選択・配送が頻繁に中断され得る。応答待ちと明示非解放/通信失効を区別し、未知時は取得・新規OTP転送を行わず待機する設計と検証が必要。物理出力は左側単独押下、論理入力停止を満たすレイヤーに限定（保持中のレイヤーキーとの組合せ等は未対応）。実製品有効化・実機合格とは区別する。

## 2026-12-08 左右通信の応答待ちとOTP取得・配送の保留

- [9087852](https://github.com/hatolife/keycore/commit/9087852025ea683e7bcb3781511262c87bb2d99c): 共通HID配送に新規数字押下の一時保留を追加。待機中も認可・接続・TOTP時刻窓・5秒期限を検査し、保留中の押下済みキーは解放する。取得やHOTP保存を再実行せず、共有読取り排他を維持。物理/Manager両出力元に共通入力生存条件を適用する。
- [e903ff4](https://github.com/hatolife/keycore/commit/e903ff4ecdbab853c962691b88ef55d853e64714): SplitReleaseStateにUnavailable/Waiting/Releasedを追加。従来の厳密なremoteRawReleased/remoteRawActive判定と通信形式は維持する。正常な直前の全解放証拠と送受信期限内の未完了要求が揃う場合だけWaitingとし、新規数字の許可には使わない。破損/異常バイト、期限切れ、別応答、非解放、初回未確認ではUnavailable。異常を観測した要求は後から正常応答を受けても新APIでは復活させず、次の正常な要求から復帰する。
- [6451403](https://github.com/hatolife/keycore/commit/6451403dc610a32eaf0504069c199f75ac02847c): SS44のOathScanとOathPhysicalTrigger/Serviceで物理押下・全解放後の確定を保留。待機中の再押下、別キー、解除/割当等の世代変更や通信失効で破棄。最新全解放確認と生存検査を揃えた場合だけ取得/保存へ進む。
- [1559e5e](https://github.com/hatolife/keycore/commit/1559e5e5f7479aa6bd5c9e0057931fd262dc187d): 送信期限切れをtick前にも拒否。実SS44 Master/Matrix/キー処理・SplitBusMaster/Slave・OathScan/Triggerを模擬半二重ポートで周期接続し、連続ポーリングでの取得成立、待機時の新規数字停止、通信断時の中止を確認。USBとサービスはこの周期試験では模擬。実共通OathManagerService/Coordinator/Lifecycleの別結合試験では待機中のHOTP世代不変・配送排他・再開を確認。
- GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSan: oath_manager_service 2/2、oath_hid_session 2/2、split_raw_state 2/2、ss44_oath_scan 2/2、ss44_oath_master 6/6（6KRO、6KRO+FIDO、NKRO+FIDO）、既存split_protocol/transport/bus/remote_release/raw_release/oath_key_binding 12/12、計26/26 PASS。取得元・変更ソースのGit blob照合済み。サービス試験は既設Mbed TLS 3.6.5のzeroizeのみ。固定版全体試験・ARM・実機は未実施。
- 残り: master.cpp実周期と通常HIDの配線、OATH専用の鍵提供/保護Store、Manager Secure入口、割当認可・永続化、全体回帰・ARM・実機。右側の証拠は入力競合防止に限定し物理承認として使用しない。分割通信自体を暗号認証された経路とはみなさない。追加状態の実ARM RAM費用は未測定。製品有効化は行わない。

## 2026-12-08 個体専用OATHキー割当画像

[9aa0a73](https://github.com/hatolife/keycore/commit/9aa0a7369bb600d8a36732b7a796d3bf9593fb43) でKCOB v1を追加。16Bヘッダー（版、ボードID、キー/レイヤー数、件数/容量）と容量ごとの10Bエントリ（レイヤー/物理キー/64bit論理ID）を正規順で固定長保存する。未使用領域はゼロ、重複位置・不正範囲・予約/未許可キー・未登録または削除済み論理IDを拒否。真正性と永続世代は外側の保護Storeが保証する契約。共有キーマップ・平文エクスポートには追加しない。認証済み画像の一括反映では期待RAM世代と許可を前後で照合し、同一画像でも新しい世代に進め旧物理選択を失効させる。失敗時は現用割当を変更しない。容量はテンプレートで与え、製品の割当数/Flash配置は未確定。

GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSanのoath_binding_image各PASS、既存oath_key_binding回帰も各PASS。新規2/2、既存再試験2/2。64bit精度（2^53超とUINT64_MAX）、正規順往復、全ヘッダーバイト改変、全未使用領域、切詰め/過長、予約キー/右側、重複・不正ID、期待世代、許可失効、実OathRegistryIndexの削除/再登録時の旧ID拒否を確認。変更ソースと既存Indexのblob照合済み。CTest登録済み。

保護スナップショットへの収録、登録削除時の割当同時更新、Secure Manager操作予約と設定認可、実Flashコミット確定後のみRAM反映する製品経路は未接続。KCOBのデコード成功だけで永続化・認証・巻戻し耐性を保証しない。製品への有効化はまだ行わない。

## 2026-12-08 OATH登録・割当の保護スナップショット統合

- [5829042](https://github.com/hatolife/keycore/commit/5829042dcdf69722c3aca1fc5374526b0b36d7e1): OathBoundRegistryRecordsを選択式で追加。KCOI、KCOA各スロット、末尾KCOBを同一のVaultSnapshotとして検証・比較交換する。登録削除と関連する全物理割当の解除を一回の保存候補に含める。登録・HOTP更新は割当を維持。削除済み論理IDの復活を拒否。現用RAMは保存候補編集では変更せず、認証済み保存画像の再読込で一括更新する。既存ホスト評価用の割当なし台帳形式も維持し、相互の暗黙変換は行わない。
- [d07573e](https://github.com/hatolife/keycore/commit/d07573eb842a893fd20952d41287ae003bb4112d): OathManagerServiceを選択式の台帳ポリシーに接続。SetOtpBindingの予約・操作別再認証・新規物理承認・世代比較交換をSecureの共有Coordinatorに接続する。未選択台帳では予約を拒否。永続割当ありの場合は、OTP取得直前の同一認証済みスナップショットで物理位置と論理IDを照合し、古いRAM割当による別登録のHOTP/TOTP取得を防止する。旧評価用台帳は永続照合を持たないため製品に使用しない。HTTPワイヤー/UIへの登録は未実施。
- GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSan局所試験、oath_bound_registry、oath_bound_manager、既存oath_manager_service各2/2、計6/6 PASS（既設libmbedcrypto 3.6.5のzeroizeのみ、暗号・アンカー・Flashは模擬）。未認証/未承認、再利用、旧永続世代、予約・右側キー、削除と再登録、HOTP更新の割当維持、失敗/結果不明、保存後失効、正規外側画像中の不正割当、RAM旧割当の拒否を確認。固定版用scripts/test-oath-host.shへ新規2試験を登録。固定版全体試験・ARM・実機は未実施。
- 残り: 実保護Store/鍵提供、解除状態に拘束したRAM割当の読み込みと変更/失効時の捕捉禁止、Secure HTTP/UI、製品周期、全体回帰・ARM・実機。結果不明時は出力を停止し、真正な保存状態の復元まで再試行しない。実製品有効化は行っていない。並行更新があったため、変更対象の旧blob一致を確認して最新mainへ積み直した。

## 2026-12-08 M1〜M3残作業のM4移管（利用者指示）

M1〜M3の未完了9票を新規0102〜0110へ引き継ぎ、旧票を管理上完了とする。M1〜M3所属の未完了票は0件。これはチケット管理上の区切りであり、実WSL・Origin・実機や追加機能が合格したことを意味しない。試験結果と未完了条件を継承する。

- [0022](0022-pre-hardware-validation.md) → [0102](0102-final-regression.md): 最終回帰・実ブラウザHTTP受入
- [0087](0087-wsl-build.md) → [0103](0103-wsl-acceptance.md): WSL実環境一括ビルド受入
- [0064](0064-hardware-validation.md) → [0104](0104-hardware-acceptance.md): 実機受入・追加実機検証の集約
- [0005](0005-pico-hardware-test.md) → [0105](0105-pico-auth-acceptance.md): Pico認証実機受入
- [0065](0065-keyboard-hardware.md) → [0106](0106-keyboard-acceptance.md): キーボード入力実機受入
- [0066](0066-composite-hardware.md) → [0107](0107-composite-acceptance.md): 複合USB・物理承認実機受入
- [0068](0068-split-hardware.md) → [0108](0108-split-acceptance.md): 左右共通UF2・分割通信実機受入
- [0069](0069-configuration-hardware.md) → [0109](0109-configuration-acceptance.md): 設定通信・物理設定許可実機受入
- [0072](0072-manager-hardware.md) → [0110](0110-manager-acceptance.md): Manager実機連携受入

実機検証の新親は0104、既存M4専用実機5票も同親へ付け替えた。初期受入と追加機能の試験は区別し、製品の安全条件を緩和しない。

### 2026-12-08 割当の解除連動・管理画面

- 64a7365: 保存済み割当のRAM同期を解除世代・アクセス世代に拘束。変更・失効時は旧割当を無効化し、再読込失敗時は機能鍵をロック。GCC/Clang C++14 ASan/UBSanの対象5試験×2で10/10合格。
- 7ecf9d8: Secure専用の割当一覧と変更予約を追加。保存世代照合、所有者認証・新規物理承認を既存の操作確定経路で要求。対象3試験×2で6/6合格（実HTTP Router・模擬Store/USB）。
- 7d81da4: ブラウザで許可物理位置への割当・解除、登録一覧と割当一覧の世代照合、64bit IDのBigInt保持、結果不明時の再送禁止を実装。Node.js新規試験1/1、対象JS構文検査合格。生成HTMLの対象ソース置換とCSPハッシュ再計算・取得内容照合済み。既存UI全試験と生成Python --checkは未実施。
- 製品の走査周期からの同期呼出し、個体専用鍵・独立アンカー付きStore、Secure/HID製品配線、固定依存での全回帰・ARM・実機は未完了。模擬Storeは巻戻し耐性の実機証明ではない。通常構成で機密機能を有効化しない。独立アンカーの成立性は0098/0092で追跡する。

### 2026-12-08 SS44周期制御・USB送信境界

- [2baf4b7](https://github.com/hatolife/keycore/commit/2baf4b72cfd94b9def578541a477cca4c63bc927): OathCycleを追加。長寿命のMaster/Service/HidSessionを共有し、走査前に保存済み割当同期、走査後に単回選択、通常送信前に配送/排他検査を行う。生押下から安定押下までにUSB/解除/FIDO/アクセス/割当/レイヤー世代が変わった場合、捕捉を解除し旧選択を破棄する。実Master/Matrix・実OathManagerService/Coordinator/Lifecycle・実OathKeyboardPortを模擬Store/USBへ接続し、6KRO・NKRO+FIDOでGCC/Clang C++14 ASan/UBSan 4/4、既存oath_bound_manager/oath_manager_service 4/4、計8/8 PASS。固定版向け試験スクリプトへ登録した。
- [fe220ae](https://github.com/hatolife/keycore/commit/fe220aeeea6fb18564188f0e68dccfcd5a4e816d): OathKeyboardPortから期待USB世代・プロトコルをBackendへ渡し、RP2040 TinyUSBアダプタで再照合・転送番号登録・同期送信を同一短時間割込み禁止区間に置く。未処理USBイベントがある場合は新規受付を拒否する。固定TinyUSB 86ad6e56のtud_hid_n_report/usbd_edpt_claim/usbd_edpt_xfer/dcd_edpt_xferの経路を確認。OSなし/core 0前提。模擬IRQ・USBで世代/プロトコル不一致と未処理イベントの拒否、既存配送/失敗/遅延完了を検証。oath_keyboard_port/oath_tinyusb_keyboard各2/2、SS44周期回帰4/4、計8/8 PASS。実IRQの競合タイミングや実転送の保証は未検証。
- [9f2f746](https://github.com/hatolife/keycore/commit/9f2f746d70673d99936ac147b83c79f91082912c): 隔離ステージの実キーボード記述子と同じ列挙値からINエンドポイントを取得する関数を追加。固定pico-keys-sdk 7c5f4d9bのusb_descriptors.c（blob 42822957）の列挙・記述子アンカーを確認。OATH無効時には関数を生成せず、HIDなしでは0を返す。integrated生成とローカル試験に登録。模擬C記述子の有効/無効・HIDなし/あり/CCID+LWIP組合せをGCC/Clang C11で12/12実行、重複ステージ/不一致/上流checkout拒否のPython試験2/2 PASS。変更ソースのblob照合済み。
- 実master.cppは現状Secure非対応のManagerAccessを生成しており、真正な製品用鍵提供・独立アンカー付き保護Storeも存在しない。OathCycleの実インスタンス生成とmaster.cppの承認/走査/通常送信への接続は未実施。USB切断/サスペンド復帰時の通常レポート再同期（全解放優先）、GET_REPORTと通常/OTPの整合、実IRQ・実行時RAM/スタック・固定依存全体回帰・ARM生成・実機は未検証。既存のBasic製品版を機密対応に変更せず、通常版のOATH無効を維持した。0098/0092の未成立条件を緩めずに継続する。

### 2026-12-08 USB復帰と接続世代の失効処理

- [9b49bd5](https://github.com/hatolife/keycore/commit/9b49bd57ac5ab8f380ed51ba9407de3e5062c820): OTP送信中にUSB世代が変化した場合は残りの数字を破棄する。未確定の押下が残り得る場合は接続不能中も排他を維持し、利用可能な次の世代・現用プロトコルで全解放レポートだけを送り、その転送完了後に通常送信を再開する。復帰処理中の再切断・旧ticket・新規OTP開始を検査。OathCycleのGET_REPORT入口は排他中の要求を拒否し、解放後のみ通常画像取得を呼ぶ。GET_REPORTはIN転送の完了通知を代替しない。GCC/Clang C++14 ASan/UBSanでkeyboard port、TinyUSB模擬、SS44 6KRO/NKRO+FIDO結合を各2回、8/8 PASS。
- [fd89bb3](https://github.com/hatolife/keycore/commit/fd89bb36c22ff61833c8c94ab3d2b3636a52cd34): OATH専用の64bit USB世代と転送追跡を同じ短時間割込み排他で失効させる。DCDイベント、mount/unmount/suspend/resume通知、設定側明示失効を接続し、上限では0に固定して再利用を禁止する。旧32bit設定用世代のABIは変更しない。TinyUSB模擬/既存save hooks GCC/Clang 4/4 PASS、無効構成のコンパイルとOATH参照シンボルなしを2/2確認。CMake試験対象を更新した。
- 局所追加回帰はManager service、bound Manager、bound registry、HID session、key binding、binding image、split raw state、split busをGCC/Clang C++14 ASan/UBSanで16/16 PASS。GCC -O2、Clang -O2または-O1（実行枠上限のため分割再実行）。変更ソースのblob照合済み。暗号・Flash/USB物理層は模擬または既設ライブラリ。固定依存全体試験・ARM/実機は未実施。
- 残りはOATH専用世代取得・OathCycle/GET_REPORT入口を実master.cppへ接続する製品構成、Secure Managerと製品鍵・独立アンカー付き保護Store、実USB復帰・IRQ競合・実行時資源検証。通常版はOATH無効のまま。製品保護条件は0098/0092で追跡し、未成立のまま有効化しない。

### 2026-12-08 Secureページ・OATH専用鍵・明示解除の統合

- 9c5b580: Secure所有者ページのOATHルート許可リストが新しい割当一覧を拒否していた不具合を修正。必須5経路を維持し、実ルートが割当一覧を提供する場合だけ第6経路を登録。通常所有者ページ・旧評価構成・未知のOATH API・未信頼接続は拒否。実Secureページ/Router/OathManagerHttpRoute/Service（保存庫・その他所有者ルートは模擬、UI描画は別試験）でGCC/Clang C++14 ASan/UBSan 2/2 PASS。
- e15f733: OathVaultKeyを追加。暗号乱数由来の32B所有者ルート鍵をHKDF-SHA256のPRKとして、固定ラベルKeyCore/OATH/v1/vault-key（NULなし）・保存庫ID16B・物理レコードID LE32をinfoに使用し32BのOATH用鍵を導出。ルート鍵の露出・同一用途での直接流用を避ける。ルート鍵侵害に対する独立性を保証するものではない。既存評価用の直接鍵モードは自動移行しない。実Mbed TLS 3.6.5既設共有ライブラリ（固定版宣言に合わせた局所ABIヘッダー）でPython独立HMAC期待値照合・個体/レコード変更・誤鍵・Managerと物理キーの同一保存庫利用、既存サービス回帰を各GCC/Clangで4/4 PASS。固定版スクリプトへHKDFを追加したが全実行は未実施。
- ca48f29: oath-prepare op7（1Bのみ）による用途限定解除を追加。明示構成済み・専用鍵ポリシー・永続割当Registry・Secure所有者ログイン・Manager解除・操作別再認証・新規物理承認が必須。最新の認証済み保存庫全体を検証し、OATH鍵だけを機能リースに保持。解除応答未配送中の物理取得を禁止し、配送失敗・5秒期限・ログイン/解除/FIDO/アクセス世代失効・チャネル終了時は未確定鍵を破棄する。鍵/解除世代はHTTP本文へ出さない。破損時は旧解除も破棄。GCC/Clang C++14 ASan/UBSanで実Secureページと模擬Storeを用いた試験2/2、manager service/bound registry/feature lease/physical OTP fence回帰8/8、計10/10 PASS。全変更ソースのblob照合済み。
- 未完了: ブラウザの明示解除・手動機能ロック・状態表示、実所有者認証/鍵ラップと専用保存庫の初回登録・再暗号化/復旧設計、個体信頼済みTLS・実保護Store・master.cpp/USB配線・実行資源・固定依存全体回帰/ARM/実機。暗号計算と局所認可合格を製品の独立アンカー成立とはみなさない。0056の機能解除既定無効を維持。0098/0092の採用・保証は未決定。通常版でOATHを有効化しない。

### 2026-12-08 用途限定解除・状態取得・手動ロックUI

- 7a19164: Secure所有者認証済みの `/api/v1/oath-feature-status` と `/api/v1/oath-feature-lock` を追加。専用鍵/割当対応サービスに限定。状態は1B（0:無効、1:ロック中、2:解除済み）、未確定解除はロック中として返す。Manager鍵解除なしでも所有者が手動停止可能。解除予約/未配送鍵/割当キャッシュを破棄し、機能鍵をロックする。状態確認で鍵の期限を延長しない。状態変更後の旧応答を拒否し、ロック応答消失時にも解除を復活させない。実Secureページ/Router/Service＋模擬StoreでGCC/Clang C++14 ASan/UBSan 2/2 PASS、変更4ファイルのblob照合済み。
- 23ebb6b: ブラウザの物理OTP解除を再認証準備と新規物理承認後の明示確定に分離。30秒の予約期限、取消、期限切れ・単調時計異常、応答消失時の再送禁止、状態再取得、手動ロック、パスフレーズ/応答バイト消去を接続。状態は最終取得時点と明記。新規oath_feature_ui.jsと既存oath_binding_ui.jsのNode.js試験2/2 PASS、JS構文検査2/2 PASS。組み込みHTMLの対象ソース置換・CSP SHA256再計算・取得内容照合済み。test-local.shに追加。正式生成スクリプト--check・全体回帰・実ブラウザは未実施。
- 現行SecureページはManager保存庫ロック時にOATHパネルを閉じる。ロック済みManagerから直接停止可能なAPIは完成したが、パネル外の停止ボタンは未接続。解除準備中の画面終了では確定せず、本体の予約期限/チャネル失効に従う。製品用鍵登録・独立アンカー付きStore・実Secure通信/master.cpp配線・実行資源・固定依存回帰/ARM/実機は未完了。通常版のOATH無効と既定機能解除無効を維持する。

## M3残作業との分離（2026-12-08 利用者指示）

旧0102〜0110のM4所属は履歴とし、M3残作業の新親[0112](0112-m3-remaining.md)配下に移管した。M4専用実機評価5件は[0113](0113-m4-hardware-acceptance.md)で集約する。0104とは作業日程を調整し、初期受入と追加評価を区別する。未達条件を合格に変更しない。

## 2026-12-08 現行のM3残作業・M4管理区分

2026-12-08 所属再整理（利用者指示）: 0102〜0110の9件はM4からM3残作業に変更し、新親0112で管理する。初期実機受入は0104、M4追加実機評価は0113、最終回帰は0102、WSL受入は0103。M1/M2旧票は完了のまま、M3は親1件と引継ぎ9件が未完了。過去のM4移管記録は履歴であり現行の所属ではない。実際の合否・技術的な依存条件は変更しない。

管理親0089の直下に0024（Manager）、0030（乱数）、0050（RAM）、0077〜0080（入力拡張）、0085（単色LED）、0113（追加実機評価）を明示する。旧親や技術依存は各子の履歴として残す。0036はM4/M5所属だが、現行の管理親0024の下に一度だけ表示する。

### 2026-12-08 所有者画面の機能停止・認証付きOATH保存試験

- 0026f56: OATH選択ページの所有者画面に、Manager保存庫がロック中でも認証済み所有者が利用できる物理OTP状態取得・停止を追加。保存庫解除中は従来のOATHパネルを使用し、未対応サービスや通信失敗でも所有者操作を維持する。状態は取得時点と明記し、結果不明で自動再送しない。OATH非選択ページにはボタンを追加しない。生成ページ/解除UI/割当UI Node.js試験3/3 PASS。元ソース5件・生成スクリプト・旧生成ファイルのblob照合後、正式Python生成スクリプト実行・--check 2ファイル成功。変更5ファイルのテスト済みblob照合後push。
- f1e5381: tests/oath_anchored_registry.cppで実OathVaultKey/OathRegistryVault/OathBoundRegistryRecords/VaultAnchoredSnapshotStore/ManagerOwnerAnchoredLog/OathRecordOutputを接続。GCC/Clang C++14 ASan/UBSan 2/2 PASS（OpenSSL AES-256-GCM/HMAC-SHA256、既設Mbed TLS 3.6.5 HKDF、固定版宣言に合わせた局所ABIヘッダー）。1,792Bフレームの全書込み中断位置0〜1792を各コンパイラで検査し、確定前のコード非公開と再起動時の旧/新カウンター・割当整合を確認。アンカー確定応答消失の確定あり/なし、誤鍵・無許可初回登録・Flash巻戻し拒否・削除時の割当消去も確認。OTP計算・Flash・アンカー・乱数・許可は試験用実装/模擬であり実機耐性の証明ではない。固定版Mbed TLS用test-manager-credential-host.shに登録したが同構成の実行は未実施。
- 並行実装のManagerPairedEnrollmentStore/ManagerPairedInitialPolicy/ManagerPairedLog/VaultPairedSnapshotStoreは所有者情報と一般データの一括確定を提供する。OATH専用DEKと領域を含む初回登録・DEK変更/復旧の整合保証は未実装。既存の一括確定処理を重複作成せず、同じ保護条件を維持して接続する。実独立アンカー(0098/0092)・製品鍵/実Secure通信・master.cpp配線・全体回帰・ARM・実機は未成立。通常版は機密機能を無効のまま維持する。

### 2026-12-08 所有者・一般保存庫・OATH保存庫の一括確定

- 7afd0fc: OathPairedData/OathPairedDataView/OathPairedSnapshotStoreを追加。KCOD v1固定長画像に独立暗号化した一般/OATHのKCVD画像を格納し、既存ManagerPairedLogのデータ側CASを共有する。片側更新は他方と所有者画像を保持し、保存庫ID/レコードID/次世代を検査する。初回暗号文生成・ルート鍵交換時の両保存庫再暗号化を追加。自動移行しない。試験2/2 PASS（実AES-GCM/HMAC/HKDF、模擬Flash/アンカー/OTP計算）。初回途中の電断、両方向の独立更新、旧世代、確定応答消失の旧/新復元を確認した。所有者画像はこの段階の試験では固定テスト画像。
- 76caee3: OathPairedInitialPolicyを実ManagerEnrollment/ManagerPairedEnrollmentStoreへ接続。既存の所有者資格情報・復旧キースロット生成と物理承認・復旧キー確認を再利用する。平文ルート鍵を候補へ保持しない。実ManagerRecoveryによる通常復旧はルート鍵を維持し、一般/OATH暗号文を変更しない。誤復旧キー確認・物理承認拒否・初回一括確定・旧/新復旧キー・新所有者パスフレーズによる解除・OATH割当維持を試験2/2 PASS。
- b21e58c: OathPairedTransitionImages/prepareOathPairedRekeyImages/OathPairedRekeyStoreを追加。実所有者資格情報と既存ラッピングを使用して新ルート鍵・新復旧キー・両暗号文の候補を生成し、ManagerOwnerStore::commitChangeの資格情報検証と全画像CASを共有する。保存世代不一致・無許可・途中書込み失敗後の旧画像維持・重複確定拒否・旧鍵拒否・新復旧キー・HOTPカウンター1と割当の維持を試験2/2 PASS。ルート鍵交換の候補生成と内部確定までであり、再認証/復旧キー確認/物理承認/排他/全リース失効を担う製品操作状態機械とHTTPは未接続。通常復旧と区別する。
- 試験は各変更時にGCC/Clang C++14 -O1 ASan/UBSan、OpenSSL AES-256-GCM/HMAC-SHA256、既設Mbed TLS 3.6.5 HKDF/PBKDF2（固定版API宣言に合わせた局所ABIヘッダー）で実施し、変更blobを照合後mainへpush。既存test-manager-credential-host.shのoath_anchored_registry試験を拡張した。固定依存の同スクリプト全実行は未実施。
- 資源上の注意: 試験構成の一般平文64B/OATH平文1536B、各暗号文61B増・KCODヘッダー8Bで複合データ画像1730B、Logのデータフレーム1792B。ホストGCC -Os -fstack-usage（非sanitizer、実テンプレート展開）でAnchoredStore::replace 16416B、OathPairedRekeyStore::commitChange 15712B、ManagerPairedLog::append 7696Bの個別関数スタックが報告された。コールチェーン合計でもARM測定値でもない。製品の一般保存庫を64Bに制限する意味ではなく、現構成を製品採用可能とは判定しない。大きな画像コピーと再帰しない固定作業領域への移動を検討し、ARMで最大スタック・RAM・Flash/消去寿命・通常入力への影響を評価する。利用可能なローカルARMコンパイラなし。実独立アンカー(0098/0092)、製品Secure通信、鍵/解除リース失効の配線、master.cpp・USB製品統合、固定依存全回帰/ARM/実機は未完了。通常版は機密機能を無効のままとする。

## 2026-12-08 M4完了境界とM6への残作業移管

M4はRP2040で独立して実装・検証できる範囲を完成させる。0092の独立アンカー成立をM4全体の完了前提にしない。以下の区分は旧完了条件のうち0092に直接依存する部分にのみ適用し、その他の要件を削除しない。

| 担当 | M4に残す作業 | 0114 (M6) に移管する作業 |
|---|---|---|
| 0021 | TOTP/HOTP共通処理・UI/HID評価接続・権限・時刻・ARM回帰 | 独立アンカーを必要とする実保存・製品有効化 |
| 0024/0025/0028 | Manager UI・TLS・個体信頼・所有者認証・操作状態機械・評価接続 | 独立アンカー依存の実保存・認証状態の製品有効化 |
| 0026/0027/0032 | CM連携・台帳・メタデータ・復旧UIと認可評価 | 独立アンカーを必要とする保護台帳等の製品接続 |
| 0031/0035 | 暗号化入出力・復元GUI・対象選択・評価用保存との往復 | 独立アンカーを必要とする実保護Storeと確定操作 |
| 0033 | 消去・失効・借用寿命・評価構成の統合と検証 | 移管対象の製品機密経路での追加検証 |
| 0082 | 通常履歴/プロファイル保存・製品既定化・復元・評価用暗号転送 | 独立アンカー依存の機密復元/保存のみ |
| 0095 | Paired共通処理・PC参照クライアント・TLS・時刻・ARM評価 | 独立アンカー依存の実登録・鍵/権限永続化・製品有効化 |
| 0100/0101 | 通常物理承認・入力/設定/左右同期・通信評価配線・資源削減・最新回帰/ARM | 独立アンカー依存の保護方針保存と実製品配線 |
| 0070/0074/0113 | 成立済み機能・分離した評価構成の実機試験 | 実アンカーが前提となる製品実機試験 |

- [ ] 各担当の非依存実装・ホスト試験・必要ARM生成を完了し、通常製品で未成立機密機能が無効であることを検証する。
- [ ] M4実機受入は0113で集約し、未実施・不合格を成功扱いしない。独立アンカー依存の受入のみ0114へ移管する。
- [x] 0076/0036等の未確定候補は採用範囲を記録し、任意候補を無条件で必須にしない。大容量・RP2350固有範囲は0096/0093を維持する。
- [ ] 子チケットごとにM4の残作業と試験根拠を確認して完了判定する。依存移管だけを理由に未完了の開発を完了としない。

既存の有効化条件・保護要件・優先順位1→4→5→6→3→2を維持する。模擬アンカーは評価専用とし、Basic降格・通常Flashによる独立アンカー代用は禁止。M4完了は0114の製品有効化や実機合格を意味しない。

## 2026-12-10 M4の残作業と直近の受入候補

| 区分 | 残作業 |
|---|---|
| 優先1・4：通常製品の設定/入力 | 0082の履歴・プロファイル保存/復元を通常製品に統合し、0101の追加入力・左右同期・保存/復元について評価構成と通常製品を別々に受け入れる。評価UF2の作成だけでは製品既定化を完了としない。 |
| 優先5・3・2：管理・認証 | 0024〜0028のManager・認証/パスキー台帳の製品配線、0031/0032/0035の鍵配信・バックアップ/復元、0021のOATH HID評価接続とARM、0095の製品鍵/時刻・接続を進める。0076には安定個体ID連携が残る。0036は実Chromiumの独立生成合格と保管庫/製品連携を分け、後者を無条件でM4必須としない。 |
| 優先6・実機 | 0030の製品通信や乱数、0050の残る割当経路と実測予算、0033の消去確認、および0113に集約した電断・高水位・USB/左右入力/物理承認の受入。実測は評価/計測構成と通常製品とを区別する。 |

[0101](0101-ss44-expansion-integration.md)の非計測評価版run 48449605347は独立照合済みで[0113](0113-m4-hardware-acceptance.md)に記載。現環境でGCCの共通139件・SS44既定42件・追加入力49件、生成Manager KCHI v1/v2とChromiumレイアウト、評価ZIP検査7件が合格。ホスト全スクリプトはGnuPGのagent起動エラーで停止しており、全回帰合格ではない。独立保護アンカーを要する実保護保存と有効化は0114（M6）で追跡し、M4全体をその成立待ちにはしない。

## 2026-12-10 M4の受入状況と再開条件

| 項目 | 確認済み | 未確認・再開条件 |
|---|---|---|
| 0082 / 0101 履歴・プロファイル | 通常Managerの実ブラウザーと模擬Flashで旧形式からの移行・再起動後の復元を確認。評価用ARMのUF2/ELF・領域を照合。 | 通常版の保存形式切替前に、0113の実Flash・USB・左右同期・電断復旧を既存の評価UF2で受け入れる。今回の実機除外で合格には変更しない。 |
| 0031 / 0035 復元 | [実AES-GCMのSS44結合試験](https://github.com/hatolife/keycore/commit/f4a65a51524b0d7e649f81f4c23dbbaa8a0c1b9d)で旧バックアップ照合、正常復元、再利用・信頼失効時の無変更を確認。 | 製品用の鍵配送・信頼登録は未配備。独立アンカー依存の実保護Store・製品有効化は0114で扱う。 |
| 0021 OATH | [実HTTPSの結合試験](https://github.com/hatolife/keycore/commit/63309ceff967ef258638f6c449983a63951ed01f)で実ルート・用途限定解除・信頼失効時の中止を確認。 | 製品用証明書・鍵と保存庫への配備は未実施。独立アンカー依存の有効化は0114、実機HIDは担当票で別途受け入れる。 |
| 0031 Windows / GnuPG | 固定OpenPGP.jsとLinux Chromiumでネットワークなしの復旧・再読込みが合格。 | ネイティブWindowsの復旧、gpg-agentが動作する環境でのChromiumとGnuPG双方向試験を別々に行う。SS44実機は不要。 |

この表は最新の合否と再開条件の整理であり、既定設定、保護条件、担当と完了状態は変更しない。

## 2026-12-10 実機・Windowsを除外した作業範囲

今回の作業では利用者指示により実機とネイティブWindowsでの確認を実施しない。0113の受入は未確認のまま残し、既定の保存形式・認証・保護条件は変更しない。製品用の秘密鍵や保護ストアも未配備のままとする。GnuPGはLinuxで検証を続け、0031の公開鍵暗号化から復旧HTMLへの片方向は合格、agentが必要な双方向は未確認と区別する。

通常SS44とKCH v2候補を分けたCMake構成、直接生成の出力検証・同時生成ガードの関連ホスト試験を再実行して合格。候補設定と通常版の切り替えは別の判断とし、実Flash・電断の根拠がない状態で利用者データの保存形式を自動変更しない。

## 2026-12-16 実装順の更新

[0118](0118-m4-remaining.md)の先頭0076は個体別の暗号化オフライン失効支援まで結合。0032の一般台帳操作・0031の製品鍵配送と、0114の有効化条件はそのまま。

## 2026-12-16 M4の現在地

現行16項目の判定は[0118](0118-m4-remaining.md)に集約。0076は紛失後の個体別手動支援のみ、0036はPCの限定評価のみとし、自動失効・製品の大容量保管庫は含めない。M4の入出力・認可・通信評価と実機受入、独立アンカーを要する製品配備を区別する。

- 同じmainでSS44の従来保存と新形式候補を別々に生成・検査済み。最新の生成識別子・受入条件は[0113](0113-m4-hardware-acceptance.md)。実機は保留。通常版の新形式既定化は0082で受入待ち。
- Linuxの実ブラウザーとGnuPGで公開鍵・パスフレーズ・併用形式を確認。GnuPG側で秘密鍵を生成・取り込む別5件は環境制限で不合格、Windowsは未実施。[0031](0031-encrypted-backup.md)に記録。

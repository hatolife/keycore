# 0050 RP2350実行時RAMの予算・安全性受入

親: [0090](0090-rp2350-expansion.md)
状態: 作業中
進捗: 通常4構成と分離構成で予約・下限・例外を検査。全体の割当失敗・断片化・実機での余裕は継続。

## 現行担当（2026-12-11）

RP2350で必要なリンカー境界、スタック/ヒープ、割当失敗時の安全性を再評価する。RP2040固有の追加全経路監査・容量最適化は凍結。既知のスタック不足、境界検査、失敗時の安全性は0101/0113で維持。 旧実装・試験結果は[凍結ブランチ](https://github.com/hatolife/keycore/tree/frozen/rp2040-specific-delete-later)に保存。以下は履歴であり、旧完了条件は現行の作業指示ではない。実機はM5の一括受入で管理し、個別実機票を新設しない。

## 2026-12-30 Pico 2の実ELF

[0120](0120-pico2-evaluation.md)の実ELFについてリンカASSERT、nm、ALLOCセクション、逆アセンブルを照合。両版ともヒープ上限0x2007c000、core1はそこから0x20080000まで16 KiB、core0は0x20082000まで8 KiB。32 KiBのヒープ下限は生成時の暫定検査値。ヒープのアドレス幅はminimal 412940 B、integrated 402600 B（0122向けMbed TLS関数別リンク後）。最大単一フレームは両版の `cbor_get_assertion` 6784 B、無界動的フレームはGCC報告分で0。スタックのダミー領域をヒープと重複計上しない。関数単体の値は割込み込みの最大使用量ではない。

両版でNewlibの再帰ロックと7関数からの失敗復帰可能なcalloc呼出しを確認。pthread代替で2スレッドの再帰、例外時拒否、積の桁あふれを検査。`sh scripts/test-runtime-oom-host.sh` の隔離Linux版でASan/UBSan、swtpmを使用し、割当失敗時の拒否、通信復旧、資格情報・PIN設定の保持と通常回帰を確認。全呼出し元の回復、実ヒープ消費、両コアの排他とUSB割込みを含む高水位、長時間断片化は未判定。実機項目は[0121](0121-m5-hardware-acceptance.md)。

## 凍結前の履歴

目的: RP2040/RP2350の限られたRAM内で認証・入力・設定処理を共存させ、実行時のメモリ不足・断片化・スタック破壊を予防する。0029の静的サイズ監視を補完する。初期実装および0014の完了条件には追加しない。現在必要な安全性確認や既存の容量監視は維持する。

## 作業・完了条件

- [ ] 固定版SDK、Pico Fido、Mbed TLS、TinyUSB、KeyCoreのmalloc/calloc/realloc/free、new/delete、独自プール、静的バッファ、両コア・IRQのスタック利用を調査し、計測から漏れる経路を特定する。
- [ ] リンカー配置に基づく静的領域、両コアのスタック予約、ヒープ、固定プール、安全余裕の予算を構成別に決める。静的配列内のプールを二重計上しない。初期値・警告閾値は測定後に決定する。
- [ ] 割当・解放の現在量、最大量、失敗回数、管理オーバーヘッド、最大連続空き領域等を必要に応じて測定する。秘密値・鍵・入力内容・生ポインタを診断出力に含めない。
- [ ] 通常キー走査・HID送信など時間制約のある経路では起動後の動的割当を極力避ける。可変長処理には固定容量バッファ、プール、上限付きアロケータを比較し、必要な箇所から採用する。
- [ ] ヒープ全体の物理境界と予算を強制し、必要ならモジュール別の上限・予約を追加する。サイズ加算のオーバーフロー、整列、calloc積の溢れ、realloc失敗時の元領域維持、両コアの排他・IRQからの利用制限を検証する。割当量だけで断片化を解消できるとはみなさない。
- [ ] 割当失敗時の上流呼出しを監査し、認証処理は失敗として終了し、設定は中途半端に変更せず、通常入力の停止・キー固着を防ぐ。秘密を扱う領域の寿命・消去は0033と整合させる。失敗時に無条件再起動する設計を避ける。
- [ ] GCCのスタック使用量レポート、両コアの高水位計測、ガード/カナリア、割込み・最悪ネストを評価する。高水位測定のみで将来の最大使用量を証明しない。対応可能な保護はボード別に選択する。
- [ ] ホスト試験で上限・断片化・並行利用・意図的割当失敗を再現し、実機で認証・USB・左右入力・設定保存・追加機能の並行負荷と長時間動作を測定する。0029の容量レポートと比較できる形式にする。

今回は起票のみ。共通アロケータの採否・具体的予算・上流の変更範囲は未決定。初期版のコードやメモリ配置は変更しない。

## 2026-12-08 リンカー・GCCスタック計測と予約不足への対応

8cca89d/06ccbd0/cbd6eb26/367a931: ELFリンカーシンボルからヒープアドレス範囲と両コアのスタック予約を分離し、非ALLOCのダミー領域も考慮する。GCC -fstack-usageを評価生成時に使用し、関数フレームと上限不明の動的フレームをJSONに保存。関数単体のサイズであり、コールチェーン/IRQ/ライブラリ全体の最大値ではない。ローカルELF6/6、スタック集計2/2、リンカー予約2/2、Flash境界8/8、prepare試験PASS。通常ビルドでは評価フラグを既定化しない。

生成専用commit ccbb27824dd24f155762873fb47a1320b990a3b5: SS44全入力拡張 [47869435202](https://github.com/hatolife/keycore/actions/runs/47869435202) と隔離ROSC3構成 [47869435223](https://github.com/hatolife/keycore/actions/runs/47869435223) を生成し、成果物のSHA256とSS44の48KiB境界2945ブロックを照合。SS44 Flash753920/999424B、ALLOCセクションRAM222892/270336B、未配置47444B。初回のリンカー詳細レポートは非対応判定であり、その値からヒープ安全余裕を推定しない。SS44のGCCレポート2745記録/282ファイル、上限不明dynamic 0。cbor_get_assertion 6792B、cbor_make_credential 5928B、vault_export_blob 4864B、vault_import_blob 3976B。4構成でcore1の.stack1_dummyは2048B。固定上流のcard_start→multicore_launch_core1とcbor_threadを確認。認証処理フレーム単体が予約量を超過する重大なリスクであり、実機で破壊が観測済みという意味ではない。旧UF2を実資格情報で使わない。

評価案: KEYCORE_RUNTIME_STACK_EVALUATION=1でcore1=16KiB、core0=8KiB、メインRAM/ヒープ上端0x2003c000とし、両スタックとヒープの重複をリンカーASSERTで拒否。Flashの予約境界は維持。初回隔離評価 [47871502426](https://github.com/hatolife/keycore/actions/runs/47871502426) はminimalにリンカー指定が適用されずSCRATCH_X 12288B超過で失敗。367a931でRAMリンカー指定をFlash予約フラグと分離しminimal/integrated双方へ適用、隔離構成の既存ガードを維持した。修正版の生成 [SS44](https://github.com/hatolife/keycore/actions/runs/47872436591) / [隔離ROSC](https://github.com/hatolife/keycore/actions/runs/47872436185) を要求済み。実機確認前に通常構成へ既定化しない。スタック増量はヒープ容量との交換であり、十分な予算かは未確定。Secure製品構成の成立を意味しない。

実機: 生成物の新リンカー境界と固定上流起動コードを照合後、実アカウント/秘密を使用しない隔離機で両コア高水位、IRQネスト、ヒープ最大量/割当失敗、入力・認証・保存・左右通信の長時間負荷を測定する。実スタックの内容、秘密、ポインタを診断へ出さない。スタック増量だけで最悪時の安全性を保証しない。通常RP2040のSecure有効化条件は変更しない。

### 修正版ARM生成・成果物確認

生成専用commit 41e9e8f490de66d558d5ec3812deea2f44d7d665（main 367a931相当）の[SS44](https://github.com/hatolife/keycore/actions/runs/47872436591)と[隔離ROSC](https://github.com/hatolife/keycore/actions/runs/47872436185)は成功。両ZIPと4UF2のSHA256を照合。全4構成でcore0=8192B、core1=16384B、ヒープ上端0x2003c000、リンカー詳細availableを確認。SS44の48KiB境界2945ブロックPASS。

| 構成 | FlashペイロードB | ALLOC RAM B | ヒープアドレス範囲B |
|---|---:|---:|---:|
| SS44全入力拡張 | 753920 | 237228 | 24912 |
| Pico minimal ROSC | 465664 | 106308 | 155832 |
| Pico integrated ROSC | 474112 | 108588 | 153552 |
| SS44 split v2 ROSC | 497152 | 110672 | 151468 |

SS44 artifact 16082179481、ZIP SHA256 aecc2cc795c2272639de97b2e54944e4445b98fb5ce1b4aa54c15155b8049969、UF2 SHA256 9068cee4cd208b1dbc42e54aadc2b7b7350d9c6f5b3011ee3e9c8b677be01c11。隔離ROSC artifact 16084720328、ZIP SHA256 0da5d3a9951721726f5d0d30b6d0e078270bbd69553ab43a4b2fe4b8c58c4064。GCC関数記録は順に2745/1891/1919/2335、上限不明dynamic 0、最大単体フレーム6792B。ALLOC RAMは非ALLOCのcore0予約等を含まない。ヒープ範囲はアロケータの管理領域や既使用量を差し引いていない。実行時高水位、最悪コールチェーン、実機エントロピーは未測定。実資格情報を使わない評価専用であり既定構成・製品Secure条件は変更しない。

## 2026-12-08 実行時RAM計測評価版

8d2d893/a9acc23: 16/8KiBスタックを独立確保した明示評価版に、現SPより下の未使用領域へのマーカー書込み・観測最大値、core1再起動を跨ぐ最大値、境界/最下部到達フラグ、Newlib _sbrkのヒープ拡張位置/最大/失敗回数を記録する。core0は初期化時から1秒間隔、core1は認証スレッドの開始時と処理完了時。測定中は当該コアの割込みを停止し、既知のリンカー境界以外、例外モード、MPU有効時はスタック計測を拒否する。MPU保護を解除しない。デバッガーで両コア停止状態のkeycore_runtime_memoryの数値を取得し、秘密データ/ポインタ/生RAMを通信・ログに出さない。計測機能は通常版へ追加しない。GCC/Clang C++14 ASan/UBSanの集計・境界・飽和試験、ステージ生成2/2、prepare試験1/1、シェル構文検査PASS。

[ARM生成47878452323](https://github.com/hatolife/keycore/actions/runs/47878452323)成功。a9acc23相当、artifact-build b006503380b670e89973da05a50984a3ff54fa2d、artifact 16086727403、ZIP SHA256 8cbeb0ae2935f63d6d6fc45e879b55320104c8b2d4a3970fda8b556815c9f8a5、UF2 SHA256 feb993efc67267196678b133ed4ca740ca5276cc92f879848fb6c4a0bdbf0523。Flash754944/999424B、ALLOC RAM237312/270336B、ヒープアドレス範囲24828B、core0=8192B/core1=16384B、48KiB予約境界2949ブロックPASS。ELF・スタックレポートと_sbrk_r→__wrap__sbrkの逆アセンブルを添付し、実リンクを確認した。生成後のバックアップ変更は含まない。

残り: 実機で観測高水位を取得する。マーカー衝突・未観測期間・NMI/割込み・走査負荷があり、最大値を安全保証に使用しない。ヒープは確保されたアドレス範囲/拡張失敗でありmalloc個別生存量・断片化・全割当失敗を測定しない。実機割当失敗対策と予算設定は継続。実資格情報を使わない隔離評価のみとする。

2026-12-08: M4の管理上の親を[0089](0089-expansion.md)へ統一する。従来は親なし。技術上の依存・完了条件・状態・試験結果は変更しない。

## 2026-12-08 ヒープ予算制限・割当失敗対策

2014982: 評価版のNewlib _sbrkを物理上下限と明示した予算で制限する。KEYCORE_RUNTIME_HEAP_BUDGET_BYTESは0〜270336の整数、物理範囲と小さい方を適用する。計測構造体version 2に実効予算と予算拒否回数を追加。既定値は物理範囲であり安全余裕の実測決定ではない。dce3c78/60865a3: CTAP複数資格情報保持とFlashメタデータ操作の割当失敗対策を追加、0033の認証データ消去・エラー処理を維持。固定SDKのmalloc mutexを使う既存経路を前提とし、直接_sbrk/IRQからの利用は未検証。PICO_MALLOC_PANICは既定のまま維持しているため、割当失敗時の認証・入力継続は保証しない。

[ARM生成47992961913](https://github.com/hatolife/keycore/actions/runs/47992961913) 成功。artifact-build 76a36003c819e592136410c2caa625bfe640c2fc（main a52e55d1003c86ecdb63afb254d1e6c5dce04cba相当）、artifact 16138460806。ZIP SHA256 c542aaaa041b2aa16471b5b28552822bb70a3c266d51b1e83b466261e5f64971、UF2 SHA256 a5a2b566f62808718e37347ec1b05ddbd416e6433f8ebac66b4eb5b555accf5a をローカル照合。Flash755968/999424B、ALLOC RAM237336/270336B、ヒープ範囲24804B、core0/core1=8192/16384B、48KiB境界2953ブロックPASS。_sbrk_rから__wrap__sbrkへの呼出しを確認。ソースartifact 16138395477を展開しGCC/Clang C++14 ASan/UBSanの予算・計測試験各2件、ステージング4/4、スタック予約2/2 PASS。実機未測定。

9f08182: 資格情報ロードの2割当を検査し、失敗時は中間データ消去・部分初期化済み資格情報の解放を行う。評価構成の固定USB数に応じてHID受送信・送信状態・タイムアウト配列を静的化。上流固定版のusb_buffer_tは2052B（上記ELFのDWARF）、SS44 NCM構成の受送信4個分は8208B。従来のヒープ起動時割当を静的領域に移すため、静的RAM増加は意図したもの。USB構成数はステージ生成時に検査し、実行時不一致は起動時panic。USBキュー等のSDK内部割当は別途監査対象。ステージング4/4 PASS（合成入力による置換検査、実CTAP割当失敗試験ではない）。ARM再生成要求568b051、結果未確認。通常版は変更しない。

残り: Mbed TLS/TinyCBOR/TinyUSB/lwIP/SDKの全割当経路および未監査上流の失敗時復帰、IRQと並行負荷、断片化、構成別の実測予算・ガード評価。独立プールを追加する場合は静的領域との二重計上を避ける。実機高水位等は0073と連携し、実アカウント・実秘密を使わない。全条件の合格前に完了としない。

### USB静的化後のARM生成・実リンク監査

[ARM生成47994841696](https://github.com/hatolife/keycore/actions/runs/47994841696) 成功。artifact-build 568b0518055d8177d3998c8df0611025d525875a（main 537063c22e9e360c0450ebbad29bf033122cf53b相当）、artifact 16138866438。ZIP SHA256 f40fdf7da717d72211ed916446607ca409be15f37f3ea0a69ee86f1b2ef833b6、UF2 SHA256 49925a61f177cd872f0df1ee9ebcb4533c265076e90221bdaac199d5a5fe022eをローカル照合。Flash735488/999424B、ALLOC RAM244000/270336B、ヒープ範囲18140B、core0/core1=8192/16384B、48KiB境界2873ブロックPASS。ELFシンボルでhid_rx/hid_tx各4104B、timeout_counter 12B、send_buffer_size 4B、last_write_result 2Bを静的領域として確認。_sbrk_r→__wrap__sbrk実リンク維持。並行開発による他変更を含むため前回とのFlash/RAM差をUSB変更だけの効果とみなさない。ソースartifact 16138603053のSHA256照合・展開、ステージング4/4および一覧検査PASS。

LLVM objdumpの逆アセンブルから直呼出し・直接分岐を局所集計（動的間接呼出し・別名・最適化の全経路は保証しない）。__wrap_calloc 129箇所/82呼出し元、__wrap_malloc 3箇所/3元、__wrap_free 172箇所/68元、_malloc_r 14箇所/12元、_realloc_r 1箇所、_sbrk_r 6箇所/2元、__wrap__sbrk 1箇所。mbedtlsのMPI/MD/ASN.1等とTinyCBORの文字列複製、C++例外ランタイム、Newlib内部のstdio等が残る。lwIPのmem_malloc 1箇所、memp_malloc 14箇所/8元、pbuf_alloc 13箇所/9元は独立メモリプール等も関係し、_sbrkだけでは全使用量・断片化・失敗を計測できない。Newlibの内部割当はSDK外側のmalloc mutexだけで全て直列化できるとは未確認。IRQ呼出し・間接経路も未確定。PICO_MALLOC_PANICを解除していない。割当失敗時に通常入力を維持できることや実機安全余裕は未検証であり、0050を完了扱いにしない。


## 2026-12-08 割当失敗の回復・内部排他・計測の追加

- 088cd8b: Newlibの_sbrk境界判定と拡張をRP2040 OS1スピンロックで直列化し、例外コンテキストからの拡張を拒否。下位拡張の失敗と予算超過を区別するホスト試験を追加。1237895: 2スレッドの排他モデルで128要求中64成功・64拒否、範囲重複なし。GCC/Clang C++14 ASan/UBSan合格。実機IRQ/両コア試験とは区別する。
- 78225fe/940bee1/3c634e1: 固定上流ホストエミュレーターでの故障注入を再現可能にした（`scripts/test-runtime-oom-host.sh`）。TinyCBORエラーの成功値への切詰め、資格情報ロード失敗の除外/許可リスト判定、所有権移動、設定更新、強制PIN変更での確保順序等を修正。CTAP/U2F計13回の割当故障注入と既存資格情報の署名・PIN・設定の維持を確認。通常CTAP/U2F回帰22項目合格。ASan/UBSan有効、エミュレーターの強制終了に伴いLeakSanitizerは無効。製品RP2040での故障回復の証明ではない。
- 464f333: Newlib内部の空実装だったmalloc lock/unlockを再帰mutexに置換。故障回復を検査した9箇所の直接callocだけが失敗時NULLを返す評価構成とし、その他のSDK既定panicは維持。積のオーバーフローを検査。計測構造体version 3にmallinfoのarena・allocated・free_bytes・free_blocks等と限定割当の要求/失敗回数を追加。GCC/Clang計測試験とステージング合格。19bc1c6: 隔離ROSCのトークン再設定エラー処理を維持してRAM対策と合成、エラー時のdataf解放を追加。ステージ試験6/6合格。da0de3e: 隔離ROSC3構成の生成手順にruntime-memory指定を追加、YAML/shell構文検査合格。

### 最新SS44 ARM生成

[48000045577](https://github.com/hatolife/keycore/actions/runs/48000045577) 成功。artifact-build d87aa3c110c933ce97793818cc0cd22f46bc10de、main b0808cf919ba279e20c9a6c64fc15abcc9946448相当（19bc1c6以前）。artifact 16139724237、ZIP SHA256 068f074e21452d3ef25d141aae8b2661c90108e06cad40cc617b61678f560163、UF2 SHA256 403d6319b0d5e7b27dc3f1d9c6122cf55f8a74f5da0eaf44f7c719b00f35098d。ローカルで照合・48KiB境界2921ブロック合格。ELFの計測構造体128B、_sbrk_rからのラッパー、_malloc_rのロック/アンロック、限定callocの機械語呼出しを確認。

| Flash payload | Flash予算 | ALLOC RAM | core0予約 | core1予約 | ヒープ範囲 |
|---:|---:|---:|---:|---:|---:|
| 747776B | 999424B | 244440B | 8192B | 16384B | 17700B |

__end__=0x20037adc、__HeapLimit=0x2003c000。ALLOCにcore1予約は含まれcore0予約は含まれない。物理ヒープ範囲は実行時空き容量ではない。既定の実効予算は物理上限であり安全余裕ではない。ソースartifact 16140902730の一覧検査合格。

### 監査境界・残作業

- mallinfoは観測時点のアロケータ集計であり、割当ごとの最大使用量・最大連続空き・全割当失敗を捕捉しない。lwIPの独立プール等は別計測が必要。TinyCBOR・Mbed TLS・Newlib・SDKの全経路の失敗復帰は未確認。IRQ内mallocは外側SDK mutex到達前の制約も残る。実機での故障時入力維持、コア再起動とロック所有権、断片化・長時間負荷・割込み最悪ネストは未検証。
- 未監査経路のPICO_MALLOC_PANICを解除しない。通常版の既定値・Secure有効化条件を変更しない。新たな割当回復を有効にする際は呼出し元と下流のエラー処理・0033の消去を検査する。
- 実機計測手順と記録項目を[0073](0073-runtime-memory-hardware.md)に追加。実機でしか判定できない予算・余裕・動作時間は同票で評価する。結果を0050の予算決定に戻す。実機試験のみ残ったとはみなさず、非実機の監査・不足実装も0050で継続する。


### 隔離ROSC 3構成の実行時RAM評価版

[48001532664](https://github.com/hatolife/keycore/actions/runs/48001532664) 成功。artifact-build 2db0fc24f0ac4099df77ba55e19d8b31b53d6090（main b5362129737c778f9beaf9843c07f7c22293ba06相当）、artifact 16141447252、ZIP SHA256 98754c576c2650c6c576a26043dfbf886ce2e6f9e731d4ea08f1627d6145007f。各構成UF2/ELF/逆アセンブル9ファイルのSHA256照合合格。全3構成でcore0=8192B、core1=16384B、_sbrk/内部malloc排他/限定callocの実リンク確認。通常版・製品Secure有効化条件は変更しない。

| 構成 | Flash payload B | ALLOC RAM B | ヒープ範囲B |
|---|---:|---:|---:|
| Pico minimal ROSC | 475136 | 110688 | 151452 |
| Pico integrated ROSC | 483840 | 121192 | 140948 |
| SS44 split-v2 ROSC | 507904 | 123480 | 138660 |

3UF2 SHA256は順に410dc587f5f4af99a63859e10bd3295483188d40cfd6ef6399bf4202e0d910ea、30f5c72ea44d54b936799a46bb47f7661a23889b56b7a71e718facf1ea14263d、6c0fdc295ab8a85555d17ae58dbd7f3530373de53eb28080f7c10aa9d3848394。SS44全入力拡張と合わせ4構成の静的基準値が揃った。実行時安全予算・独立プール・IRQ/入力継続は未確定。これらは実アカウントに使用しない評価専用生成物。

## 2026-12-08 拡張スタック評価版のELF必須検査

`elf-size.py --require-runtime-stacks` を追加し、`build-auth.sh` の拡張スタック評価版だけに適用する。リンク済みELFからHeapLimit=0x2003c000、core1=0x2003c000〜0x20040000、core0=0x20040000〜0x20042000を独立に照合し、予約重複・未対応配置・未知のALLOC領域・空ヒープ範囲を拒否する。リンカーASSERTの補完であり、出力の取り違えを防ぐ。通常版のレポート生成・既定構成・保護条件は変更しない。評価版の検査失敗時は新UF2の集約前に停止するが、以前の生成物を消去する機能ではない。

ELF合成試験7/7（有効/旧予約/欠落/重複/未知領域/空ヒープ・CLI終了コード）、スタック予約2/2、WSL模擬4/4、sh構文合格。既存ARM計測版artifact 16141855618のruntime-memory.elf（SHA256 af6fac895ecf3a9446f953ec274e9074b9136106b3302d08b7d614cb6bfc3fd5）を実解析して添付レポートと完全一致・検査合格。旧2/2KiB初期版artifact 16167873552の添付レポートを判定関数で拒否することも確認した（旧版ELF自体は未取得）。新規ARM生成・実WSL・0073実機は未実施。ヒープの物理範囲・個別フレームの検査は実行時高水位や安全予算を保証しない。残存経路監査と実測予算の決定は未完了のため作業中を維持する。

## 2026-12-08 新規M4計測版のARM生成・照合

生成専用run [48067412670](https://github.com/hatolife/keycore/actions/runs/48067412670) 成功。artifact-build ee294a09449fa21ee47b0be10eb7c69938cd5c97（main 052b152e5e07c6b4ccb0e4c614c145a6110803f4相当）、artifact 16170389968、ZIP SHA256 9cddb2ba8916733c64a0b3b94724c75468a5555ed7090c4b05e0e2c1af449019、UF2 SHA256 073c22c57b0c1edf50fb1205b6b27a50ef93d2d0841a928f28f15d410fb027ed、ELF SHA256 0892b93f9704237f785a58577b563bb74aa5bf7fce2f4bf685057f0dc0c25db7。既存の無関係な生成要求を維持し、対象ワークフロー1件のみ起動した。CIは生成のみ、検査はローカル実行。

ARM GCC 13.2.1、全入力拡張/compact history/8・16KiB独立スタック/version 3計測構成。UF2 SHA256SUMS・KCH v2更新境界2922ブロック合格。新しいelf-size.py --require-runtime-stacksで実ELFを再解析し、添付レポートと完全一致。Flash 748032/999424B（74.846%）、ALLOC RAM 244440/270336B、ヒープ範囲17700B、core0/core1予約8192/16384B。個別関数フレーム2757件・無制限動的0・最大6792B。計測フックのリンク確認を含むビルドが成功したが、実行時余裕・コールチェーン・IRQ・割当回復の全経路を保証しない。0073の隔離実機受入候補として記録し、通常版の既定やSecureの有効化条件は変更しない。

## 2026-12-09 実行時RAM診断の整合性検査

RP2040評価版の実装に合わせ、スタックの64B未塗布領域とpeakの下限、launch未記録のsample、底到達フラグのない全容量消費、ELFの空ヒープ領域を拒否する。異常なスタック値から残容量を算出しない。割当器のarena・allocated_peakが観測済みのヒープ拡張peakを超える場合も正常扱いせず、計測経路または停止時点の不整合として再確認する。拡張未観測は計測不足のままとする。既存診断と追加の異常系を含むPython単体7/7 PASS。実機観測・全割当経路の網羅・安全予算の確定は未実施。ファームウェア本体の計測方式は変更しない。

## 2026-12-09 M4計測版の静的資源確認

run 48242474622のartifact 16255886105からELFを取得しSHA256 33196b7c246c1c0701e6e931b65eba1b20d9d92c7b8ae179be5175cd6ebf16e8 を確認。独立スタック必須検査・サイズJSON再現合格。ヒープアドレス範囲17700B、core0/core1予約8192/16384B。スタック使用量報告2758件・283ファイル、動的無制限0、最大個別フレーム6792B（cbor_get_assertion）。個別フレームは呼出し鎖や実機高水位を保証しない。ELF検査7/7、実行時RAM報告7/7、予約構成4/4合格。実機の割当観測と安全予算確定は未実施。

## 2026-12-09 lwIP固定プールの静的監査

既存 `scripts/elf-size.py` に任意の `--lwip-pools` を追加した。固定lwIPのリンク済みELFのmemp_memory_*_baseとram_heapを実シンボルから集計する。既存のセクション合計に含まれる領域であり、合計へ再加算しない。通常の資源JSON形式は変更しない。未検出を未使用とみなさず、範囲外・非OBJECT・サイズ0・重複/矛盾を拒否する。アドレスや実メモリ内容を出力しない。

実M4非計測版artifact 16288862727のELF（SHA256 bd1ad2e43dc0de986c527650960e8e00eaa665739fcef8332b34e454dac3a46d）で9プール8367B（PBUF_POOL 6131B、FRAG_PBUF 363B、PBUF 259B、REASSDATA 163B、SYS_TIMEOUT 51B、TCP_PCB_LISTEN 227B、TCP_PCB 783B、TCP_SEG 259B、UDP_PCB 131B）、独立ヒープ1619B、計9986Bを確認。Newlibのヒープ24504Bとは別の静的領域である。readelfの実シンボルサイズと一致し、追加項目を除く既存JSONも生成時の添付資料と完全一致。合成ELF単体9/9 PASS（CLI、未検出、重複、範囲外等を含む）。既存ホスト回帰入口を共用する。索引の生成対象メタデータは維持する。プールの使用ピーク・割当失敗・全経路の監査・実機計測は未完了。製品既定・メモリ配置は変更しない。

## 2026-12-09 lwIP実行時カウンタ取得補助

固定lwIP 0a0452bの既存stats_memを両コア停止時に読み、ヒープのavail/used/max（B）と各固定プールの同値（要素数）、err/illegal、記述子の要素数/サイズだけを取得する。9プールの順序・記述子と統計参照の一致を検査し、ELF SHA256を数値記録に添える。実装側で新規RAM領域や通信APIを追加しない。スクリプトは停止・再開・書込み・対象関数呼出しをしない。両コア停止・書込済みUF2と読込ELFの一致は操作者が確認する。

実M4非計測版artifact 16292281156のELF（SHA256 bb6f8c70f8bfbc79ac372e04da048b25240f799019e18883dcbfb8ea635ae676）のDWARF、memp_poolsテーブル、記述子と静的領域を照合。UDP_PCB 4×32、TCP_PCB 5×156、TCP_PCB_LISTEN 8×28、TCP_SEG 16×16、REASSDATA 5×32、FRAG_PBUF 15×24、SYS_TIMEOUT 3×16、PBUF 16×16、PBUF_POOL 4×1532（個数×要素サイズB、配置余裕等は別）。err/illegalは16bitで周回可能。合成取得/検査4/4、実ELF＋合成カウンタのCLI終了0/1/2/3、sh構文、索引再生成/--check合格。GDB実行環境と実機がないため実GDB取得・ピーク・割当失敗・全経路監査は未受入。通常版・計測版のRAM配置は変更しない。

## 2026-12-10 割当関連の直接呼出しを再現可能にする

`python3 scripts/allocator-calls.py firmware.elf` を追加。LLVM objdumpのARM逆アセンブルからmalloc/calloc/realloc/free・Newlib内部・SDKラッパー・限定calloc・lwIP・C++ new/delete等への直接BL/BLX/Bをシンボル単位で集計し、ELF SHA256を付加する。静的命令箇所数であり、実行回数・全経路・動的間接呼出し・別名/veneer・インライン化・条件分岐・IRQを網羅しない。アドレスやメモリ内容を出力しない。監査の補助であり、自動的に安全と判定しない。

LLVM 17.0.0、実ELF2件のSHA256と添付UF2チェックサムを確認。非計測版16292281156（ELF bb6f8c70f8bfbc79ac372e04da048b25240f799019e18883dcbfb8ea635ae676）、旧計測版16255886105（ELF 33196b7c246c1c0701e6e931b65eba1b20d9d92c7b8ae179be5175cd6ebf16e8）の比較（命令箇所/呼出し元シンボル数）:

| 対象 | 非計測 | 旧計測 |
|---|---:|---:|
| __wrap_calloc | 134/84 | 120/77 |
| __wrap_malloc | 3/3 | 3/3 |
| _malloc_r | 14/12 | 17/14 |
| _realloc_r | 1/1 | 2/2 |
| keycore_runtime_try_calloc | 未検出 | 10/6 |
| __malloc_lock | 5/4 | 未検出 |
| __wrap___malloc_lock | 未検出 | 8/7 |
| memp_malloc | 21/13 | 14/8 |
| pbuf_alloc | 21/17 | 13/9 |

非計測版のSDK malloc/callocラッパーは失敗時panicへ分岐し、Newlib内部のmalloc_lock/unlockは空実装であることを逆アセンブルで再確認した。旧計測版の限定callocと内部排他のリンクを確認。異なるソース時点の生成物であり、差を計測機能だけの効果と解釈しない。合成単体2/2、両実ELFのCLI集計、sh構文、issue索引再生成/--check合格。通常版のpanic・既定構成・保護条件は変更しない。実機での失敗回復、高水位、間接経路の監査は残る。

## 2026-12-10 非計測・計測の独立スタック構成でNewlib内部排他を共通化

既存の計測版のNewlib再帰mutexとラッパーをruntime_newlib_lock.cへ分離。計測フック/限定calloc/ヒープ観測は同一ラッパーを共有する。KEYCORE_RUNTIME_LINKER指定時だけ共通ラッパーをリンクし、非計測版でも_malloc_rからのlock/unlockリンクを生成時に必須検査する。実行時計測・限定calloc・_sbrk制限の選択は従来どおり。通常初期版、SDKの公開mallocラッパー、panic、保護条件は変更しない。計測ステージで共通フックが欠落する場合は部分変更せず拒否する。

GCC/Clang C11 -O2 -Wall -Wextra -Werrorのpthread代替SDKテスト各1/1（2スレッド各10000回の再帰取得/解放、割込み文脈拒否）、prepare1/1、計測ステージ2/2、スタック予約4/4、故障ステージ6/6、sh構文・issue一覧再生成/--check合格。実Pico SDK・Newlibとのリンク、IRQ/両コアの実機並行性、残存のpanic経路・高水位は未検証。独立スタック評価構成のみ変更し、製品既定化は行わない。

## 2026-12-10 共通Newlib内部排他のARM生成・回帰

対象main 826c3b543237aafb9404475a3c5516accc537448。両構成ともARM生成成功。生成ブランチの他の.ci要求は維持し、Actionsは生成だけに使用。

| 構成 | 非計測（通常入力評価） | 計測（故障・高水位評価専用） |
|---|---|---|
| run | [48341339149](https://github.com/hatolife/keycore/actions/runs/48341339149) | [48341393104](https://github.com/hatolife/keycore/actions/runs/48341393104) |
| artifact | 16303862896 | 16301589837 |
| 生成commit | 170df45e27ef108b5e9a868c874b108db2e81362 | 681d4ee1298dca7647802509fb0d2956e26b332a |
| ZIP SHA256 | 149748e6b347a3d0fd9fde719f2a1717c17a551bf0b07a2f0457db8c02671f63 | 832928fbaed2c9b4f2e82447ffcd88ba5d165568426738429586f73fbfc14367 |
| UF2 SHA256 | 7a34446d4597a26f5573633ce45a04be783c2072daa6f477c9f58e9cac4ef7b8 | b47531c398f4de8bff141ca8426e0e7b98bf3404d21478b2e421cf9cfb445cf8 |
| ELF SHA256 | 60c870e5fcaba57c6731d6b463c85ca1edc4130c211ddb279b51bece30854c98 | 7fcbab9f7161930531be8cf066826a220c679aa26a73cc1cdfcd93be365ca89e |
| Flash予約境界 | 3092ブロック合格 | 3027ブロック合格 |
| Flash / 999424B | 791552B | 774912B |
| ALLOC RAM / 270336B | 237788B | 244440B |
| ヒープアドレス範囲 | 24352B | 17700B |
| core0/core1予約 | 8192/16384B | 8192/16384B |
| スタック報告（無制限dynamic/最大個別フレーム） | 2752（0/6792B） | 2758（0/6792B） |

両UF2 SHA256SUMS・48KiB更新境界・ELF独立スタック必須検査・資源JSON再生成照合合格。allocator-calls.pyにより両ELFで_malloc_rから__wrap___malloc_lock（2箇所）とunlock（6箇所）を確認。非計測版のlock/unlock計5/14箇所、計測版10/23箇所。計測版のみ__wrap__sbrk 1箇所・keycore_runtime_try_calloc 10箇所/6元を確認。非計測版には計測構造体・限定calloc・sbrk計測ラッパーをリンクしない。前回非計測版との静的差はFlash +256B、ALLOC RAM +152B（ソース差を含み、mutex単体の大きさではない）。

source artifact 16303931998、ZIP SHA256 21e04d4a436123f51eafd009eb2db579f6d7c4113bfb16d28eb06aa7f9097ec1、内部SHA256および対象mainの収録16ルートのGit tree/blob一致を確認。GCC C++14 -Wall -Wextra -Werror ASan/UBSan 共通139/139、SS44全入力拡張49/49合格。同ソースで内部排他模擬1/1、静的割当監査2/2、lwIPカウンタ4/4、計測ステージ2/2、prepare1/1、Node生成画面・issue一覧同期合格。実RP2040両コア/IRQのロック順序・割当失敗回復・高水位・通常製品既定化は未受入。空の試験個体で、対象構成を分けて評価する。

## 2026-12-10 TinyCBOR文字列複製の評価版割当回復

共通Newlib内部排他後の計測版artifact 16301589837（ELF SHA256 7fcbab9f7161930531be8cf066826a220c679aa26a73cc1cdfcd93be365ca89e、UF2チェックサム合格）を静的監査し、__wrap_mallocへの3箇所のうち認証要求の文字列複製 _cbor_value_dup_string がSDKの失敗時panic経路を通ることを確認。固定TinyCBOR c0aad2fbのsrc/cborparser_dup_string.c（blob 30a241e）とmemory.hを確認。既存ホスト故障注入では文字列複製のNULLを拒否して通信回復することを検証済みだが、当該試験はRP2040のSDK経路を保証しない。

RAM計測評価構成だけでステージ済みTinyCBORの複製用cbor_malloc 1箇所を既存keycore_runtime_try_calloc(1, size)へ置換する。既定malloc/freeの互換性に限定し、カスタムアロケータ指定はコンパイル時拒否。既存のCborErrorOutOfMemory・解放処理を維持し、try_requests/try_failedへ計上する（従来との計測対象差あり）。SDK全体のpanic、非計測版、認可条件、プロトコルを変更しない。固定ソースの想定箇所が欠落・重複・再適用の場合はステージ変更前に拒否する。ARM生成時に当該関数からの回復割当リンクを必須検査する。

source artifact 16303931998の対象3ファイルの変更前blobをmainと照合。ステージ単体3/3（新規4異常ケース含む）、故障ステージ6/6、スタック予約4/4、sh構文合格。並行0116のメタデータを補完してissue一覧を正式再生成/--checkし、現行README blob 6144332と一致。実ARM再生成・実機での低メモリ復旧・全TinyCBOR呼出しの失敗伝播の網羅は未完了。状態・完了条件を維持する。

## 2026-12-10 TinyCBOR割当回復後のM4計測版

対象main a07f81fc6a2bc1a140b6b13694ea8d04cb579d01、生成commit 9f07ccee0320427fb9a0f11582caad72890e1dfa、[run 48429279069](https://github.com/hatolife/keycore/actions/runs/48429279069) 成功、artifact 16346877580。ZIP SHA256 23cba12605ffde69d94a67e5372422b8638fb24be5d4c292bcd6d18f76b89ded、UF2 SHA256 ede9521d4491f0b59d4918e7e4f33d0f4fa530d00c8838e681f72498c98376fd、ELF SHA256 a331c484dbe7bdefdf874a58ecffaa517fc620c736f27b0021d202de31ad9439。UF2チェックサム・48KiB更新境界3027ブロック・独立スタック必須検査・UF2/ELF資源JSON再生成一致。Flash 774912/999424B、ALLOC RAM 244440/270336B、ヒープアドレス範囲17700B、core0/core1予約8192/16384B、スタック報告2758件（無制限dynamic 0）。前回計測版から静的Flash/RAM配置量の変化なし。実ELFの直接呼出し監査で__wrap_malloc 3→2、限定calloc 10→11箇所（呼出し元6→7）。_cbor_value_dup_stringは後者へ移行した。実行時の全割当経路・回復を保証しない。

source artifact 16345658199、ZIP SHA256 c41881029d575b32b956cffab655bdb615cfed023114e7472d4e98380a983986、内部SHA256と対象mainの収録16ルートGit tree/blob照合合格。固定依存の公開ソース生成 [run 48429530474](https://github.com/hatolife/keycore/actions/runs/48429530474)、commit a56c376381cbccf0011d80edd92fad4009f993c7、artifact 16346437510（ZIP SHA256 b69d681a9d0f715abfd7b57b8c56b7cf682672a83250c7c6ff71d140131c3f96、内部SHA256合格）。TinyCBOR tree a4720202b3cf8769b4d7cfaaacdcced89f19e2d4を照合。GCC/Clang C99 ASan/UBSan・厳格警告で実パーサー/ステージ済み複製と模擬限定callocを結合。テキスト・バイト・空テキスト・空バイト・分割文字列5種の正常/失敗各1回（計10ケース）、不完全入力の確保前拒否1ケース、ステージ4/4を両コンパイラで合格。8825ee4でPICO_FIDO_DIRを指定したときの既存回帰に登録（未指定では実ライブラリ試験のみskip）。診断報告7/7、lwIP4/4、静的監査2/2、Newlib模擬GCC/Clang各1/1、故障ステージ6/6、予約4/4、issue索引同期合格。今回の実パーサー試験はホストの模擬割当器であり、フルCTAPエミュレーター再実行・RP2040実機・高水位・全Mbed TLS割当失敗伝播・通常製品有効化は未実施。非計測版は前回候補を維持する。保護要件は変更しない。

## 2026-12-10 限定callocの共通試験と拡張結果の整合性

計測版の限定calloc本体をruntime_heap_control.hのinline関数へ抽出し、同じ処理を既存のホスト予算試験で検証する。呼出し元の再帰mutex・IRQ拒否・割当器選択・0サイズ時の扱いは維持する。正常、積の最大値、0、積の溢れで割当器を呼ばないこと、NULL/ENOMEM、回数の飽和を確認。固定Pico SDK bddd20f9のnewlib_interface.c（blob 8925e54）の_sbrkは旧breakを返し、失敗時は-1を返す。物理境界検査後の実breakと期待値、戻り値を照合し、不一致は既存のinvalidに記録する。既に行われた拡張を巻き戻さず、戻り値は変更しない。ホストで失敗なのに移動、成功なのに未移動、旧break不一致の3ケースを検証する。診断異常の検出であって異常SDKからの回復保証ではない。

GCC/Clang C++14 -O2 -Wall -Wextra -Werror -pedantic ASan/UBSanで既存runtime_heap_budget各1/1合格、共通ヘッダーのC99厳格警告コンパイル各合格。前回の実TinyCBOR各4/4とARM資源/3027ブロックの再照合も合格。対象3ファイルの変更前blob一致、issue索引正式再生成/--checkで8a23194一致。フルCTAPホストはswtpm・python-fido2等の不足で未実施。修正後ARM・実機は未実施。評価版以外、既定構成、保護条件、完了条件は変更しない。

## 2026-12-10 TinyCBOR回復入口の隔離CTAP/U2F結合

同じTinyCBORステージ置換処理をホストコピーにも適用する --tinycbor-only を追加。全体ステージ時の変更内容は不変。ホスト試験専用の限定calloc模擬を追加し、従来のmalloc故障注入を try_calloc の実呼出し元へ移す。既存の他の故障注入・認証条件・ループバック限定・合成鍵/PIN・一時HOME/TPM/Flashを維持。製品版に故障注入はリンクしない。

固定公開source artifact 16346437510のPico Fido/Pico Keys/Mbed TLS/framework/TinyCBORの5 treeを全て既存固定SHAと照合。依存生成専用commit 3d80efaae7a196eed9e63791e9d74adf18113a80、[run 48430743209](https://github.com/hatolife/keycore/actions/runs/48430743209)、artifact 16346882116、ZIP SHA256 d8982eac299af7983338ae358af3d9de64f8eb74061a050ac6efa02e2ae3fdcc、内部SHA256合格。Debian 13の公開パッケージとfido2 2.2.1を隔離展開し、システムパッケージは変更しない。

GCC ASan/UBSanで scripts/test-runtime-oom-host.sh がexit 0。CTAP/U2F故障注入13回（新しい1:try_calloc:_cbor_value_dup_string を含む）全PASS、通信回復・登録件数/署名・PINポリシー/旧PIN維持、通常スモーク22/22 PASS。試験スクリプト既存設定どおりエミュレーター強制終了に伴いLeakSanitizerは無効。TinyCBOR全体ステージ/ホスト限定CLI・固定実パーサーの回帰GCC/Clang各5/5、sh構文合格。ソースはa07f81f相当のartifactに8825ee4と今回の試験変更を適用し、並行0116のメタデータを補完してissue索引再生成/--check、現行README blob 8a23194一致。模擬限定callocの成功/失敗でありRP2040上の実ヒープ枯渇を再現したものではない。Mbed TLS等の残存経路、実機の高水位・IRQ・並行負荷・製品既定化は未完了。状態と完了条件は維持する。

## 2026-12-10 固定Mbed TLSの限定calloc故障伝播評価

公開source artifact 16346437510のPico Keys SDK tree a543412d、Mbed TLS tree 3a13c7bc、framework tree 50e13842を照合し、SDK config/mbedtls_config.hを指定してMbed TLSのlibmbedcryptoをGCC/ClangでそれぞれASan/UBSan付きホストビルド。計測版の実装と同じkeycore_heap_try_callocをホスト専用--wrap=callocで使用し、合成入力に限定して確保器の指定回数目を失敗させる。Mbed TLSの設定や製品割当器には変更を加えない。

HOTP SHA1/SHA256/SHA512各2回（計6）、台帳照合鍵導出・key_check・tag各2回（計6）、MPI grow 1回、各コンパイラ13回（計26回）を全て確認。OTP出力未更新、台帳出力のゼロ化、MPI旧値保持、失敗回数記録、全ケースの正常再実行を確認。ASan/UBSan/LeakSanitizer合格。CMake初回のPIE指定不整合は修正。上流原本のPythonキャッシュ生成による再照合失敗を避けるため、固定treeの検査後コンパイラごとの複製を作り、原本を変更しない再現スクリプトを追加した。再現: `PICO_FIDO_DIR=/path/to/pinned/pico-fido sh scripts/test-runtime-mbedtls-host.sh`。通常ホスト試験とは別に起動する。sh構文・issue索引再生成/--check合格。直前の並行CTAP結合13回・スモーク22件の記録は保持する。

前回計測ELFで__wrap_calloc 120箇所、__wrap_malloc 2箇所（C++例外/初期化）、回復限定calloc 11箇所を確認。今回試験は選択APIと呼出し元に限定され、Mbed TLS全体の失敗伝播やARMの実割当回復・並行性を保証しない。SDKのpanicを一律無効化せず、製品既定・認可条件は維持する。全経路監査と実機は残る。

## 2026-12-10 ヒープ拡張整合性修正後のM4計測版

対象main 51a54a72efb2d71809f97323db0e407a85c41682、生成commit 038ff2d78094e463220ccee0dd3c071423387183、[run 48431231963](https://github.com/hatolife/keycore/actions/runs/48431231963) 成功。artifact 16345534208、ZIP SHA256 f25c9053886e2c8495d8a1a25541024c29ea6abe6c52e2b40d16bc74f750f9ca、UF2 SHA256 7c972defff8921ebfa66f3352cc3d88c0ff9a292bc636b4f1dd15a0cd2a71a4e、ELF SHA256 2b8824ae3d49498b514af6ae3937103c5c59f923ef7b50704d7b890f22454c11。UF2チェックサム・48KiB更新境界3028ブロック・独立スタック必須検査・UF2/ELF資源JSONの再生成照合合格。Flash 775168/999424B（前回計測版+256B）、ALLOC RAM 244440/270336B（変化なし）、ヒープアドレス範囲17700B、core0/core1予約8192/16384B、スタック報告2758件（無制限dynamic 0）。実ELFの限定calloc 11箇所・_sbrkラッパー1箇所を再確認。非計測版は前回候補を維持する。

source artifact 16346019554（ZIP SHA256 bf05ec2f1205fd3f790cfd2f725d69b291909d5f0eee7f65e1e4ebdacea896c0）の内部SHA256と対象mainの16ルートGit tree/blobを未変更の展開コピーで照合。GCC C++14 ASan/UBSan・厳格警告で共通139/139、SS44全入力拡張49/49 PASS。生成元のheap budget GCC/Clang各1/1、実行時診断報告7/7、issue索引再生成/--check合格。SS44ビルドは実行時間制限で分割再開して完走。並行作業のCTAP結合と今回追加のMbed TLS故障注入はそれぞれ別記録とし、この生成元に混同しない。実RP2040両コア/IRQ・実割当失敗・高水位・電断・通常製品既定化は未受入。評価構成と保護条件を維持する。

## 2026-12-10 静的割当監査の条件付き分岐

ARMの直接分岐監査に条件付き分岐とCBZ/CBNZを追加。GNU形式（`0x`なし）とLLVM形式の両方の表示に対応し、C++割当関数の途中を指す `+0x` / `-0x` 付きラベルは呼出し先として数えない。割当器、実行時制限、通常製品構成は変更しない。

`python3 -B -m unittest discover -s tests -p test_allocator_calls.py -v` の合成逆アセンブル回帰2/2 PASS。実ARM ELFでの再集計、間接経路の網羅、実機高水位は未検証。チケット状態と完了条件は維持する。

## 2026-12-10 実ARM評価ELFの直接分岐照合

SS44評価版 run 48441068499（ソース172d0f4、ELF SHA-256 `10f5da2065563f6c9731731f677faec3d5e9e72ae746f2c2e42e7414f2b02e0b`）を `scripts/allocator-calls.py` で監査した。DebianのLLVM 19.1.7とGNU ARM objdump 2.44で独立に逆アセンブルし、23シンボル・直接分岐557箇所、呼出し元ごとの内訳を含むJSON出力が一致。非計測評価版での静的な結果であり、間接分岐・実行時呼出し回数・高水位や製品構成を保証しない。状態は維持する。

## 2026-12-11 間接分岐候補の静的監査

0050の全経路監査に向け、ARM逆アセンブルのレジスタ指定BLX/BXを直接割当分岐とは別に呼出し元別集計する。通常のBX LR/R14復帰は除外する。行先が不明な候補であり、割当呼出しと断定しない。既存の直接分岐集計は維持し、他の間接転送、別名、インライン化、実行時到達性は未解決とする。ファームウェアの割当器・認可・製品設定は変更しない。

変更前2ファイルのGit blob一致、既存回帰2/2、追加後Python unittest 3/3 PASS。ClangでCortex-M0+向けの合成ARM ELFを生成し、LLVM objdumpを通した直接malloc 1件、BLX候補1件、BX候補1件、BX LR除外を確認した。製品ELFの再監査、間接分岐先の解決、全体回帰、実機計測は未実施。固定source artifact 16346019554は取得時404であり、現行全チケットのローカル一覧再生成・--checkは未実施。生成対象メタデータは変更せず、状態と完了条件は維持する。

## 2026-12-11 生成済みSS44 ELFの間接分岐候補集計

別の取得可能な生成物を利用した。SS44全入力拡張・可変長履歴・独立スタック評価artifact 16381630032、生成元 fdeb872db70701fea6c40dba106afb5918cd866a、ZIP SHA256 fd7ecbb90035ccf16363de9b850294fc43fdc32a4d0ff7e20f7769b2bfc7c4d5。添付SHA256SUMSのUF2検査合格、ELF自体のSHA256 acd3f5484a9d8dfda05a914b42078312ccee764fffecf34971c39b73d3d25e09 を記録（添付SUMSはELFを対象としていない）。LLVM objdump 17.0.0で直接割当分岐23シンボル557箇所、レジスタBLX候補433箇所/188呼出し元、BX候補85箇所/85呼出し元、両候補の呼出し元の和集合270。これは以前の生成物の静的監査であり、間接候補を割当経路と確定していない。最新製品ビルド、間接先の解決、実行時計測は残る。

source artifact 16379534273（ZIP SHA256 a08f1f14b120cd9403ac898663fdbbf7b5da955f73dd906eb4211577d2002b17、内側SHA256合格）のチケット集合と、3aa7eecのissue treeを比較し、差分10チケットの生成用先頭メタデータ・追加0117・所属を反映。生成スクリプトのblob一致、milestones.jsonの完全blob一致、一覧再生成/--checkと変更前READMEの完全blob一致を確認。今回の進捗更新後も同じスクリプトで再生成/--check合格。チケット状態・完了条件は維持する。

並行0116 step40の更新を維持するためmain 61442f8の先頭メタデータを反映し直し、変更前後の一覧再生成/--checkと変更前README blob 926da9b一致を再確認した。

## 2026-12-30 RP2350の静的検査

対象ELFに対する `arm-none-eabi-nm -n firmware.elf > firmware.nm` の後、例として `python3 scripts/check_rp2350_ram.py firmware.nm --minimum 32768 8192 16384` を実行する。引数はヒープ、core0、core1の順にバイト単位。例示値は採用値ではない。RP2350の通常SRAMアドレス範囲、予約領域同士の重複、スタック整列、指定下限を検査する。両コア予約必須の評価構成向け。別名領域・他のALLOC領域・実使用量は判定しない。

合成nm入力で `python3 tests/test_rp2350_ram.py` 4件合格。次は固定SDKの実ELFでシンボルとマップを照合し、実行時高水位と断片化を含め下限を決定する。

## 2026-12-30 署名専用のM33隔離試験

[0129](0129-assertion-authority.md)の保護側は16 KiBの専用スタックを持ち、模擬入力から台帳・NXP署名・応答確認までの書込み高水位は9,400 B。当時のPico 2評価版のcore0用8 KiBを1,208 B上回る。これは保護側と通常側を分けた別の試験用ELFであり、現行UF2の使用量ではない。統合時は予約範囲、リンク時監査、例外・割込み・通信との同時動作を再検証する。単一フレームやcore1の予約量と混同しない。実機未検証。

## 2026-12-30 保管庫と所有者記録への同時接続

[0131の3接続試験](../docs/vault-relay.md#3接続をm33の保護側で維持する試験)。AN505の保護側は静的領域92,996 Bとスタック予約16,384 B。スタックへの書込み8,840 Bは当時のPico 2のcore0枠から648 B超過。通常側は共有領域込み12,774 B。実機の統合と余裕の検査を要する。

## 2026-12-30 スタック下限

[0133](0133-rp2350-stack-guards.md)で通常評価4構成の予約とMSPLIM、0093の保護側で必要な独立配置を検査する。従来のPico 2 minimalのELFではcore0に8 KiBを予約していたが、起動時のMSPLIMへの設定は0のみで、両コアの実行時下限を強制していない。実機は未検証。

## 2026-12-30 予約と分離の確認

[0133の結果](../docs/rp2350-stacks.md)。4構成の通常評価版は両コア各16 KiB、分離試験はcore0だけで保護側16 KiB、通常側8 KiB。登録・認証、保管庫の単一・3接続を個別に再リンクし、保護側・通常側とも静的領域の末尾ちょうどまで許可し1 Bの超過で失敗することを確認。製品全体の動的割当、断片化、実際の同時動作と実機受入は未完了。

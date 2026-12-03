# 0010 設定専用HIDと物理設定許可

状態: 完了
進捗: Pico実験版SET完了証拠・ホスト試験・ARM生成、基本GUI試験完了、実機は0069

- [x] FIDO/Keyboardと別のvendor HID Feature Reportで設定通信。
- [x] GP5の物理許可と全キー解放時のみ設定書き込み。起動時押下を許可扱いしない。FIDO処理中も拒否する。
- [x] モックUSB、異常長、拒否、再接続、上流置換fixtureをローカル試験。GCC/Clang ASan/UBSan CTest各4/4 PASS、Python fixture PASS。
- [x] ARMビルド生成成功 ([run 46597534416](https://github.com/hatolife/keycore/actions/runs/46597534416))。実機は最終段階。
- [x] 実験保存版のSET_REPORT実転送完了証拠を接続し、ホスト試験・ARM生成を確認。
- [x] 設定専用HIDの基本GUI・一括RAM適用のホスト試験結果を0020で確認。
- Flash永続化・保存GUI・製品構成の統合・実機確認は後続チケットで追跡する。

GP2–4の通常キー、GP5の設定許可スイッチ、BOOTSELの認証承認。GP5は20ms安定解放後の20ms安定押下を要求し、押している間だけ許可する。設定変更はRAMのみ。認証情報へのコマンドなし。設定HIDは usage page 0xff44, usage 1, Feature Report ID 0, payload 16 bytes。

統合版 SHA256: 86d5915fed49986d5c3ad6c74d75198f6746f5ea738c54ce2aa380083b86e817。artifact upload は省略、実機未確認。

## 残作業の分離（2026-12-03）

0049のSET_REPORT完了証拠を既存Pico設定経路に接続し、模擬試験・ARM生成する作業は本チケットで継続。実機は [0069](0069-configuration-hardware.md)、Flashは0015。

## Pico実験保存版のSET完了証拠接続（2026-12-03）

実験保存版（書込みなし・あり）でSET_REPORTの16 bytes受信とStatus ACKの証拠を一度だけ消費し、割込み停止中に検査・設定処理を行う。証拠不一致は設定トランザクション・保存予約・物理許可を失効させる。旧通常版の通信仕様は維持。模擬試験は不完全・異常長のSET、旧設定読み戻し、証拠なし保存予約、正常な保存・排他・電源断相当ケースを含み、通常/GCC/Clang ASan・UBSanでcomposite/pico_save各3/3成功。実験書込み版のARM生成結果は以下。実機でのUSB境界検証は0069で追跡する。

## 完了確認（2026-12-03）

- [x] [run 47014519030](https://github.com/hatolife/keycore/actions/runs/47014519030) のbuildジョブ、Generate guarded write prototype UF2ステップの成功と実生成ログを再確認。生成対象artifact-buildコミット `13226c65eb17d80e129db17e9c725495fabdbf09`。実験書込み版のUF2 SHA256は `71075c6639d874318e015ea23dbe60fa024452be826cc37784de2959a6026ca8`。予約領域との非重複検査1829ブロック、Flash span 468224 B、RAM静的割当93048 B。実行時RAM最大値ではない。artifactは保存していない。
- [x] 現行mainの `keycore/examples/pico/keyboard.cpp` および `scripts/prepare-firmware.py` は同生成コミットとblob SHA一致。build-auth.shの差分はSS44起動時復元の明示オプション追加であり、Picoの既存生成指定は維持されている。
- [x] [0020](0020-online-configurator.md) のWebHID GUI（configurator/online.html）は設定専用Usage選択、読取・単一変更・読戻し・一括RAM適用を実装済み。既存記録のChromium/Playwright共通Codec統合後6/6 PASSを確認。今回は既存の試験証拠を照合し、試験の再実行はしていない。

本チケットの範囲はPico設定HID・GP5物理許可の試作、実験保存版のSET完了証拠、基本GUIへの接続までとし完了とする。旧通常integrated版はSET完了証拠検査を持たず、製品用の安全な書込み経路とはみなさない。書込み可能な製品構成への同検査の強制は0020に明記した。保存GUI・実Flashは [0015](0015-keymap-journal.md)/[0020](0020-online-configurator.md)/[0024](0024-local-management.md)、権限・排他は0025、SS44の物理許可は0019、実機USBは [0069](0069-configuration-hardware.md)、実機Flashは0067、最終全構成生成・回帰は0022で継続する。今回新規のARM生成・全体回帰・実機試験は行っていない。書込みなし実験版の個別最新ARM再生成も未確認であり、最終全構成生成で確認する。

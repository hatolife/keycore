# 0010 設定専用HIDと物理設定許可

状態: 作業中
進捗: Pico実験保存版SET完了証拠・ホスト試験済み、ARM再生成・GUI残り

- [x] FIDO/Keyboardと別のvendor HID Feature Reportで設定通信。
- [x] GP5の物理許可と全キー解放時のみ設定書き込み。起動時押下を許可扱いしない。FIDO処理中も拒否する。
- [x] モックUSB、異常長、拒否、再接続、上流置換fixtureをローカル試験。GCC/Clang ASan/UBSan CTest各4/4 PASS、Python fixture PASS。
- [x] ARMビルド生成成功 ([run 46597534416](https://github.com/hatolife/keycore/actions/runs/46597534416))。実機は最終段階。
- [ ] Flash永続化・GUI、USBセッションの境界と物理ゲート全体の実機確認。

GP2–4の通常キー、GP5の設定許可スイッチ、BOOTSELの認証承認。GP5は20ms安定解放後の20ms安定押下を要求し、押している間だけ許可する。設定変更はRAMのみ。認証情報へのコマンドなし。設定HIDは usage page 0xff44, usage 1, Feature Report ID 0, payload 16 bytes。

統合版 SHA256: 86d5915fed49986d5c3ad6c74d75198f6746f5ea738c54ce2aa380083b86e817。artifact upload は省略、実機未確認。

## 残作業の分離（2026-12-03）

0049のSET_REPORT完了証拠を既存Pico設定経路に接続し、模擬試験・ARM生成する作業は本チケットで継続。実機は [0069](0069-configuration-hardware.md)、Flashは0015。

## Pico実験保存版のSET完了証拠接続（2026-12-03）

実験保存版（書込みなし・あり）でSET_REPORTの16 bytes受信とStatus ACKの証拠を一度だけ消費し、割込み停止中に検査・設定処理を行う。証拠不一致は設定トランザクション・保存予約・物理許可を失効させる。旧通常版の通信仕様は維持。模擬試験は不完全・異常長のSET、旧設定読み戻し、証拠なし保存予約、正常な保存・排他・電源断相当ケースを含み、通常/GCC/Clang ASan・UBSanでcomposite/pico_save各3/3成功。ARM生成・実機でのUSB境界検証は残る。

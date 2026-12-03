# 設定プロトコル v1 (試作)

認証用CTAP HIDとは独立した設定モジュール。秘密鍵、PIN、認証ストレージの操作は定義しない。試作のintegratedでは専用USB HIDへ接続する。

16バイト固定長、整数はリトルエンディアン。

| オフセット | 内容 |
|---|---|
| 0 | バージョン 1 |
| 1 | 操作: Info=1, Get=2, Set=3 |
| 2 | 要求ID（応答でエコー） |
| 3 | 要求0、応答ステータス |
| 4–5 | キーID、Info応答ではキー数 |
| 6 | レイヤーID、Info応答ではレイヤー数 |
| 7 | 予約0 |
| 8–11 | usage, modifiers, hold layer, flags (dual=1, transparent=2)。Info応答は8=書き込み許可、9=入力停止 |
| 12–15 | 予約0 |

Info要求は4–11を0、Get要求は8–11を0とする。Setはボード側が許可かつ入力停止と判断した場合だけ受け付ける。要求パケットには許可ビットを設けない。

応答ステータス: 0=OK, 1=version, 2=invalid, 3=unsupported, 4=denied, 5=busy。

保存形式: KCKM magic (4バイト), version (1), layers (1), keys (2), board ID (4), 4バイト×全キー×全レイヤー, CRC32 (4)。CRCは破損検出のみ、認証ではない。異なるボード/サイズ/版・不正なアクションを拒否し、全件検査後に適用する。Flashアドレス・排他・電源断耐性は未実装。USBのSetはRAM上のキーマップのみ変更する。

## USBトランスポート（試作）

Vendor HID usage page 0xff44、usage 1。Report ID 0、16バイト Feature Report。SET_FEATUREで要求を送信し、GET_FEATUREで対応する応答を1回取得する。並列要求は不可。FIDO HID/Keyboard HIDと別インターフェース。GP5とGND間の設定許可スイッチは接続後の安定解放→安定押下を要し、押している間だけ書き込み許可。FIDO処理中・通常キー押下中・HIDキュー未送信中は拒否。USBの実機相互運用とセッション境界は未確認。

## 任意の永続化拡張

明示実験版のop9は保存予約、op10は結果照会。byte4–7はボードID、8–11は0以外の単調増加要求番号、12–15は要求時0。応答byte12は0 Idle、1 Pending、2 Saved、3 Unchanged、4 Denied、5 Busy、6 Expired、7 Conflict、8 Invalid、9 StorageError、10 CommitUncertain（コミットマーカーの書込み後の異常など、永続化結果を断定できない）。byte3=0やPendingだけでは永続化成功ではない。通常版では未対応。PC側SaveWorkflowは明示予約を一回だけ行い、同一SaveClientの保留状態だけを照会する。通信失敗や結果不明時は再送しない。分割保存の試作では、同じ予約のPending応答の実USB転送完了を1回消費するごとに、準備・消去・1ページ書込み・コミットのいずれか1段階だけを進める。結果照会op10もPendingのときは次段階の実行契機になるため、単なる読取りではない。各段階で物理許可・入力停止・USB世代・Flash排他を再検査する。通常版とPico同期版は既存の動作を維持する。SS44実Flash書込みは未接続。RAM試験適用とは別操作であり、照会停止は装置側の予約取消ではない。保存済み応答は再起動後の復元試験の代わりにはならない。実HID接続の排他的所有・接続世代管理は上位層が保証する。

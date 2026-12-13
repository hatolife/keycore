# RP2350ss Astra A2 / FG 16 mm

[KiCadプロジェクト](rp2350ss-fg-16mm-slim3-fit.kicad_pro) · [回路図](rp2350ss-fg-16mm-slim3-fit.kicad_sch) · [PCB](rp2350ss-fg-16mm-slim3-fit.kicad_pcb) · [全4層SVG](RP2350ss-A2-16mm-all-copper-45deg.svg)

[日本語注釈付き回路図（KiCad）](annotated/rp2350ss-fg16-annotated.kicad_pro) · [高解像度PNG](annotated/rp2350ss-fg16-annotated.png)

**全長版は初回試作用のデータを作成済み。JLCPCBのCAM・PCBA承認と実機検証は未実施。**
[発注前の確認・製造指定](manufacturing/ORDER-NOTES.md) · [公式回路を参照した電気レビュー](manufacturing/ELECTRICAL-REVIEW.md)

- 16.00 × 48.40 mm、1.6 mm・4層、JLC04161H-3313想定。ヘッダ列間14.00 mm、ピッチ2.54 mm、1.0 mmの丸穴32個と1.35×1.60 mmのランド。J2/J3のピン順は維持。
- FGのUSB-Cは4層キープアウトを維持。切り欠き幅9.20 mm、中央深さ6.50 mm、両角R0.40 mm（最大深さ6.90 mm）。USB VBUSのビアをJ1のペースト開口から離し、CC2のR2を右側へ移した。JLCPCBはこのFGをWave Soldering品と分類。初回はJ1手付け版BOM/CPLを推奨する。
- RP2350公式の電源レイアウトに合わせ、L1／VREG_LXの下3層から銅を排除。GP29は迂回、C6はGNDビアを独立、L1のドットはUSB側の1番ランド。X1直下の内層信号を迂回し、GND帰路を補強。
- GP3とJ2.5めっき穴間を約0.29→0.32 mmに改善。RP2350Aの8隅ランドは大きさを維持して角だけ丸め、対角ランド間隔を確保。ヘッダライブラリを実寸に同期。全配線の直線区間を45°刻みで確認。
- 試作BOMはD2/C20/C21を未実装。D2の3.3 V電源余裕、SE051のDPD専用資料・復帰確認は別途。C19は実装。残るパッド内ビアに対応するため、Ø0.20 mmのビアは充填・銅キャップが必須（標準のテント処理ではない）。
- 全長版はKiCad 10.0.8の追加製造ルール付きDRC・未接続・回路図不一致・ERCがすべて0。回路図の75ネット・254端子接続は旧版と同じ。

- 全長版の裏面最下部中央に `rp2350ss` / `20261213` の2行のシルクを追加。短縮版には残らない。

## 33.13 mm短縮オプション

旧切断候補35.67 mmから1ピッチ上げた33.13 mmを維持。C23ランドの切断端距離を0.22→0.33 mmに改善。別に作成した短縮PCBはDRC・未接続0、26穴・GPIO 21本。最も近い配線は切断端から約0.305 mm（SE_VCC）。これは切断公差や手加工の安全性を保証しない。GP11–14、外部SWD、BOOTSEL、リセット等がなくなるため、初回は全長版で検証する。User.Drawingsの候補線は全長版のGerber外形に含まれない。

[14.8 mm版](../14.8mm/README.md) · [圧縮時の比較図（履歴）](RP2350ss-A2-16mm-compact-comparison.svg)

**FG16は発注停止。** [J1の部品図と実装位置の不一致](../../../../docs/fg16-j1.md)により、図面どおりの部品ではUSBのD+とD−が同じ配線に入ります。単体の導通確認と設計の照合まで、以下のデータで発注・実装・通電しないでください。

> **旧版用。** 以下は旧PCB a9a941a の充填指定です。現行の単品（充填・銅キャップなし）は [single-cam](single-cam/) を使ってください。旧版のSE051向け指定は現行U3に適用しません。

# RP2350ss A2 16 mm — 初回試作・製造確認用

**この一式は基板データの検証済み候補です。発注済み・JLCPCB承認済み・実機合格ではありません。** 初回は切断しない全長版（16.00 × 40.78 mm）を推奨。短縮版には外部デバッグ・リセット・BOOTSELがないため、別評価とする。

GerberはPCB blob `a9a941afe2b2c492fad622bb6def7800ff0e0b0f` に対応するものを使用する。48.40 mm版のGerberと部品座標は使用しない。必ず40.78 mm・4層配線レビュー後の版の同じセットを使用する。 試作キット内の同じ版のCPL・VIA-FILL.csvを使用する。

## Fab notes (English, for the engineering review)
- 4-layer rigid FR-4, 1.60 mm nominal finished board, green mask, 1 oz outer / 0.5 oz inner copper, ENIG preferred. Use the JLC04161H-3313 stack-up (.0994 mm dielectric between outer and adjacent inner copper, 1.265 mm core dielectric) or confirm any proposed substitution. This request does not assert verified controlled impedance.
- All **Ø0.20 mm through vias only**: plated, filled, planarized and copper-capped, IPC-4761 Type VII, nonconductive epoxy. There are 128, listed by X/Y in [VIA-FILL.csv](VIA-FILL.csv). Coordinates use the Gerber/Excellon origin and Y convention. The current layout includes 2 vias whose drill crosses a top SMT paste aperture in the KiCad geometry check: ordinary tenting or solder-mask plugging is insufficient. **Do not fill** the 32 Ø1.00 mm through holes or the four 0.60-mm-wide plated shell slots. Confirm production files before manufacturing.
- CNC route Edge.Cuts. USB-C recess: width 9.20 mm, central depth 6.50 mm, two R0.40 corner reliefs, max depth 6.90 mm. Keep the slots plated and route the recess (no V-score). Confirm the 0.8 mm routing tool / R0.40 relief and actual FG housing fit. No edge plating. The top is the only assembly side.

## 発注前チェック
1. `RP2350ss-FG16-Gerber-40.78mm-5V-inner.zip` は全長版用。JLCPCBプレビューで外形16.00×40.78、4銅層、PTHスロット4、線や穴のレイヤーずれがないことを確認。0.20 mmビアへの樹脂充填・銅キャップは標準のテント処理と別の有償工程。JLCPCBに処理対象、積層、R0.40、パネルの可否を確認してから発注する。標準CNC外形は公称±0.2 mmなので実物嵌合は試作で確認する。
2. PCBAは `BOM-hand-J1.csv` と `CPL-hand-J1.csv` の組（49点）を先に検討し、**J1は後付け**。FGはJLCPCBの部品ページ上でWave Soldering扱い。JLCPCBがこの組合せでコネクタの整合・治具・実装を承認した場合のみ、`wave-J1` の組（50点）を使う。J1の位置は機械原点から奥へ3.25 mm寄せた筐体中心概算。自動割当の回転を信用せず、J1、L1、D1、U1/U2/U3/U4/U5、X1をプレビューで確認。L1のドットは1V1パッド1側（USB側）、D1のバーは5V_SYSパッド1側。
3. 片面Economicの寸法下限には適合するが、指定積層・穴充填・部品端距離が同時に選択できるかは未確認。実装のガイドレールはメーカー判断。Standardが必要ならメーカー対応の下限70×70 mmを満たすパネルで、5 mmの工程レールと治具穴・フィデューシャルを使う。部品本体2.5 mmの端距離はFGのような端部品を含め、治具込みで要確認。PCBAサービス条件を満たせない場合はベア基板＋別実装を選ぶ。
4. 初回BOMは **D2、C20、C21を未実装**。D2は3.3 V給電の余裕が不足し保証範囲を下回り得るため別評価。C20/C21はSE051のDPD有効時を想定し暫定未実装、C19は実装する。AN12730の個別確認後に最終確定。J2/J3は手はんだ。部品番号は照合したカタログ項目であり、在庫確約ではない。C4/C5/C6/C18のDCバイアス時容量、部品供給と実装回転を発注前に再確認。
5. 初回通電は電流制限を使い、5V_SYS / 3V3 / 1V1、USB表裏での列挙・BOOTSEL、外部Flash起動、保持GPIO、SE051/I²C・DPDを検証。J3.1の5V_SYS（In2.Cu、最細部0.11 mm）は許容電流未確認、外部負荷の給電用として未承認。J1固定穴付近の間隔は公称で設計下限に近いためCAMで確認する。量産は初回実機確認後。

根拠: [JLCPCB基板能力](https://jlcpcb.com/capabilities/pcb-capabilities) / [PCBA能力](https://jlcpcb.com/capabilities/pcb-assembly-capabilities) / [積層](https://jlcpcb.com/impedance) / [ビア工程](https://jlcpcb.com/help/article/pcb-via-covering) / [FG部品](https://jlcpcb.com/partdetail/FG-FG_ST_C_16P_L6_50_0T16/C51911911) / [FG図面](https://atta.szlcsc.com/upload/public/pdf/source/20250912/7AB85CC5988E74CC2BF1003D4641949C.pdf#page=1)。

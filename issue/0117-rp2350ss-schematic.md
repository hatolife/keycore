# 0117 RP2350ss 回路図（部品間を配線でつないだ図）の作成

親: [0115 RP2350ss 製造前の回路・基板信頼性改善](0115-rp2350ss-preproduction-reliability.md)

状態: 作業中
進捗: FG16のJ1は回路図・PCBが一致しても部品図と端子位置が不一致。発注停止、再設計と照合を継続。

## 2026-12-30 現行部品の端子照合

[10部品130端子の表と試験](../docs/fg16-pins.md)。正本、注釈、短縮案2種の論理端子を照合。基板3種とライブラリのJ1は図面上の端子順に不適合。14件の異常検査、全長版の単品2種とSSS44、短縮案2種の再生成・ERC・DRC・CAM回帰を実施。旧版のSE051C2・TYPE-C-31-M-12を現行のSE050C1・C51911911の結果で合格扱いにはしない。

## 2026-12-30 FG16のJ1と製造停止

[図面とランドの座標照合](../docs/fg16-j1.md)で、現行の全長版・短縮評価案のJ1に不一致を検出。図面どおりならA6とA7が同一ネット、B6とB7も同一ネット。CC1が開放されSBU2には抵抗が付く。両面の挿入に影響。製造ファイルは変更せず、実物の確認は0121に集約した。

## 2026-12-30 電源配置の比較

[FG16-33-REGの回路図、比較図と検査](../docs/fg16-regulator.md)。C5をC4に寄せ、電源GNDは隣接2ビア、C6は別経路、C5からFBは表面直結。L1の印は左下に変更し評価用回路図に明記。LX直下3層の銅箔との重なりを解消。KiCad 10.0.9でERC・DRC・未接続・回路図不一致各0件、Gerberは2解像度で分断・短絡なし。異常10条件を検出。初回短縮案と全長版の回帰を実施。原本不変、切断不可。LX延長、実効容量・製造条件と信号品質は未解決。採否・発注・実機判定は行っていない。

## 2026-12-30 33.13 mmの別製造案

[評価記録・回路図とPCBの生成・裏面図](../docs/fg16-short.md)。全長版の切断を避ける独立の設計案。現用の回路図、PCB、製造セットは変更していない。54部品・74ネット・236端子、111ビア、裏面にSWD・RUN・BOOTSELの4端子。KiCad 10.0.9でERC・DRC・未接続・回路図不一致は各0。Gerberの2解像度で分断と短絡は検出なし。原本の全長版回帰と短縮案の異常7条件も確認。実装・公差・復旧は未確認。採用や製造は未決定。

## 2026-12-30 現行16 mm版

[FG16正本](../hardware/rp2350ss/16mm/README.md)と[注釈付きコピー](../hardware/rp2350ss/16mm/annotated/README.md)をKiCad 10.0.9で検査。部品61、75ネット・254端子、両方のERCは現行ルールで0。U3はSE050C1HQ1/Z01SCZ。現在の[SSS44](../hardware/sss44/README.md)はJ2.13（GP10）が左右通信、J3.2（GP29）はCOL4。旧案のGP29 SPLIT注記を訂正し、注釈付き回路図・SVG・PNGを再生成した。PCB、部品、ネット、製造用データは不変。SSS44も50部品、51ネット・126端子、標準ライブラリを含めてERC、DRC、未接続、回路図不一致は各0。実装・切断と動作は未検証（0121・0123）。下記旧案の試験記録とは区別する。

## 目的・対象

2026-12-10 利用者指摘。RP2350ssの回路図が部品表とネットリスト（端子↔ネット名の対応表）だけで、部品同士が配線でつながって見えず分かりにくい。部品を回路記号で描き、部品間を配線・電源記号・ネットタグでつないだ図に改める。

- 入力: [端子接続案](https://github.com/hatolife/keycore/blob/bb42b77a22383e847f383e4c821e95b956e760f5/hardware/rp2350ss-legacy/pin-netlist-rgb-draft.txt)（65部品・262端子・61ネット・NC 16）と[暫定BOM](https://github.com/hatolife/keycore/blob/bb42b77a22383e847f383e4c821e95b956e760f5/hardware/rp2350ss-legacy/bom-14.8-rgb-draft.csv)。回路自体は変更しない。
- 出力: [回路図6シート](https://github.com/hatolife/keycore/blob/bb42b77a22383e847f383e4c821e95b956e760f5/hardware/rp2350ss-legacy/schematic/README.md)。生成は [generate.py](https://github.com/hatolife/keycore/blob/bb42b77a22383e847f383e4c821e95b956e760f5/hardware/rp2350ss-legacy/schematic/generate.py)。

## 完了条件

- [x] 全65部品・262端子を記号で描き、部品間を配線で接続（USB-C/電源、MCU電源、MCUコア、QSPI、GPIO/コネクタ/LED、SE）。
- [x] 描いた配線・電源記号・ネットタグだけから接続を再構成し、端子接続案と突合する検証を実装（分断・混入・NC誤接続・ネット名不一致・未配置を検出）。
- [x] 検証が不具合を検出できることを、配線削除・ネット名誤記・NC接続・短絡・電源記号削除・余分な部品・内部結線宣言除去の7件の意図的な改変で確認。
- [x] README・設計記録からの参照。
- [x] KiCad回路図(.kicad_sch)化（schematic/kicad_sch.py、kicad-cliのネットリストで照合合格）。
- [x] 現行のKiCad回路図は10.0.9でERCを実施。旧案のKiCad 7.0.11では未実施。
- [ ] RP2350A・SE051C2・USBLC6-2SC6・W25Q128JV・WS2812B-2020-V6・TYPE-C-31-M-12の端子名をメーカー資料と照合（下記）。
- [ ] 0115の電源・SE DPD等の回路変更が確定した時点での図の更新。

## 作業内容・結果

- シート構成: 1 USB-C・ESD・5V/3V3電源 / 2 RP2350A電源(U1B)・DC-DC・バイパス / 3 RP2350Aコア(U1C)・水晶・リセット・SWD・USB / 4 QSPIフラッシュ・BOOTSEL(U1D) / 5 GPIO(U1A)・J2/J3・TRRS・RGB LED / 6 SE(U3)。
- U1は機能別に4ユニット（A: GPIO、B: 電源、C: コア、D: QSPI）で描き、各端子は1回だけ登場する。
- 接続の書き方: 近い部品同士は配線で直結。電源・GNDは電源記号。シート間とUSB等の長い経路はネットタグ（同名で接続）。
- USBLC6-2SC6(U5)はデータシートの内部結線（1-6, 3-4）に従い、USB差動線をU5に貫通させて描いた。検証側で内部結線を宣言している。ネットリスト案は同一ネットとしているが、PCB上で外部銅箔により橋渡しする必要はない（0116の記録と整合）。
- 検証結果: `python3 hardware/rp2350ss-legacy/schematic/generate.py` で 部品65／端子262／ネット61／NC16、接続検証合格（[結果JSON](https://github.com/hatolife/keycore/blob/bb42b77a22383e847f383e4c821e95b956e760f5/hardware/rp2350ss-legacy/schematic/connectivity-report.json)）。

## 残課題・注意

- U1(RP2350A)の電源端子名（IOVDD/DVDD/ADC_AVDD/USB_OTP_VDD/QSPI_IOVDD/VREG_*）、SE(U3)の端子名、U2のIO名は記憶に基づく暫定表記。ネット接続自体はネットリスト案によるが、端子名は公式資料との照合が必要。
- 本図は端子接続案の可視化であり、回路の妥当性（電源・USB・水晶負荷容量・I2Cプルアップ値など）の承認ではない。0115の検討結果は反映していない。
- PCB（[RP2350ss-14.8-rgb.kicad_pcb](https://github.com/hatolife/keycore/blob/bb42b77a22383e847f383e4c821e95b956e760f5/hardware/rp2350ss-legacy/RP2350ss-14.8-rgb.kicad_pcb)）との自動突合は未実施。2026-12-12に0116-187の基板と一度手動で突合し、基板上の47部品の全パッドのネットが一致した（切断領域・ピンヘッダの18部品は基板に無い）。
- 実機・KiCad ERCは未実施。製造不可。
- 2026-12-12: KiCad 7形式の回路図を追加（`hardware/rp2350ss-legacy/schematic/kicad_sch.py`→`schematic/kicad/`）。generate.pyのSVGの端子座標・配線・タグ・NCマークを流用し、ネットタグはグローバルラベル、タグの無い接続群はローカルラベル、U1は4ユニット。`kicad-cli sch export netlist`の出力を端子接続案と突き合わせ、60ネット・NC16端子とも一致。配線削除・タグ名誤りの改変で不合格になることを確認。記号は簡易な箱で端子名・端子種別（passive）・標準記号・フットプリントは未設定。ERCはkicad-cli 7に無く未実施。
- 2026-12-12: 0116 P22に合わせ、D2.4・C25.1を5V_SYSから3V3へ変更（シート5の電源記号）。SVG接続検証・KiCadネットリスト照合とも合格。
- 2026-12-12 0116 P24に合わせてTRRS（J4・JP1・R8・TP6）とTP8を回路図から削除。60部品・252端子・58ネット、接続検証とKiCadネットリスト照合は合格。
  - 2026-12-13: J3の端子割当を上から降順GP29…GP14（6:GP24 7:GP23 8:GP22 9:GP19 10:GP18 11:GP16 12:GP15 13:GP14）に変更（0116-201、利用者許可）。generate.py再生成: 60部品・252端子・58ネット、接続検証合格、KiCadネットリスト照合合格。

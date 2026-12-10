# 0117 RP2350ss 回路図（部品間を配線でつないだ図）の作成

親: [0115 RP2350ss 製造前の回路・基板信頼性改善](0115-rp2350ss-preproduction-reliability.md)

状態: 作業中
進捗: 6シートの配線図SVGと接続検証を作成し、現行RGB端子接続案と全端子・全ネットで一致。KiCad回路図(.kicad_sch)化、メーカー資料との端子名照合、ERCは未完了。

## 目的・対象

2026-12-10 利用者指摘。RP2350ssの回路図が部品表とネットリスト（端子↔ネット名の対応表）だけで、部品同士が配線でつながって見えず分かりにくい。部品を回路記号で描き、部品間を配線・電源記号・ネットタグでつないだ図に改める。

- 入力: [端子接続案](../hardware/rp2350ss/pin-netlist-rgb-draft.txt)（65部品・262端子・61ネット・NC 16）と[暫定BOM](../hardware/rp2350ss/bom-14.8-rgb-draft.csv)。回路自体は変更しない。
- 出力: [回路図6シート](../hardware/rp2350ss/schematic/README.md)。生成は [generate.py](../hardware/rp2350ss/schematic/generate.py)。

## 完了条件

- [x] 全65部品・262端子を記号で描き、部品間を配線で接続（USB-C/電源、MCU電源、MCUコア、QSPI、GPIO/コネクタ/LED、SE）。
- [x] 描いた配線・電源記号・ネットタグだけから接続を再構成し、端子接続案と突合する検証を実装（分断・混入・NC誤接続・ネット名不一致・未配置を検出）。
- [x] 検証が不具合を検出できることを、配線削除・ネット名誤記・NC接続・短絡・電源記号削除・余分な部品・内部結線宣言除去の7件の意図的な改変で確認。
- [x] README・設計記録からの参照。
- [ ] KiCad回路図(.kicad_sch)化とKiCad ERC。KiCad未実行のため未実施。
- [ ] RP2350A・SE051C2・USBLC6-2SC6・W25Q128JV・WS2812B-2020-V6・TYPE-C-31-M-12の端子名をメーカー資料と照合（下記）。
- [ ] 0115の電源・SE DPD等の回路変更が確定した時点での図の更新。

## 作業内容・結果

- シート構成: 1 USB-C・ESD・5V/3V3電源 / 2 RP2350A電源(U1B)・DC-DC・バイパス / 3 RP2350Aコア(U1C)・水晶・リセット・SWD・USB / 4 QSPIフラッシュ・BOOTSEL(U1D) / 5 GPIO(U1A)・J2/J3・TRRS・RGB LED / 6 SE(U3)。
- U1は機能別に4ユニット（A: GPIO、B: 電源、C: コア、D: QSPI）で描き、各端子は1回だけ登場する。
- 接続の書き方: 近い部品同士は配線で直結。電源・GNDは電源記号。シート間とUSB等の長い経路はネットタグ（同名で接続）。
- USBLC6-2SC6(U5)はデータシートの内部結線（1-6, 3-4）に従い、USB差動線をU5に貫通させて描いた。検証側で内部結線を宣言している。ネットリスト案は同一ネットとしているが、PCB上で外部銅箔により橋渡しする必要はない（0116の記録と整合）。
- 検証結果: `python3 hardware/rp2350ss/schematic/generate.py` で 部品65／端子262／ネット61／NC16、接続検証合格（[結果JSON](../hardware/rp2350ss/schematic/connectivity-report.json)）。

## 残課題・注意

- U1(RP2350A)の電源端子名（IOVDD/DVDD/ADC_AVDD/USB_OTP_VDD/QSPI_IOVDD/VREG_*）、SE(U3)の端子名、U2のIO名は記憶に基づく暫定表記。ネット接続自体はネットリスト案によるが、端子名は公式資料との照合が必要。
- 本図は端子接続案の可視化であり、回路の妥当性（電源・USB・水晶負荷容量・I2Cプルアップ値など）の承認ではない。0115の検討結果は反映していない。
- PCB（[RP2350ss-14.8-rgb.kicad_pcb](../hardware/rp2350ss/RP2350ss-14.8-rgb.kicad_pcb)）との自動突合は未実施。両者は同じネットリスト案に由来する。
- 実機・KiCad ERCは未実施。製造不可。

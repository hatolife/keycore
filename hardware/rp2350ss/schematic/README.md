# RP2350ss 回路図（配線図）

2026-12-10。設計レビュー用・製造不可。[端子接続案](../pin-netlist-rgb-draft.txt)と[暫定BOM](../bom-14.8-rgb-draft.csv)から、部品間を配線でつないだ回路図を生成する。チケットは [0117](../../../issue/0117-rp2350ss-schematic.md)。

読み方: 緑の線が配線、黒点が分岐、赤い記号が部品、赤の電源記号（3V3・5V_SYS・1V1・GND など）とタグ形の緑枠（SE_SDA など）は同名どうしが接続されることを示す。青い×は未接続端子。タグの横の「→ シートN」が行き先。

| シート | 内容 |
|---|---|
| [1 USB-C・電源](sheet1-usb-power.svg) | J1、U5（ESD）、D1、U4（3.3V LDO）、CC抵抗、VBUS分圧 |
| [2 MCU電源](sheet2-mcu-power.svg) | U1B、L1、R5/C6、3V3/1V1バイパス |
| [3 MCUコア](sheet3-mcu-core.svg) | U1C、X1水晶、リセットSW2、SWDテストパッド、USBシリーズ抵抗R3/R4 |
| [4 QSPI・BOOTSEL](sheet4-qspi-flash.svg) | U1D、U2フラッシュ、SW1/R7 |
| [5 GPIO・コネクタ・LED](sheet5-gpio-io.svg) | U1A、J2/J3、TRRS J4/JP1/R8、RGB LED D2 |
| [6 セキュアエレメント](sheet6-secure-element.svg) | U3、I2Cプルアップ、バイパス |

[全6シートを1枚にまとめたSVG（拡大表示）](rp2350ss-schematic-all.svg)

![RP2350ss 回路図 全6シート](rp2350ss-schematic-all.svg)

## 再生成と検証

```sh
python3 hardware/rp2350ss/schematic/generate.py
```

SVG6枚、全シート統合の[rp2350ss-schematic-all.svg](rp2350ss-schematic-all.svg)と[connectivity-report.json](connectivity-report.json)を出力する。生成時に、描いた配線・電源記号・ネットタグだけから接続を再構成し、端子接続案と突き合わせる。次を検出して終了コード1で終わる。

- 未配置・二重配置の端子、ネットの分断・混入、ネット名の不一致、異名ネットの短絡
- NC端子が他と接続されている、またはNCマークが無い

現行: 部品65、端子262、ネット60（GND含む）、NC16で合格。検証自体の動作は、配線削除・ネット名誤記・NC接続・短絡・電源記号削除・余分な部品・内部結線宣言除去の7種の改変で不合格になることを確認済み。

## KiCad回路図

```sh
python3 hardware/rp2350ss/schematic/kicad_sch.py
```

[kicad/](kicad/)にKiCad 7形式の階層回路図（最上位[rp2350ss.kicad_sch](kicad/rp2350ss.kicad_sch)と6枚のシート、[rp2350ss.kicad_pro](kicad/rp2350ss.kicad_pro)）を出力する。generate.pyのSVGと同じ端子座標・配線・ネットタグ・NCマークを使う（SVGの1単位＝0.254 mm、A3）。ネットタグはグローバルラベル、タグの無い接続群は端子の接続点にローカルラベルを付ける。U1はシート2〜5の4ユニットの記号。再生成しても同じ内容になる（UUIDは固定の名前空間から作る）。

生成後に`kicad-cli sch export netlist`でネットリストを出力し、端子接続案と突き合わせる。現行: ネット60、NC16端子とも一致して合格。同じシートで同名ネットが名前だけで複数群に分かれる場合（配線漏れの疑い）も不合格にする（U5の内部結線は除外）。配線1本の削除、ネットタグ名の誤りの2種の改変で不合格になることを確認済み。

制限:

- 部品記号は端子位置から作った簡易な箱で、端子名は空、端子の電気的種別はすべてpassive。KiCadの標準記号・フットプリント割当ては無い。
- SVGの注記・ブロック枠・部品記号の形（抵抗・コンデンサ等）は移していない。読むときはSVGを併用する。
- KiCad 7.0.11のkicad-cliにはERCが無く、ERCは未実行（端子種別がpassiveのため、実行しても電源駆動の検査は意味を持たない）。

## 注意

- USBLC6-2SC6（U5）の1-6、3-4はデータシート上の内部結線で、USB差動線を貫通させて描く。検証側にも同じ内部結線を宣言している。
- RP2350A等の端子名は暫定表記。ネット接続はネットリスト案に基づくが、公式資料との照合は未完了。
- KiCad ERCは未実施。PCBとの突合は2026-12-12に0116-187の基板で一度だけ手動実施（PCBに載る47部品の全パッドのネットが一致、切断領域とピンヘッダの18部品は基板に無い）。自動化はしていない。

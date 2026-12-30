# FG16の部品別端子検査

**[J1の接続が部品図と一致しないため発注停止](fg16-j1.md)。** FG16の正本と注釈付き回路図、初回短縮案、電源再配置案の論理端子は下表と一致した。基板・ライブラリ側の位置も調べるとJ1で不一致を検出した。回路図のネット表とDRCだけでは発見できない。

[検査コード](../scripts/check_fg16_pins.py)は図面を基に別途記述した表を使う。KiCadの部品名、シンボルの端子名、XMLの接続点に付いた機能名、ネット、NCの明示と単独性を検査する。部品面のパッド中心を部品の配置角だけ逆回転して、端子番号、部品内の順序と設計座標をライブラリと基板の双方で照合する。電気端子は計130。合体したUSB電源端子は1ランドを1として数え、シェル4本を含む。ペーストのみの無番号開口は除く。

| 部品 | 端子数 | 図面・仕様と、FG16で使う名前や接続 |
|---|---:|---|
| U1 RP2350A-A4 | 61 | [RP2350 §1.2.1.1 図2](https://datasheets.raspberrypi.com/rp2350/rp2350-datasheet.pdf)。QFN-60と中央のGND。GPIO26〜29はADC0〜3の兼用。DVDDは6・23・39、VREGの46〜50、USBの51〜53、QSPIの54〜60を照合。全長版のGP11〜14は短縮案で個別NC。 |
| U2 W25Q128JVPIQ | 9 | [Winbond Rev. I §§3.2–3.3、10.3](https://www.winbond.com/resource-files/W25Q128JV%20RevI%2008232021%20Plus.pdf)。WSON 6×5。1は/CS、2・3・5・7はIO1・2・0・3。中央9は内部未接続でGND可。露出ビアを置かない条件はマスクと実装公差も含めて確認する。 |
| U3 SE050C1HQ1/Z01SCZ | 21 | [SE050 Rev. 3.9 図4・表5](https://www.nxp.com/docs/en/data-sheet/SE050.pdf?pspll=1#page=11)。HX2QFN20の1・17は未使用アンテナ、14は未使用RST_NでいずれもGND。9・10・11はSDA・SCL・ENA。12はVIN、15と18を直結してDPDを使用。IO1、CLK、IO2は各NC。中央21は内部未接続で接地を推奨。旧SE051C2の判定には流用しない。 |
| U4 AP2112K-3.3 | 5 | [Diodes SOT25、1ページ](https://www.diodes.com/datasheet/download/AP2112.pdf)。IN・GND・EN・NC・OUT。INとENは5V_SYS、OUTは3V3。 |
| U5 USBLC6-2SC6 | 6 | [ST、部品面の機能図](https://www.st.com/resource/en/datasheet/usblc6-2.pdf)。1と6がD+、3と4がD−、2はGND、5はUSB_VBUS。 |
| D1 PMEG2010ER | 2 | [Nexperia 表2](https://assets.nexperia.com/documents/data-sheet/PMEG2010ER.pdf#page=2)。記号の端子名は空欄。1が帯のKで5V_SYS、2がAでUSB_VBUS。 |
| D2 WS2812B-2020-V6 | 4 | [Worldsemi 2・3ページ](https://www.tme.com/Document/f57342b0dc3e7d573aa1f8b6b5942fcf/WS2812B-2020-V6_V1.2_EN.pdf#page=2)。DO・GND・DI・VDD。DOはDOUT、DIはDINと表記。標準セットは未実装、3.3 Vでの動作は未保証。 |
| X1 ABM8-272-T3 | 4 | [Abracon 部品面図](https://abracon.com/datasheets/ABM8-272-T3.pdf#page=2)。1・3はXINとXTAL_OUT、2・4はケースGND。面取りの位置だけで向きを決めない。 |
| L1 AOTA-B201610S3R3-101-T | 2 | [Abracon 指定品](https://abracon.com/datasheets/AOTA-B201610S3R3-101-T.pdf)。記号の端子名は空欄。1は1V1、2はVREG_LX。[白点の向きは版別](fg16-regulator.md)。 |
| J1 C51911911 | 16 | [FGの推奨パターンと現行の全位置](fg16-j1.md)。R1・R2は各5.1 kΩ、R3・R4は各27 Ω。CCとデータの枝、U5を挟んだ両端とU1.52/51までの接続を検査。 |

## 再現

KiCad 10.0.9と同じ版のPythonモジュールを使用する。短縮案のCAM用Pythonは[こちらの手順](fg16-short.md)で準備する。生成先には存在しないディレクトリを使う。

```sh
/usr/bin/python3 scripts/check_rp2350ss_fg16.py
/usr/bin/python3 scripts/check_fg16_short.py --out build/pins-a --cam-python "$(command -v python3)"
/usr/bin/python3 scripts/check_fg16_short.py --regulator --out build/pins-b --cam-python "$(command -v python3)"
/usr/bin/python3 tests/fg16_pin_faults.py build/pins-b/fg16-33-regulator.kicad_pcb
/usr/bin/python3 scripts/check_fg16_pins.py --short build/pins-b/fg16-33-regulator.kicad_pcb
```

- 上3本は当該版の再現試験。既知の故障を `--known-j1-conflict` で明示し、特定の12ランドの順と、D+・D−、CC、SBUの不一致まで再現できたときだけ進む。標準・LED付きのBOMもJ1とR1〜R4の型番を照合する。
- [異常試験14件](../tests/fg16_pin_faults.py)は端子名、機能名、開放指定、NC共用、同じネットの同時変更、中央パッド欠落、余分な枝、抵抗値、基板側だけの接続変更、ICのランド移動、長穴、ランドずれ、ライブラリとの不一致と既知故障の取り違えを検査する。
- **最後は図面への適合検査。現行の3版はいずれも不適合で終了値1。** 設計座標は量産公差やパッド寸法の適正を証明しない。実物、はんだ、組立向き、電源、信号品質と実機動作の確認は別に必要である。

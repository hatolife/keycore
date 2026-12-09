# 0115 信頼性改善記録

2026-12-09。現行14.8 mm RGB版・4層・片面実装、切断線38.21 mm、U4 AP2112K-3.3、外部GPIO割当を維持。製造不可。

## 公式資料と変更

- [RP2350 Datasheet](https://datasheets.raspberrypi.com/rp2350/rp2350-datasheet.pdf) §6.3.8.1 Fig.23/24、[Hardware design](https://datasheets.raspberrypi.com/rp2350/hardware-design-with-rp2350.pdf) §2.1、§4。LXを表層に限定し、L1直下・LXランドおよび配線直下を局所銅箔禁止領域にする。C18はDVDD pin23用公称4.7 µFへ変更。
- [Abracon L1](https://abracon.com/datasheets/AOTA-B201610S3R3-101-T.pdf) p.4。AOTA-B201610S3R3-101-Tの推奨ランドは1.0×1.6 mm、中心間隔2.0 mm。公式RP2350配置例に従いカスタムランドpin1（ドット側）を1V1、pin2をLX、角度270度とした。現行ランド0.9×1.5 mm、間隔1.64 mmは暫定。正式ランドを用いた探索では成立配置を得られず未採用。CPL原点、部品方向、正式ランド要確認。
- C18の近接案（pin23から約1.67 mm）はXIN/XOUT接続を失ったため不採用。現行位置は約4.63 mm。実効容量・近接配置・X1/USB/QSPI信号品質は未検証。
- COUTからFBへの表層接続候補、L1→C5、CIN→VIN/PGNDの局所配線を追加。ただしC5→PGNDは約6.27 mmと長く、1V1全体の分配も悪化。短い電流ループ・CFILT帰還を次に優先する。
- 切断線近傍C21.2–SW2.2に3.76 mmのGND接続候補を追加。GNDゾーンは未充填。切断後のSWD/BOOTSEL/RUN・測定端子は未追加。

| 項目 | 旧RGB | 0115変更 |
|---|---:|---:|
| LX長 mm | 4.10 | 3.45 |
| LXビア | 2 | 0 |
| 1V1配線総長 mm | 51.89 | 79.67 |
| 水晶関連3ネット総長 mm | 13.27 | 14.52 |
| 非GND完了ネット | 37/60 | 37/60 |
| 最低残接続 | 36 | 41 |
| セグメント / ビア | 1128 / 143 | 1014 / 136 |

5形状×3内層と表層1領域（表層はビア・ゾーンのみ禁止）をKiCad Rule Areaとして生成。独自幾何学検査の短絡、0.1 mm離隔違反、ビア間隔、via-in-pad、基板外銅箔、Keepout干渉は各0件。USBデータ、水晶、1V1、5V_SYS、RGB、SE I2Cの幾何学的接続を維持。3V3、USB_VBUS、CC2、QSPI_SD0/SD3、RUN等は未接続。配線数の減少は全面改善を意味しない。電源・信号品質、正式KiCad読込・ERC/DRC・充填・実機は未検証。

現行PCB/SVGは同一モデルと配線座標から生成。旧モデル・ルートを0115-baseline-*.json、探索比較を0115-*-trials.json等に保存。採用理由はLX表層化、Keepout、主要ネット維持。

## 残りの優先順

1. 正式L1ランドとC18近接、CIN/COUT/PGND/FB/AVDDループ。
2. 3V3面分配・全配線、USB差動・QSPI・X1、GND充填。
3. 切断後の復旧パッド・絶縁・必須接続。
4. [SE DPD選択案](0115-se-dpd.md)の採否、正式回路図・BOM・ERC/DRC・Gerber/CPL。
5. [初回実機検証](0115-bringup.md)。発注・実機・不可逆設定は未実施。

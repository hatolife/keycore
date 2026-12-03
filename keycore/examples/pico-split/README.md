# Pico 1単線通信試作

認証なしの独立した送受信プレビュー。master/slave UF2を生成する。既存SS44のファームウェアとは別物で、実機評価は最終段階まで行わない。

Pico 1のGP6を単線に使用する。SS44のGP29はRP2040-Zeroのピン割当であり、通常のPico 1ではVSYS測定用なので使用しない。両側のGNDを共通にする。masterはslaveのGP2の状態を基板LEDに反映する。オープンドレイン方式・38400baud・8N1は暫定。電気特性・プルアップ・ターンアラウンドの評価は未実施。

```sh
cmake -S keycore/examples/pico-split -B build/pico-split -G Ninja -DPICO_BOARD=pico
cmake --build build/pico-split
```

PICO_SDK_PATHと固定版picotoolが必要。認証、設定HID、実際のSS44マトリクスはこの試作には含めない。

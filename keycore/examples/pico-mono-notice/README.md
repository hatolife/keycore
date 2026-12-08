# 単色LED評価用Picoファームウェア（0085）

Raspberry Pi Pico（非W）のGP25を用いる独立した評価用UF2。通常の認証・SS44ファームウェアは変更しない。PushPullのON/OFFのみ対応し、輝度は0を消灯、それ以外を点灯に変換する。PWMやオープンドレインは未対応。

ボード側で専用所有ピンとマトリクス・通信・FIDO・他機能の予約ピンを定義し、実行時の競合判定を与える。未搭載・競合時は初期化しない。所有喪失後はGPIOに触らず再取得しない。GPIO操作は単一実行文脈で直列化し、他のGPIO所有者も同じ予約規則に従う必要がある。既に他機能が所有したピンは消灯のためにも書き換えない。上位通知の状態とフレームは呼出側から渡す。通知結果を物理許可・FIDO承認の証拠に使用しない。

固定依存のPico SDKとARMツールチェーンを準備して、リポジトリルートで実行する。

```sh
cmake -S keycore/examples/pico-mono-notice -B build/pico-mono-notice -G Ninja -DPICO_BOARD=pico -DPICO_SDK_PATH="$PWD/third_party/local/pico-sdk"
cmake --build build/pico-mono-notice
```

出力は build/pico-mono-notice/keycore_mono_notice.uf2。4秒ごとに設定待ち、設定中、保存待ち、保存中、結果不明、消灯、上位通知（連続点灯）の順で繰り返す。これは合成状態を用いたLED評価であり、実FIDOやUSBの統合確認ではない。実機・ARM未確認。

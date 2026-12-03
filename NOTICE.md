# ライセンスの適用範囲 / License scope

[LICENSE](LICENSE) (MIT) は、権利者が許諾できるKeyCoreの独自著作部分に適用する。[0062](issue/0062-license-choice.md) の決定に基づく。第三者の著作物、元のライセンスを持つファイル・断片、上流の改変部分をMITへ変更するものではない。

- `keyboards/ss44/default_keymap.hpp`: Copyright 2026 SS44 contributors、GPL-2.0-or-later。元の表記を保持。ライセンス本文: [GPL-2.0](LICENSES/GPL-2.0.txt)。移管元は hatolife/ss44 の 5e5829116b78734698ccb1a41c78143eaec07e7c。
- 上流パッチ適用スクリプト（prepare-firmware.py、prepare-host-emulator.py、attach-reserved-port.py、stage-tinyusb-save.py、stage-ss44-ram.py 等）と対応する試験に含まれる上流由来の断片は、元の上流ライセンスに従う。スクリプトによる改変で上流の著作権表示を取り除かない。
- 取得依存のライセンス・固定版・例外は [依存監査](docs/license-audit.md) と [upstream-lock.sh](scripts/upstream-lock.sh) を参照する。各上流のLICENSE・著作権表示を保全する。
- 統合UF2にはMITだけを表示して配布しない。上流AGPL-3.0、GPL等を含む実際の構成に応じた条件、対応ソースおよび必要な情報を用意する。最終構成の監査が完了するまで公式配布は保留する。

The MIT license applies only to original KeyCore contributions that their copyright holders may license. Third-party code, embedded upstream excerpts, and modifications of upstream works retain their applicable license terms. The integrated firmware is not MIT-only. See the per-file notices and linked audit for details. Official binary distribution remains on hold pending the final configuration-specific audit.

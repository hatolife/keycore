# 外部ライセンス本文

本文は指定コミットから取得した上流ファイルの複製。配布対象構成・ライセンスの適用範囲は [NOTICE](../NOTICE.md) と [依存監査](../docs/license-audit.md) に従う。各ファイルの個別表記を上書きしない。

| ファイル | 上流原本 | Git blob SHA |
|---|---|---|
| [AGPL-3.0.txt](AGPL-3.0.txt) | [polhenarejos/pico-fido/LICENSE](https://github.com/polhenarejos/pico-fido/blob/6ffcb81191c7f4e44337e0eaecc788ba6db03b75/LICENSE) | bae94e189e62df1b8d5bd11435d954b25bee9d7b |
| [Pico-SDK.txt](Pico-SDK.txt) | [raspberrypi/pico-sdk/LICENSE.TXT](https://github.com/raspberrypi/pico-sdk/blob/bddd20f928ce76142793bef434d4f75f4af6e433/LICENSE.TXT) | e8a64f191e984b33a796e59bafc5db67b8dc7afa |
| [Pico-SDK-printf.txt](Pico-SDK-printf.txt) | [raspberrypi/pico-sdk/src/rp2_common/pico_printf/LICENSE](https://github.com/raspberrypi/pico-sdk/blob/bddd20f928ce76142793bef434d4f75f4af6e433/src/rp2_common/pico_printf/LICENSE) | 8f7ebd0b98de3f6392a1bdf134ed066548c5b5f4 |
| [TinyUSB.txt](TinyUSB.txt) | [hathach/tinyusb/LICENSE](https://github.com/hathach/tinyusb/blob/86ad6e56c1700e85f1c5678607a762cfe3aa2f47/LICENSE) | ddd4ab410c56cc74b1d4cb71d7e3aadf0da702c5 |
| [TinyCBOR.txt](TinyCBOR.txt) | [intel/tinycbor/LICENSE](https://github.com/intel/tinycbor/blob/c0aad2fb2137a31b9845fbaae3653540c410f215/LICENSE) | 4aad977ceb5eff86d2e86b6e22c6626e27c2e388 |
| [Mbed-TLS.txt](Mbed-TLS.txt) | [Mbed-TLS/mbedtls/LICENSE](https://github.com/Mbed-TLS/mbedtls/blob/068ff080b369adfac81509f9b57b2afabaf82dc5/LICENSE) | 776ac77eaf5a0da545f95ad7386b9954378fa8ae |
| [GCC-Runtime-Library-Exception.txt](GCC-Runtime-Library-Exception.txt) | [gcc-mirror/gcc/COPYING.RUNTIME](https://github.com/gcc-mirror/gcc/blob/c891d8dc23e1a46ad9f3e757d09e57b500d40044/COPYING.RUNTIME) | e1b3c69c179dfaff5744ea4bf853e6b0d90c9ef9 |
| [GPL-3.0.txt](GPL-3.0.txt) | [gcc-mirror/gcc/COPYING3](https://github.com/gcc-mirror/gcc/blob/c891d8dc23e1a46ad9f3e757d09e57b500d40044/COPYING3) | 94a9ed024d3859793618152ea559a168bbcbb5e2 |
| [Newlib-4.4.0.txt](Newlib-4.4.0.txt) | [mirror/newlib-cygwin/COPYING.NEWLIB](https://github.com/mirror/newlib-cygwin/blob/26f7004bf73c421c3fd5e5a6ccf470d05337b435/COPYING.NEWLIB) | 176b3a4706cc99651d36b1116605747ad0a72a75 |

[GPL-2.0.txt](GPL-2.0.txt) はSS44既定配列に対応（SPDX license-list-data v3.26.0のGPL-2.0-only本文、元ファイルのGPL-2.0-or-later表記を変更しない）。picotoolのBSD本文はPico SDKと同一blob。picotoolのclipp・nlohmann_json・CMake補助スクリプトおよびMbed TLS frameworkの本文は対応固定ソースに保持する。Newlibは上流4.4.0の一覧であり、実配布時に使用したUbuntuパッケージのcopyright・適用する個別ソース通知を併せて保持する。GCCの例外は該当ファイルに例外表記がある場合のみ適用され、GCCコンパイラ自体の一般的な再配布許可ではない。Ubuntuの13.2.1ビルドについては配布時に該当ソースパッケージも保存する。

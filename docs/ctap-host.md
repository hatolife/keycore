# CTAP2 ホスト試験

公開ソースの固定版アーカイブ (0012) と Debian 13依存アーカイブ (0018) を使用する。GitHub Actionsはアーカイブ生成だけ。ZIPと内側SHA256SUMSを照合してから隔離展開する。

依存: libtss2*.deb, swtpm*.deb, libtpms*.deb, fido2 2.2.1 wheel、Python cryptography。dpkg-deb -xで専用sysrootへ展開し、システムライブラリは上書きしない。

ソースは別の作業コピーを使用し、pico-keys-sdk/src/usb/emulation/emulation.c の HID server の htonl(INADDR_ANY) を htonl(INADDR_LOOPBACK) に変更する。起動ログの 0.0.0.0 表記も 127.0.0.1 へ変更する。製品パッチではない。公開インターフェースへ待ち受けるバイナリを試験に渡さない。

```sh
# DEPS は依存アーカイブ展開ディレクトリ、SRC は上記の作業コピー。
lib="$DEPS/sysroot/usr/lib/x86_64-linux-gnu"
export LD_LIBRARY_PATH="$lib:$lib/swtpm"
export PYTHONPATH="$DEPS/python"
cmake -S "$SRC" -B build/ctap-host -G Ninja \
	-DENABLE_EMULATION=ON -DENABLE_EDDSA=OFF -DENABLE_PQC=OFF \
	-DPICOKEYS_FETCH_DEPS_ON_DEMAND=OFF -DCMAKE_BUILD_TYPE=Debug \
	-DCMAKE_C_FLAGS="-I$DEPS/sysroot/usr/include" -DCMAKE_LIBRARY_PATH="$lib"
cmake --build build/ctap-host
python3 tests/ctap_smoke.py --emulator build/ctap-host/pico_fido \
	--swtpm "$DEPS/sysroot/usr/bin/swtpm"
```

試験スクリプトは一時HOME/TPM/Flash/peer鍵を作り、127.0.0.1の固定3ポートに限定し、終了時にプロセスを停止する。既存ポート使用時は中止。上流の代替鍵へのfallback警告を失敗とする。通常のPythonで実行する（-Oは使用しない）。実アカウントの秘密情報は使用しない。

現時点の対象は上流標準構成の基本CTAP2通信のみ。物理承認、U2F、KeyCore統合版のUSB、全適合性試験は別工程。

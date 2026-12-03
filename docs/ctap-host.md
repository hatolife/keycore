# CTAP2 ホスト試験

公開ソースの固定版アーカイブ (0012) と Debian 13依存アーカイブ (0018) を使用する。GitHub Actionsはアーカイブ生成だけ。ZIPと内側SHA256SUMSを照合してから隔離展開する。

依存: libtss2*.deb, swtpm*.deb, libtpms*.deb, fido2 2.2.1 wheel、Python cryptography。dpkg-deb -xで専用sysrootへ展開し、システムライブラリは上書きしない。

`python3 scripts/prepare-host-emulator.py 原本 作業コピー` で試験用ソースを生成する。OATH/OTP無効構成では `--minimal` を付け、CMakeにも `-DENABLE_OATH_APP=OFF -DENABLE_OTP_APP=OFF` を指定する。loopback限定と、CCID無効時のホストビルド条件のみを変更する。製品パッチではない。公開インターフェースへ待ち受けるバイナリを試験に渡さない。

```sh
# DEPS は依存アーカイブ展開ディレクトリ、SRC は上記の作業コピー。
lib="$DEPS/sysroot/usr/lib/x86_64-linux-gnu"
mkdir -p "$DEPS/include" "$DEPS/runtime"
ln -sfn "$DEPS/sysroot/usr/include/tss2" "$DEPS/include/tss2"
for p in "$lib"/libtss2*.so* "$lib"/libtpms*.so* "$lib"/libjson-c.so* "$lib"/libseccomp.so* "$lib"/libgmp.so* "$lib"/libtasn1.so*; do
	[ ! -e "$p" ] || ln -sf "$p" "$DEPS/runtime/$(basename "$p")"
done
export LD_LIBRARY_PATH="$DEPS/runtime:$lib/swtpm"
export PYTHONPATH="$DEPS/python"
cmake -S "$SRC" -B build/ctap-host -G Ninja \
	-DENABLE_EMULATION=ON -DENABLE_EDDSA=OFF -DENABLE_PQC=OFF \
	-DPICOKEYS_FETCH_DEPS_ON_DEMAND=OFF -DCMAKE_BUILD_TYPE=Debug \
	-DCMAKE_C_FLAGS="-I$DEPS/include" -DCMAKE_LIBRARY_PATH="$DEPS/runtime"
cmake --build build/ctap-host
python3 tests/ctap_smoke.py --emulator build/ctap-host/pico_fido \
	--swtpm "$DEPS/sysroot/usr/bin/swtpm"
```

試験スクリプトは一時HOME/TPM/Flash/peer鍵を作り、127.0.0.1の固定3ポートに限定し、終了時にプロセスを停止する。既存ポート使用時は中止。上流の代替鍵へのfallback警告を失敗とする。通常のPythonで実行する（-Oは使用しない）。実アカウントの秘密情報は使用しない。

標準・OATH/OTP無効の両構成でPIN変更、認証情報管理、U2F登録・認証・署名、削除後の再起動を含む13検査が成功。実機物理承認、KeyCore製品パッチ全体、全適合性試験は別工程。

## 製品パッチ済み最小構成

最初に `python3 scripts/prepare-firmware.py 原本 製品コピー minimal` を実行し、次に `python3 scripts/prepare-host-emulator.py 製品コピー ホストコピー --minimal` を実行する。上記CMakeに `-DKEYCORE_ROOT="$PWD/keycore" -DFORCE_BUTTON_WAIT=ON -DDEBUG_APDU=0 -DENABLE_OATH_APP=OFF -DENABLE_OTP_APP=OFF` を追加する（リポジトリルートから実行）。上流CTestとctap_smoke.pyを実行する。

製品の物理承認関数は `PICO_FIDO_DIR=原本 python3 tests/test_product_presence.py` で別途検証する。LinuxエミュレーターのCTAP検査は物理承認・実USB・実Flashを保証しない。2026-12-03の結果は0018参照。

## 追加拒否系・転送回帰（0018）

`tests/ctap_smoke.py` に768バイトの複数フレームCTAPHID PING、MakeCredentialの不正PIN/UV認証パラメーター・重複除外、GetAssertionの不正PIN/UV認証パラメーター・別RP拒否を追加した。既存の再起動後署名検証と認証情報列挙・削除・再起動後拒否まで続けて実行する。Pythonの最適化でassertが無効になる場合は起動時に拒否する。

製品最小構成の固定版上流・製品パッチを再現したローカル試験で単体5/5、拡張シナリオ18/18成功。これはTCPによるHIDフレームエミュレーションであり、実USB複合デバイス・物理承認・製品乱数強化後の試験やCTAP適合性認証ではない。詳細は0018。


## パスキー管理の個別削除回帰（0026）

`tests/ctap_smoke.py` は2件の別RPのdiscoverable credentialを一時領域に作成し、誤PINおよびGetAssertion専用権限でのCM列挙・削除を拒否することを確認する。CM権限を取得するPython参照サービスで選択した1件を削除し、再起動後に対象が存在しないこと、残存RPを正しく列挙できること、残存鍵の署名を検証できることを確認する。Manager所有者認証と物理承認はテストダブルであり、実機の承認を証明しない。

2026-12-03、固定版上流のOATH/OTP無効ホスト構成（loopback/CCID条件以外は上流のまま）でCTest 5/5、拡張シナリオ22/22 PASS。製品パッチ最新版・USB/TLS・製品CMアダプター・実機は未検証。詳細は [0026](../issue/0026-passkey-management.md)。

## C++ Manager と実CMの結合試験（0026）

上記の隔離環境・ホストビルドを用意した後、次を実行する。静的Mbed TLSライブラリは同じホストビルドのものを使う。

```sh
PICO_FIDO_DIR="$SRC" \
PICO_FIDO_BUILD_DIR="$PWD/build/ctap-host" \
SWTPM="$DEPS/sysroot/usr/bin/swtpm" \
sh scripts/test-manager-cm-ctap.sh
```

試験用C++共有ライブラリを一時ディレクトリに構築し、Python fido2の標準CMクライアントをProviderとしてC++ HTTP交換・独立CMセッション・個別削除を検証する。2026-12-03、固定版上流のOATH/OTP無効ホスト構成で24/24 PASS。誤PIN拒否、CM取得、対象のみ削除、再送拒否、再起動後の対象不在と残存鍵署名を確認した。製品のネイティブProviderではない。所有者認証・物理承認・TLS/USB境界・ストレージ変更世代は試験用であり、製品の実装と検証は残る。実機や実アカウントには使用しない。

## ネイティブCMの隔離実験（0026）

固定版原本の作業コピーにだけ以下を適用する。通常製品の作成手順ではない。試験は上記の依存環境を用い、実機へ接続しない。試験専用PINと内部呼出しを含むため、生成バイナリは配布しない。

```sh
# ORIGINAL: 照合済み固定版原本、STAGE/SRC: 新規の作業ディレクトリ。
cp -a "$ORIGINAL" "$STAGE"
python3 scripts/prepare-manager-cm.py "$STAGE" --native
python3 scripts/prepare-host-emulator.py "$STAGE" "$SRC" --minimal
python3 tests/prepare_native_cm_pin_test.py "$SRC"
cmake -S "$SRC" -B build/ctap-native-cm -G Ninja \
    -DENABLE_EMULATION=ON -DENABLE_EDDSA=OFF -DENABLE_PQC=OFF \
    -DENABLE_OATH_APP=OFF -DENABLE_OTP_APP=OFF \
    -DPICOKEYS_FETCH_DEPS_ON_DEMAND=OFF -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_C_FLAGS="-I$DEPS/include -I$PWD/keycore/auth -I$PWD/tests" \
    -DCMAKE_LIBRARY_PATH="$DEPS/runtime"
cmake --build build/ctap-native-cm
ctest --test-dir build/ctap-native-cm --output-on-failure
python3 tests/ctap_native_cm_pin.py --emulator build/ctap-native-cm/pico_fido \
    --swtpm "$DEPS/sysroot/usr/bin/swtpm"
```

2026-12-03、同等の隔離ステージで上流5/5、ネイティブPIN/現用読取り実CTAP試験7/7 PASS。従来の標準CTAPスモーク全件の再実行ではない。現用形式の内部読取りまでで、製品Provider・削除・Secure権限・電源断・実機の検証は残る。

# KeyCore

認証機能を基本機能として備える、組み合わせ可能なキーボードファームウェアフレームワーク。

KeyCore は SS44 などの個別キーボードとは独立して開発する。個別プロジェクトは KeyCore を参照し、ボード定義と必要なモジュールを追加する。

## 現在の目標

Raspberry Pi Pico (RP2040) で Pico Fido の FIDO2/U2F 認証機能を単独で動作させる。キーボードとの統合はその後に行う。

## ビルド・試験

GitHub Actions は当面 UF2 等の生成物作成専用とする。試験はローカルで実行する。

上流の採用コミットは scripts/upstream-lock.sh に固定した。ARM GCC、CMake、Ninja を用意し、sh scripts/fetch-upstream.sh で取得する。picotool 2.1.1 も必要。

```sh
export PICO_FIDO_DIR="$PWD/third_party/local/pico-fido"
export PICO_SDK_PATH="$PWD/third_party/local/pico-sdk"
sh scripts/build-auth.sh baseline
sh scripts/build-auth.sh minimal
```

baseline は上流の標準構成、minimal は OATH/OTP を無効化する試験構成。現時点では両方とも実機向けビルド未確認。

UF2 のみ必要な場合は [Build Pico 1 UF2](https://github.com/hatolife/keycore/actions/workflows/build-uf2.yml) を手動実行する。ホスト試験は sh scripts/test-auth-host.sh をローカルで実行する（Linux の TPM2-TSS 等が必要）。

- [上流実装](docs/upstream.md)
- [設計方針](docs/architecture.md)
- [ロードマップ](docs/roadmap.md)
- [初回作業記録](issue/0001-initialize.md)

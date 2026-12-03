# 外部ボードへの認証・キーボード統合

個別キーボードはKeyCoreを固定版参照し、keycore-board.cmake を提供する。KeyCoreはFIDO/TinyUSB/設定HIDの構成を維持し、個別ボードが通常キー処理を実装する。

```cmake
function(keycore_board_attach target)
	target_sources(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/keyboard.cpp")
	target_link_libraries(${target} PRIVATE keycore::matrix keycore::split keycore::keyboard_hid keycore::mod_tap keycore::layer_tap keycore::configuration)
endfunction()
```

必要なC ABI: keycore_keyboard_task(void)、keycore_config_set(const uint8_t*,uint16_t)、keycore_config_get(uint8_t*,uint16_t)。設定書き込みを許可する物理経路が未確定なら常に拒否する。認証承認はKeyCore/Pico Fido側の物理入力に限定し、ボードの通常キーや遠隔フレームから生成しない。

```sh
export KEYCORE_BOARD_DIR=/path/to/board
export KEYCORE_PICO_BOARD=waveshare_rp2040_zero
sh scripts/build-auth.sh integrated
```

出力は build/external-waveshare_rp2040_zero-integrated。外部プロジェクトのCMakeは信頼できる作業コピーのみ指定する。通常のPico試作版との出力混在を避ける。ボードに固有のピン競合、設定許可、Flash領域は別途確認する。

外部分割ボードが対応する場合、`KEYCORE_SPLIT_RAW_EVIDENCE=1` を明示指定するとCMake変数 `KEYCORE_SPLIT_RAW_EVIDENCE=ON` が渡され、生成先に `-split-v2` を付加する。対応ボード固有のCMakeが実際のv2を選択する。標準のPicoビルドでは拒否する。SS44では通常版v1と任意の読み取り専用v2を分け、物理設定許可やFlash書込みは有効化しない。

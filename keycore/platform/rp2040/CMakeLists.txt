# Pico SDKを初期化した利用側ターゲットにPIOドライバーを接続する。
function(keycore_add_rp2040_split target)
	target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
	pico_generate_pio_header(${target} "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/half_duplex.pio")
	target_link_libraries(${target} PRIVATE hardware_pio hardware_gpio hardware_clocks)
endfunction()

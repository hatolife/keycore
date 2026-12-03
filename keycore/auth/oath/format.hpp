#pragma once
#include <cstddef>
#include <cstdint>
#include "oath_code_cleanup.hpp"
namespace keycore {
// 6/8桁の固定長コードを上位の秘密バッファへ書き込む。終端NULやEnterは付けない。
inline bool formatOathCode(std::uint32_t code,unsigned digits,std::uint8_t* out,std::size_t size){
	OathCodeCleanup cleanup(code);
	if(!out || (digits!=6 && digits!=8) || size!=digits || (digits==6 && code>=1000000) || code>=100000000){ return false; }
	for(unsigned i=digits;i>0;--i){ out[i-1]=static_cast<std::uint8_t>('0'+code%10); code/=10; }
	return true;
}
// 数字列をUSB HIDの数字キー使用量へ変換する。修飾キーやEnterは生成しない。
// キーボード配列・修飾キー・フォーカスの確認、排他、各送信前の許可検査と送信完了は上位層が行う。
inline bool oathDigitUsage(std::uint8_t digit,std::uint8_t& usage){
	if(digit<'0' || digit>'9'){ return false; }
	if(digit=='0'){ usage=0x27; }else{ usage=static_cast<std::uint8_t>(0x1e + digit-'1'); }
	return true;
}
}

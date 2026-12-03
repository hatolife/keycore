#pragma once
#include <cstdint>
#include <limits>
#include "oath_code_cleanup.hpp"
namespace keycore {
// HOTPの個別取得。認証・承認・回数制限・保存庫解除を完了した内部経路からのみ呼び出す。
// Storeは固定IDのカウンターを読み出し、advanceで旧値比較と新値の原子的永続化を行う。
// advanceは永続化が確定した場合だけtrueを返す。確定不明の場合は再読込し、巻き戻してはならない。
// Calculateは同じ固定IDとカウンターに拘束した秘密で計算する。登録・削除と取得の排他は呼出し元の責務とする。
template<class Store,class Calculate>
bool consumeHotp(Store& store,Calculate&& calculate,std::uint64_t id,std::uint32_t& code){
	if(!id){ return false; }
	std::uint64_t counter=0;
	if(!store.read(id,counter) || counter==std::numeric_limits<std::uint64_t>::max()){ return false; }
	std::uint32_t result=0; OathCodeCleanup cleanup(result);
	if(!calculate(id,counter,result)){ return false; }
	if(!store.advance(id,counter,counter+1)){ return false; }
	code=result; return true;
}
}

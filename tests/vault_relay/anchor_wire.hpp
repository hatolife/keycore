#pragma once
// 2つのアンカー用の通常側中継。サーバーのTLSやその鍵・要求の内容は扱わない。
namespace {
extern "C" Word bridge(Word slot,Word sending,Word count,Byte* buffer){
	CHECK(slot==1 || slot==2);
	if(sending){
		CHECK(count && count<=512);
		writeLine(slot==1?'X':'Y',buffer,count);
		return count;
	}
	CHECK(count && count<=126);
	const auto size=static_cast<Byte>(count);
	writeLine(slot==1?'x':'y',&size,1);
	const auto n=octet();
	CHECK(n<=count);
	for(unsigned i=0;i<n;++i){ buffer[i]=static_cast<Byte>(octet()); }
	return n;
}
}

#include "local_presence_key_capture.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
int main(){
	keycore::LocalPresenceKeyCapture capture;
	// 承認開始前に通常出力した押下の解放は奪わない。
	assert(capture.forward(true,false));
	assert(capture.forward(false,true));
	// 捕捉した押下は取消・切断・承認終了後も解放まで通常出力へ戻さない。
	assert(!capture.forward(true,true));
	assert(!capture.forward(false,false));
	assert(capture.forward(true,false));
	assert(capture.forward(false,false));
	// 承認待機中の押下と解放を共に消費する。
	assert(!capture.forward(true,true));
	assert(!capture.forward(false,true));
	assert(!capture.forward(true,true));
	assert(!capture.forward(false,false));
	assert(capture.forward(true,false));
	assert(capture.forward(false,false));
}

#pragma once
namespace keycore {
// 承認対象キーの新規押下を捕捉し、承認終了後も対応する解放まで消費する。
class LocalPresenceKeyCapture {
	bool captured_=false;
public:
	bool forward(bool down,bool waiting){
		if(!down){ if(captured_){ captured_=false; return false; } return true; }
		if(captured_ || waiting){ captured_=true; return false; }
		return true;
	}
};
}

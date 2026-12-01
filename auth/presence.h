#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct {
	uint32_t changed;
	uint8_t phase;
	bool candidate;
	bool sampled;
} keycore_presence_t;
// 要求後に安定した解放、押下、解放の順で物理操作を確認する。
static inline bool keycore_presence_step(keycore_presence_t* s, bool pressed, uint32_t now){
	if(!s->sampled || pressed!=s->candidate){ s->sampled=true; s->candidate=pressed; s->changed=now; }
	if(now-s->changed<20u){ return false; }
	if(s->phase==0 && !pressed){ s->phase=1; }
	else if(s->phase==1 && pressed){ s->phase=2; }
	else if(s->phase==2 && !pressed){ s->phase=3; }
	return s->phase==3;
}

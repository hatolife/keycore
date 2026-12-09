#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "cbor.h"

static unsigned requests;
static size_t last_size;
static int fail;
void* keycore_runtime_try_calloc(size_t count, size_t size){
	assert(count==1);
	++requests;
	last_size=size;
	if(fail){ return NULL; }
	return calloc(count,size);
}
// 実TinyCBORのテキスト・バイト文字列で正常終了と確保失敗を確認する。
static void check(const uint8_t* data,size_t size,const uint8_t* expected,size_t length,int text){
	CborParser parser;
	CborValue value,next;
	assert(cbor_parser_init(data,size,0,&parser,&value)==CborNoError);
	for(fail=0;fail<=1;++fail){
		void* result=NULL;
		size_t n=0;
		requests=0;
		CborError err=_cbor_value_dup_string(&value,&result,&n,&next);
		assert(requests==1 && last_size==length+1);
		if(fail){
			assert(err==CborErrorOutOfMemory && result==NULL);
		}else{
			assert(err==CborNoError && result && n==length);
			assert(memcmp(result,expected,length)==0);
			if(text){ assert(((char*)result)[length]=='\0'); }
			assert(cbor_value_at_end(&next));
			free(result);
		}
	}
}
int main(void){
	static const uint8_t str[]={0x63,'a','b','c'}, bytes[]={0x43,0,1,0xff}, empty_text[]={0x60},empty_bytes[]={0x40},chunks[]={0x7f,0x61,'a',0x62,'b','c',0xff};
	check(str,sizeof(str),str+1,3,1);
	check(bytes,sizeof(bytes),bytes+1,3,0);
	check(empty_text,sizeof(empty_text),empty_text,0,1);
	check(empty_bytes,sizeof(empty_bytes),empty_bytes,0,0);
	check(chunks,sizeof(chunks),str+1,3,1);
	// 不完全な入力を確保前に拒否する。
	const uint8_t truncated[]={0x63,'a'};
	CborParser parser; CborValue value,next;
	assert(cbor_parser_init(truncated,sizeof(truncated),0,&parser,&value)==CborNoError);
	void* result=NULL; size_t n=0;
	requests=0; fail=0;
	assert(_cbor_value_dup_string(&value,&result,&n,&next)!=CborNoError && !requests && !result);
	return 0;
}

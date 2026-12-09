#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// ホスト試験の一時ファイルだけで一つの呼出しを失敗させる。
static pthread_mutex_t trigger_mutex=PTHREAD_MUTEX_INITIALIZER;
static int fail_allocation(const char* kind,void* caller){
	const char* path=getenv("KEYCORE_TEST_OOM_TRIGGER");
	if(!path){ return 0; }
	Dl_info info;
	if(!dladdr(caller,&info) || !info.dli_sname){ return 0; }
	const size_t kind_len=strlen(kind),name_len=strlen(info.dli_sname);
	if(kind_len+name_len+3>128){ return 0; }
	pthread_mutex_lock(&trigger_mutex);
	int fail=0;
	const int fd=open(path,O_RDWR|O_CLOEXEC|O_NOFOLLOW);
	if(fd>=0){
		char value[128];
		const ssize_t n=read(fd,value,sizeof(value));
		if(n==(ssize_t)(kind_len+name_len+3) && value[0]>='1' && value[0]<='9' && value[1]==':' && value[2+kind_len]==':' && !memcmp(value+2,kind,kind_len) && !memcmp(value+3+kind_len,info.dli_sname,name_len)){
			if(value[0]=='1'){ fail=unlink(path)==0; }
			else{ --value[0]; (void)pwrite(fd,value,1,0); }
		}
		close(fd);
	}
	pthread_mutex_unlock(&trigger_mutex);
	if(fail){ errno=ENOMEM; }
	return fail;
}
extern void* __real_malloc(size_t size);
extern void* __real_calloc(size_t n,size_t size);
extern void* __real_realloc(void* p,size_t size);
void* __wrap_malloc(size_t size){
	if(fail_allocation("malloc",__builtin_return_address(0))){ return NULL; }
	return __real_malloc(size);
}
void* __wrap_calloc(size_t n,size_t size){
	if(fail_allocation("calloc",__builtin_return_address(0))){ return NULL; }
	return __real_calloc(n,size);
}
void* __wrap_realloc(void* p,size_t size){
	if(fail_allocation("realloc",__builtin_return_address(0))){ return NULL; }
	return __real_realloc(p,size);
}
// 計測版と同じ限定割当入口を模擬し、失敗対象の呼出し元を維持する。
void* keycore_runtime_try_calloc(size_t n,size_t size){
	if(fail_allocation("try_calloc",__builtin_return_address(0))){ return NULL; }
	return __real_calloc(n,size);
}

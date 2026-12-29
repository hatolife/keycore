import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
MUTEX = '''#include <pthread.h>
#include <assert.h>
#define auto_init_recursive_mutex(name) static pthread_mutex_t name; \\
__attribute__((constructor)) static void init_##name(void){ pthread_mutexattr_t attr; \\
assert(!pthread_mutexattr_init(&attr)); assert(!pthread_mutexattr_settype(&attr,PTHREAD_MUTEX_RECURSIVE)); \\
assert(!pthread_mutex_init(&name,&attr)); assert(!pthread_mutexattr_destroy(&attr)); }
static inline void recursive_mutex_enter_blocking(pthread_mutex_t* mutex){ assert(!pthread_mutex_lock(mutex)); }
static inline void recursive_mutex_exit(pthread_mutex_t* mutex){ assert(!pthread_mutex_unlock(mutex)); }
'''
HARNESS = '''#include <pthread.h>
#include <assert.h>
#include <stdlib.h>
#include <stdint.h>
#include <errno.h>
#include <string.h>
struct _reent;
void __wrap___malloc_lock(struct _reent*);
void __wrap___malloc_unlock(struct _reent*);
static _Thread_local int exception;
int __get_current_exception(void){ return exception; }
_Noreturn void panic(const char* message){
	assert(exception && !strcmp(message,"Newlib allocation in exception context"));
	exit(42);
}
void* keycore_runtime_try_calloc(size_t,size_t);
static unsigned calls;
void* __real_calloc(size_t count,size_t size){
	++calls;
	if(count>100){ return NULL; }
	__wrap___malloc_lock(NULL);
	void* p=calloc(count,size);
	__wrap___malloc_unlock(NULL);
	return p;
}
static unsigned counter;
static void* worker(void* arg){
	(void)arg;
	for(unsigned i=0;i<10000;++i){
		__wrap___malloc_lock(NULL);
		__wrap___malloc_lock(NULL);
		++counter;
		__wrap___malloc_unlock(NULL);
		__wrap___malloc_unlock(NULL);
	}
	return NULL;
}
int main(int argc,char** argv){
	(void)argv;
	if(argc>1){ exception=1; __wrap___malloc_lock(NULL); return 3; }
	exception=1;
	assert(!keycore_runtime_try_calloc(1,1) && !calls);
	exception=0;
	assert(!keycore_runtime_try_calloc(SIZE_MAX,2) && !calls && errno==ENOMEM);
	errno=0;
	assert(!keycore_runtime_try_calloc(101,2) && calls==1 && errno==ENOMEM);
	unsigned char* x=keycore_runtime_try_calloc(5,3);
	assert(x && calls==2);
	for(unsigned i=0;i<15;++i){ assert(x[i]==0); }
	free(x);
	pthread_t a,b;
	assert(!pthread_create(&a,NULL,worker,NULL));
	assert(!pthread_create(&b,NULL,worker,NULL));
	assert(!pthread_join(a,NULL)); assert(!pthread_join(b,NULL));
	assert(counter==20000);
	return 0;
}
'''


class RuntimeNewlibLockTest(unittest.TestCase):
	def test_recursive_and_exception(self):
		# SDKの実機mutexではなくpthreadによる代替でラッパーの共有・再帰・例外拒否を確認する。
		with tempfile.TemporaryDirectory() as tmp:
			root=Path(tmp)
			for path,text in {'pico/mutex.h':MUTEX,'pico/stdlib.h':'_Noreturn void panic(const char*);\n','hardware/sync.h':'int __get_current_exception(void);\n','test.c':HARNESS}.items():
				p=root/path; p.parent.mkdir(parents=True,exist_ok=True); p.write_text(text)
			exe=root/'test'
			cc=shlex.split(os.environ.get('CC','cc'))
			for flags in (['-DPICO_RP2040=1'],['-DPICO_RP2350=1','-DKEYCORE_PICO2_EVALUATION=1']):
				subprocess.run(cc+['-std=c11','-D_XOPEN_SOURCE=700',*flags,'-O2','-Wall','-Wextra','-Werror','-pthread','-I'+str(root),str(ROOT/'keycore/platform/rp2040/runtime_newlib_lock.c'),str(root/'test.c'),'-o',str(exe)],check=True)
				self.assertEqual(subprocess.run([str(exe)],timeout=10).returncode,0)
				self.assertEqual(subprocess.run([str(exe),'exception'],timeout=10).returncode,42)


if __name__ == '__main__':
	unittest.main()

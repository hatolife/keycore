#define _GNU_SOURCE
#include <sys/random.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
// テスト対象プロセスの乱数源だけに障害を注入する。
ssize_t getrandom(void *buf, size_t buflen, unsigned int flags){
	const char *path=getenv("KEYCORE_TEST_RNG_FAULT");
	if(path && access(path,F_OK)==0){ errno=EIO; return -1; }
	return syscall(SYS_getrandom,buf,buflen,flags);
}

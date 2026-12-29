#pragma once
#include <cstddef>
#include <cerrno>
#include <sys/types.h>
// このリンク検査ではファイルと標準入出力を提供しない。
extern "C" int _close(int){ errno=ENOSYS; return -1; }
extern "C" off_t _lseek(int,off_t,int){ errno=ENOSYS; return -1; }
extern "C" ssize_t _read(int,void*,std::size_t){ errno=ENOSYS; return -1; }
extern "C" ssize_t _write(int,const void*,std::size_t){ errno=ENOSYS; return -1; }

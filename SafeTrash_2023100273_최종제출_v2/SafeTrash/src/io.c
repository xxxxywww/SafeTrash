#include "safetrash.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
/* 테스트 빌드에서만 짧은 I/O와 EINTR를 결정적으로 주입한다. */
#ifdef SAFETRASH_TEST
static int inject(int *counter, size_t *n) {
    if (!getenv("SAFETRASH_TEST_IO")) return 0;
    if ((*counter)++ % 3 == 0) { errno = EINTR; return -1; }
    if (*n > 3) *n = 3;
    return 0;
}
#endif
int write_all(int fd, const void *buf, size_t len) {
    size_t done = 0;
    while (done < len) {
        size_t n = len - done; ssize_t r;
#ifdef SAFETRASH_TEST
        static int counter; if (inject(&counter,&n)<0) r=-1; else
#endif
        r=write(fd,(const char *)buf+done,n);
        if (r<0 && errno==EINTR) continue;
        if (r<=0) { if (!r) errno=EIO; return -1; }
        done+=(size_t)r;
    }
    return 0;
}
ssize_t read_exact(int fd, void *buf, size_t len) {
    size_t done=0;
    while (done<len) {
        size_t n=len-done; ssize_t r;
#ifdef SAFETRASH_TEST
        static int counter; if (inject(&counter,&n)<0) r=-1; else
#endif
        r=read(fd,(char *)buf+done,n);
        if (r<0 && errno==EINTR) continue;
        if (r<0) return -1;
        if (!r) break;
        done+=(size_t)r;
    }
    return (ssize_t)done;
}
int path_join(char *out,const char *dir,const char *name) {
    int n=snprintf(out,PATH_MAX,"%s/%s",dir,name);
    if(n<0 || n>=PATH_MAX){errno=ENAMETOOLONG;return -1;} return 0;
}
int sync_dir(const char *path) {
    int fd=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC); if(fd<0)return -1;
    int r; do {r=fsync(fd);} while(r<0&&errno==EINTR);
    int e=errno; if(close(fd)<0&&r==0)return -1; errno=e;return r;
}
int sync_parent(const char *path) {
    char p[PATH_MAX]; size_t n=strlen(path); if(n>=sizeof p){errno=ENAMETOOLONG;return -1;}
    memcpy(p,path,n+1);char *slash=strrchr(p,'/');if(!slash){errno=EINVAL;return -1;}
    if(slash==p)slash[1]=0;else *slash=0;return sync_dir(p);
}
int exists(const char *p,struct stat *st){struct stat s;if(lstat(p,st?st:&s)==0)return 1;if(errno==ENOENT)return 0;return -1;}
void test_point(const char *name){
#ifdef SAFETRASH_TEST
    const char *point=getenv("SAFETRASH_TEST_STOP");
    if(point && strcmp(point,name)==0){fprintf(stderr,"TEST STOP %s pid=%ld\n",name,(long)getpid());fflush(stderr);raise(SIGSTOP);}
#else
    (void)name;
#endif
}

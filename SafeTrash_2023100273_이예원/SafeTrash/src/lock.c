#include "safetrash.h"
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
int lock_acquire(const char *path){
    int fd=open(path,O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);if(fd<0)return -1;
    struct stat st; if(fstat(fd,&st)<0){int e=errno;close(fd);errno=e;return -1;}
    if(!S_ISREG(st.st_mode)||st.st_uid!=geteuid()||(st.st_mode&0777)!=0600||st.st_nlink!=1){close(fd);errno=EPERM;return -1;}
    struct flock lk={.l_type=F_WRLCK,.l_whence=SEEK_SET};
    while(!stopping){if(fcntl(fd,F_SETLKW,&lk)==0)return fd;if(errno!=EINTR){int e=errno;close(fd);errno=e;return -1;}}
    close(fd);errno=EINTR;return -1;
}
int lock_release(int fd){struct flock lk={.l_type=F_UNLCK,.l_whence=SEEK_SET};int r=fcntl(fd,F_SETLK,&lk);int e=errno;if(close(fd)<0&&r==0)return -1;errno=e;return r;}

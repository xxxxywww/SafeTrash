#include "safetrash.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
char root[PATH_MAX],files[PATH_MAX],info[PATH_MAX];
volatile sig_atomic_t stopping=0;
void signal_handler(int signo){stopping=signo;}
static int private_dir(const char *p){
    if(mkdir(p,0700)==0){if(sync_parent(p)<0)return -1;}else if(errno!=EEXIST)return -1;
    struct stat st;if(lstat(p,&st)<0)return -1;
    if(!S_ISDIR(st.st_mode)||st.st_uid!=geteuid()||(st.st_mode&0777)!=0700){errno=EPERM;return -1;}return 0;
}
int init_storage(void){
    const char *home=getenv("HOME");char canonical[PATH_MAX];
    if(!home||home[0]!='/'){errno=EINVAL;return -1;}if(!realpath(home,canonical))return -1;
    if(path_join(root,canonical,".safetrash")<0||private_dir(root)<0||path_join(files,root,"files")<0||private_dir(files)<0||path_join(info,root,"info")<0||private_dir(info)<0)return -1;
    return 0;
}
int cleanup(int fd){return fd<0?0:lock_release(fd);}
static void usage(void){fprintf(stderr,"Usage: safetrash delete PATH | list | restore ID | purge ID | capacity [MIB|off]\n");}
int main(int argc,char **argv){
    if(argc==2&&strcmp(argv[1],"--help")==0){usage();return 0;}
    if(!((argc==2&&(!strcmp(argv[1],"list")||!strcmp(argv[1],"capacity")))||(argc==3&&(!strcmp(argv[1],"delete")||!strcmp(argv[1],"restore")||!strcmp(argv[1],"purge")||!strcmp(argv[1],"capacity"))))){usage();return 2;}
    umask(077);struct sigaction sa={.sa_handler=signal_handler};sigemptyset(&sa.sa_mask);
    if(sigaction(SIGINT,&sa,NULL)<0||sigaction(SIGTERM,&sa,NULL)<0){perror("sigaction");return 1;}
    struct sigaction ign={.sa_handler=SIG_IGN};sigemptyset(&ign.sa_mask);if(sigaction(SIGPIPE,&ign,NULL)<0){perror("sigaction");return 1;}
    if(init_storage()<0){perror("init_storage");return 1;}char lock[PATH_MAX];if(path_join(lock,root,".lock")<0){perror("lock path");return 1;}
    int fd=lock_acquire(lock);if(fd<0){perror("lock_acquire");return stopping?128+stopping:1;}
    int r=0;if(stopping){errno=EINTR;r=-1;}else if(recover_pending()<0)r=-1;
    else if(stopping){errno=EINTR;r=-1;}else if(!strcmp(argv[1],"delete"))r=trash_delete(argv[2]);else if(!strcmp(argv[1],"list"))r=trash_list();else if(!strcmp(argv[1],"restore"))r=trash_restore(argv[2]);else if(!strcmp(argv[1],"purge"))r=trash_purge(argv[2]);else r=capacity_command(argc==3?argv[2]:NULL);
    if(r<0)perror(argv[1]);
    if(cleanup(fd)<0){perror("cleanup");r=-1;}if(fflush(stdout)==EOF){perror("stdout");r=-1;}
    return stopping?128+stopping:(r<0?1:0);
}

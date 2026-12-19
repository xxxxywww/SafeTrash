#include "safetrash.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dirent.h>
#include <sys/select.h>
/* 원본 마지막 경로 요소의 심볼릭 링크는 따라가지 않는다. */
int trash_delete(const char *path){
    struct stat src,dst;struct metadata m={.state=DELETE_PENDING};
    struct timespec now;if(clock_gettime(CLOCK_REALTIME,&now)<0)return -1;
    m.deleted=(int64_t)now.tv_sec;m.deleted_nsec=(uint32_t)now.tv_nsec;
    if(lstat(path,&src)<0)return -1;
    if(!S_ISREG(src.st_mode)){errno=EINVAL;return -1;}
    if(!realpath(path,m.path))return -1;
    size_t n=strlen(root);if(!strncmp(m.path,root,n)&&(m.path[n]=='/'||m.path[n]==0)){errno=EPERM;return -1;}
    if(stat(files,&dst)<0)return -1;
    if(src.st_dev!=dst.st_dev){errno=EXDEV;return -1;}
    if(src.st_size<0){errno=EINVAL;return -1;}
    if(capacity_prepare((uint64_t)src.st_size)<0)return -1;
    char id[ID_LEN+1],p[PATH_MAX];if(stopping){errno=EINTR;return -1;}
    if(allocate_id(id)<0||path_join(p,files,id)<0)return -1;
    if(metadata_save(id,&m)<0)return -1;
    if(rename(m.path,p)<0){int e=errno;if(remove_meta(id)<0)perror("remove_meta");errno=e;return -1;}
    test_point("delete-after-move");
    if(sync_parent(m.path)<0||sync_dir(files)<0)return -1;
    m.state=ACTIVE;if(metadata_save(id,&m)<0)return -1;
    printf("Deleted ID: %s\n",id);
    /* Only evict old entries after the incoming file is safely ACTIVE. */
    if(capacity_trim(id)<0){fprintf(stderr,"warning: new file is in trash; capacity cleanup incomplete\n");return -1;}
    return 0;
}
static void print_path(const char *p){for(;*p;p++){if(*p=='\n')fputs("\\n",stdout);else if(*p=='\r')fputs("\\r",stdout);else if(*p=='\t')fputs("\\t",stdout);else if(*p=='\\')fputs("\\\\",stdout);else if((unsigned char)*p<32||(unsigned char)*p==127)printf("\\x%02x",(unsigned char)*p);else putchar((unsigned char)*p);}}
int trash_list(void){
    DIR *d=opendir(info);if(!d)return -1;int r=0;struct dirent *ent;puts("ID\tDeleted (UTC)\tOriginal path");
    for(;;){errno=0;ent=readdir(d);if(!ent){if(errno)r=-1;break;}
        if(strlen(ent->d_name)!=ID_LEN+5||strcmp(ent->d_name+ID_LEN,".meta"))continue;
        char id[ID_LEN+1];memcpy(id,ent->d_name,ID_LEN);id[ID_LEN]=0;if(!valid_id(id))continue;
        struct metadata m;if(metadata_load(id,&m)<0){r=-1;break;}if(m.state!=ACTIVE)continue;
        time_t t=(time_t)m.deleted;struct tm tm;char stamp[32]="unknown";if(gmtime_r(&t,&tm))strftime(stamp,sizeof stamp,"%Y-%m-%d %H:%M:%S",&tm);
        printf("%s\t%s\t",id,stamp);print_path(m.path);putchar('\n');
    }int e=errno;if(closedir(d)<0&&r==0)return -1;errno=e;return r;
}
static int load_active(const char *id,struct metadata *m,char *p){if(metadata_load(id,m)<0||path_join(p,files,id)<0)return -1;if(m->state!=ACTIVE){errno=EINVAL;return -1;}return 0;}
static int rollback(const char *id,struct metadata *m,int e){m->state=ACTIVE;if(metadata_save(id,m)<0)perror("rollback");errno=e;return -1;}
int trash_restore(const char *id){
    struct metadata m;char p[PATH_MAX];if(load_active(id,&m,p)<0)return -1;
    if(stopping){errno=EINTR;return -1;}m.state=RESTORE_PENDING;if(metadata_save(id,&m)<0)return -1;
    if(renameat2(AT_FDCWD,p,AT_FDCWD,m.path,RENAME_NOREPLACE)<0)return rollback(id,&m,errno);
    test_point("restore-after-move");if(sync_dir(files)<0||sync_parent(m.path)<0||remove_meta(id)<0)return -1;printf("Restored ID: %s\n",id);return 0;
}
/* pselect로 시그널 대기와 입력 대기 사이 경쟁을 줄인다. EOF는 취소다. */
static int confirm(void){
    sigset_t block,old;sigemptyset(&block);sigaddset(&block,SIGINT);sigaddset(&block,SIGTERM);
    if(sigprocmask(SIG_BLOCK,&block,&old)<0)return -1;
    char c;int yes=0,first=1,valid=1,r=0;
    while(!stopping){fd_set f;FD_ZERO(&f);FD_SET(STDIN_FILENO,&f);int z=pselect(1,&f,NULL,NULL,NULL,&old);
        if(z<0){if(errno==EINTR)continue;r=-1;break;}ssize_t n=read(STDIN_FILENO,&c,1);if(n<0){if(errno==EINTR)continue;r=-1;break;}
        if(!n){r=0;break;}if(c=='\n'){r=yes&&valid;break;}if(first){yes=(c=='y'||c=='Y');first=0;}else if(c!='\r')valid=0;
    }
    int e=errno;if(sigprocmask(SIG_SETMASK,&old,NULL)<0)return -1;if(stopping){errno=EINTR;return -1;}errno=e;return r;
}
int trash_purge(const char *id){
    struct metadata m;char p[PATH_MAX];if(load_active(id,&m,p)<0)return -1;
    printf("Permanently delete %s? [y/N] ",id);if(fflush(stdout)==EOF)return -1;
    int yes=confirm();if(yes<0)return -1;if(!yes){puts("Cancelled");return 0;}
    int r=trash_auto_purge(id);if(r==0)printf("Purged ID: %s\n",id);return r;
}
/* Same durable purge path for explicit confirmation and opt-in capacity policy. */
int trash_auto_purge(const char *id){
    struct metadata m;char p[PATH_MAX];if(load_active(id,&m,p)<0)return -1;
    if(stopping){errno=EINTR;return -1;}
    m.state=PURGE_PENDING;if(metadata_save(id,&m)<0)return -1;
    if(unlink(p)<0)return rollback(id,&m,errno);
    test_point("purge-after-unlink");if(sync_dir(files)<0||remove_meta(id)<0)return -1;return 0;
}

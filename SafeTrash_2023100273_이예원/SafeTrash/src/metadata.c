#include "safetrash.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/random.h>
/* 고정 헤더 + 경로 길이 + 경로 바이트: 공백/개행을 그대로 저장한다. */
struct header { uint32_t magic,state; int64_t deleted; uint32_t length,reserved; };
#define MAGIC 0x53544631u
int valid_id(const char *id){return id&&strlen(id)==ID_LEN&&strspn(id,"0123456789abcdef")==ID_LEN;}
int meta_path(char *out,const char *id){char name[ID_LEN+6];if(!valid_id(id)){errno=EINVAL;return -1;}snprintf(name,sizeof name,"%s.meta",id);return path_join(out,info,name);}
static int reserve_path(char *out,const char *id){
    char name[ID_LEN+10];snprintf(name,sizeof name,".reserve-%s",id);return path_join(out,info,name);
}
int allocate_id(char *id){
    for(int attempt=0;attempt<100;attempt++){
        unsigned char raw[ID_LEN/2];size_t done=0;
        while(done<sizeof raw){ssize_t r=getrandom(raw+done,sizeof raw-done,0);if(r<0&&errno==EINTR)continue;if(r<=0){if(!r)errno=EIO;return -1;}done+=(size_t)r;}
        for(size_t i=0;i<sizeof raw;i++)snprintf(id+2*i,3,"%02x",raw[i]);
        char p[PATH_MAX],f[PATH_MAX],m[PATH_MAX];if(reserve_path(p,id)<0||meta_path(m,id)<0||path_join(f,files,id)<0)return -1;
        int ex=exists(f,NULL);if(ex<0)return -1;if(ex)continue;
        ex=exists(m,NULL);if(ex<0)return -1;if(ex)continue;
        int fd=open(p,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);if(fd>=0){if(close(fd)<0)return -1;return 0;}if(errno!=EEXIST)return -1;
    }errno=EEXIST;return -1;
}
int metadata_save(const char *id,const struct metadata *m){
    char dest[PATH_MAX],tmp[PATH_MAX]; if(meta_path(dest,id)<0||path_join(tmp,info,".tmp-XXXXXX")<0)return -1;
    size_t n=strlen(m->path);if(!n||n>=PATH_MAX||m->path[0]!='/'){errno=EINVAL;return -1;}
    struct header h={.magic=MAGIC,.state=m->state,.deleted=m->deleted,.length=(uint32_t)n,.reserved=m->deleted_nsec};
    int fd=mkstemp(tmp);if(fd<0)return -1;int r=0;
    if(write_all(fd,&h,sizeof h)<0||write_all(fd,m->path,n)<0||fsync(fd)<0)r=-1;
    int e=errno;if(close(fd)<0&&r==0){r=-1;e=errno;}
    if(r==0&&rename(tmp,dest)<0){r=-1;e=errno;}
    if(r<0){unlink(tmp);errno=e;return -1;}
    char reserved[PATH_MAX];if(reserve_path(reserved,id)<0)return -1;
    if(unlink(reserved)<0&&errno!=ENOENT)return -1;
    return sync_dir(info);
}
int metadata_load(const char *id,struct metadata *m){
    char p[PATH_MAX];if(meta_path(p,id)<0)return -1;int fd=open(p,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);if(fd<0)return -1;
    struct stat st;struct header h;int r=-1,e=EINVAL;
    if(fstat(fd,&st)<0){e=errno;goto end;}
    if(!S_ISREG(st.st_mode)||st.st_uid!=geteuid()||(st.st_mode&0777)!=0600)goto end;
    ssize_t n=read_exact(fd,&h,sizeof h);if(n<0){e=errno;goto end;}
    if(n!=(ssize_t)sizeof h||h.magic!=MAGIC||h.state<ACTIVE||h.state>PURGE_PENDING||h.length==0||h.length>=PATH_MAX||h.reserved>=1000000000u)goto end;
    n=read_exact(fd,m->path,h.length);if(n<0){e=errno;goto end;}if(n!=(ssize_t)h.length||memchr(m->path,0,h.length)||m->path[0]!='/')goto end;
    char extra;n=read_exact(fd,&extra,1);if(n<0){e=errno;goto end;}if(n)goto end;
    m->path[h.length]=0;m->state=h.state;m->deleted=h.deleted;m->deleted_nsec=h.reserved;r=0;
end: if(close(fd)<0&&r==0)return -1;errno=e;return r;
}
int remove_meta(const char *id){char p[PATH_MAX];if(meta_path(p,id)<0||unlink(p)<0)return -1;return sync_dir(info);}

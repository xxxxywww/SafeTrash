#include "safetrash.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MIB UINT64_C(1048576)
struct entry { char id[ID_LEN+1]; int64_t deleted; uint32_t nsec; uint64_t size; };

/* Nonzero limit enables eviction; missing config means unlimited. */
static int parse_uint(const char *s,uint64_t *value){
    if(!*s){errno=EINVAL;return -1;}
    uint64_t v=0;
    for(;*s;s++){
        if(*s<'0'||*s>'9'){errno=EINVAL;return -1;}
        unsigned digit=(unsigned)(*s-'0');
        if(v>(UINT64_MAX-digit)/10){errno=ERANGE;return -1;}
        v=v*10+digit;
    }
    *value=v;return 0;
}
static int load_limit(uint64_t *limit){
    char p[PATH_MAX],buf[32];struct stat st;
    if(path_join(p,root,"capacity")<0)return -1;
    int fd=open(p,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(fd<0){if(errno==ENOENT){*limit=0;return 0;}return -1;}
    int r=-1,e=EINVAL;
    if(fstat(fd,&st)<0){e=errno;goto out;}
    if(!S_ISREG(st.st_mode)||st.st_uid!=geteuid()||(st.st_mode&0777)!=0600||st.st_nlink!=1)goto out;
    ssize_t n=read_exact(fd,buf,sizeof buf-1);
    if(n<0){e=errno;goto out;}
    if(n<2||n==(ssize_t)(sizeof buf-1)||buf[n-1]!='\n'||memchr(buf,0,(size_t)n))goto out;
    buf[n-1]=0;
    if(parse_uint(buf,limit)<0){e=errno;goto out;}
    r=0;
out:
    if(close(fd)<0&&r==0)return -1;
    errno=e;return r;
}
static int save_limit(uint64_t limit){
    char p[PATH_MAX],tmp[PATH_MAX],buf[32];
    if(path_join(p,root,"capacity")<0||path_join(tmp,root,".capacity-XXXXXX")<0)return -1;
    int n=snprintf(buf,sizeof buf,"%" PRIu64 "\n",limit);
    int fd=mkstemp(tmp);if(fd<0)return -1;
    int r=write_all(fd,buf,(size_t)n);if(r==0)r=fsync(fd);
    int e=errno;if(close(fd)<0&&r==0){r=-1;e=errno;}
    if(r==0&&rename(tmp,p)<0){r=-1;e=errno;}
    if(r<0){unlink(tmp);errno=e;return -1;}
    return sync_dir(root);
}

/* Enumerate actual stored regular files, not just metadata, so an orphan
 * cannot silently bypass the limit. Corrupt/missing records block eviction. */
static int scan(struct entry **entries,size_t *count,uint64_t *used){
    *entries=NULL;*count=0;*used=0;
    DIR *d=opendir(files);if(!d)return -1;
    size_t cap=0;int r=-1,e=EIO;
    for(;;){
        errno=0;struct dirent *ent=readdir(d);
        if(!ent){if(errno){e=errno;break;}r=0;break;}
        if(!strcmp(ent->d_name,".")||!strcmp(ent->d_name,".."))continue;
        struct metadata m;struct stat st;char p[PATH_MAX];
        if(!valid_id(ent->d_name)||metadata_load(ent->d_name,&m)<0||m.state!=ACTIVE||
           path_join(p,files,ent->d_name)<0||lstat(p,&st)<0||!S_ISREG(st.st_mode)||st.st_size<0)break;
        uint64_t size=(uint64_t)st.st_size;
        if(*used>UINT64_MAX-size){e=EOVERFLOW;break;}
        if(*count==cap){
            if(cap>SIZE_MAX/2/sizeof **entries){e=EOVERFLOW;break;}
            size_t next=cap?cap*2:16;
            struct entry *a=realloc(*entries,next*sizeof *a);
            if(!a){e=errno;break;}*entries=a;cap=next;
        }
        struct entry *item=&(*entries)[(*count)++];
        memcpy(item->id,ent->d_name,ID_LEN+1);
        item->deleted=m.deleted;item->nsec=m.deleted_nsec;item->size=size;
        *used+=size;
    }
    if(closedir(d)<0&&r==0){e=errno;r=-1;}
    if(r<0){free(*entries);*entries=NULL;errno=e;}
    return r;
}
static int oldest(const void *a,const void *b){
    const struct entry *x=a,*y=b;
    if(x->deleted!=y->deleted)return x->deleted<y->deleted?-1:1;
    if(x->nsec!=y->nsec)return x->nsec<y->nsec?-1:1;
    return strcmp(x->id,y->id);
}
int capacity_command(const char *arg){
    uint64_t limit,used;struct entry *entries;size_t n;
    if(load_limit(&limit)<0)return -1;
    if(scan(&entries,&n,&used)<0)return -1;
    free(entries);
    if(arg){
        uint64_t next=0;
        if(strcmp(arg,"off")){
            if(parse_uint(arg,&next)<0)return -1;
            if(!next||next>UINT64_MAX/MIB){errno=ERANGE;return -1;}
            next*=MIB;
            if(used>next){fprintf(stderr,"capacity below current usage; restore or manually purge files first\n");errno=ENOSPC;return -1;}
            fprintf(stderr,"warning: capacity enabled; future deletes may permanently purge the oldest items\n");
        }
        if(stopping){errno=EINTR;return -1;}
        if(save_limit(next)<0)return -1;
        limit=next;
    }
    printf("Used: %" PRIu64 " bytes (%zu items)\n",used,n);
    if(limit)printf("Limit: %" PRIu64 " bytes\n",limit);
    else puts("Limit: off (unlimited)");
    return 0;
}
/* Validate limit and the entire inventory before changing any file. */
int capacity_prepare(uint64_t incoming){
    uint64_t limit,used;struct entry *entries;size_t n;
    if(load_limit(&limit)<0)return -1;
    if(!limit)return 0;
    if(incoming>limit){fprintf(stderr,"file exceeds trash capacity; original preserved\n");errno=EFBIG;return -1;}
    if(scan(&entries,&n,&used)<0)return -1;
    free(entries);
    return 0;
}
int capacity_trim(const char *protected_id){
    uint64_t limit,used;struct entry *entries;size_t n;
    if(load_limit(&limit)<0)return -1;
    if(!limit)return 0;
    if(scan(&entries,&n,&used)<0)return -1;
    if(used<=limit){free(entries);return 0;}
    qsort(entries,n,sizeof *entries,oldest);
    for(size_t i=0;i<n&&used>limit;i++){
        struct entry *item=&entries[i];
        if(!strcmp(item->id,protected_id))continue;
        if(stopping){free(entries);errno=EINTR;return -1;}
        if(trash_auto_purge(item->id)<0){free(entries);return -1;}
        used-=item->size;
        fprintf(stderr,"Auto-purged ID: %s (%" PRIu64 " bytes)\n",item->id,item->size);
    }
    free(entries);
    if(used>limit){errno=ENOSPC;return -1;}
    return 0;
}

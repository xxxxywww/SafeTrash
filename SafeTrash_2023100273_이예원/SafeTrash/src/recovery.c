#include "safetrash.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
/* 판단 불가능한 기록은 제거하지 않고 전체 명령을 안전하게 중단한다. */
int recover_pending(void){
    DIR *d=opendir(info);if(!d)return -1;int bad=0;struct dirent *ent;
    for(;;){errno=0;ent=readdir(d);if(!ent){if(errno)bad=1;break;}
        /* 잠금 획득 후 남은 임시 기록/ID 예약만 정리한다. 원본 파일은 아직 이동되지 않았거나 최종 기록이 이미 존재한다. */
        if((!strncmp(ent->d_name,".reserve-",9)&&valid_id(ent->d_name+9))||(!strncmp(ent->d_name,".tmp-",5)&&strlen(ent->d_name)==11)){
            char tmp[PATH_MAX];struct stat st;
            if(path_join(tmp,info,ent->d_name)<0||lstat(tmp,&st)<0||!S_ISREG(st.st_mode)||st.st_uid!=geteuid()||unlink(tmp)<0||sync_dir(info)<0)bad=1;
            continue;
        }
        if(strlen(ent->d_name)!=ID_LEN+5||strcmp(ent->d_name+ID_LEN,".meta"))continue;
        char id[ID_LEN+1];memcpy(id,ent->d_name,ID_LEN);id[ID_LEN]=0;if(!valid_id(id))continue;
        struct metadata m;char p[PATH_MAX];struct stat st;
        if(metadata_load(id,&m)<0||path_join(p,files,id)<0){fprintf(stderr,"warning: invalid metadata %s; preserved\n",id);bad=1;continue;}
        int stored=exists(p,&st);if(stored<0||(stored&& !S_ISREG(st.st_mode))){bad=1;continue;}
        if(m.state==ACTIVE){if(!stored){fprintf(stderr,"warning: missing stored file %s\n",id);bad=1;}continue;}
        int original=0;if(m.state!=PURGE_PENDING){original=exists(m.path,&st);if(original<0){bad=1;continue;}}
        int r=-1;
        if(stored){
            if(sync_dir(files)<0||(m.state!=PURGE_PENDING&&sync_parent(m.path)<0)){bad=1;continue;}
            m.state=ACTIVE;r=metadata_save(id,&m);
        }else if(m.state==PURGE_PENDING){if(sync_dir(files)==0)r=remove_meta(id);}
        else if(original&&S_ISREG(st.st_mode)){if(sync_dir(files)==0&&sync_parent(m.path)==0)r=remove_meta(id);}
        if(r<0){fprintf(stderr,"warning: unresolved pending record %s; preserved\n",id);bad=1;}
        else fprintf(stderr,"recovered %s\n",id);
    }
    if(closedir(d)<0)bad=1;
    if(bad){errno=EIO;return -1;}return 0;
}

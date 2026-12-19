#ifndef SAFETRASH_H
#define SAFETRASH_H
#include <sys/types.h>
#include <sys/stat.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <limits.h>
#define ID_LEN 32
#define ACTIVE 1
#define DELETE_PENDING 2
#define RESTORE_PENDING 3
#define PURGE_PENDING 4
struct metadata { uint32_t state; int64_t deleted; uint32_t deleted_nsec; char path[PATH_MAX]; };
extern char root[PATH_MAX], files[PATH_MAX], info[PATH_MAX];
extern volatile sig_atomic_t stopping;
int path_join(char *out, const char *dir, const char *name);
int meta_path(char *out, const char *id);
int valid_id(const char *id);
int write_all(int fd, const void *buf, size_t len);
ssize_t read_exact(int fd, void *buf, size_t len);
int sync_dir(const char *path);
int sync_parent(const char *path);
int exists(const char *path, struct stat *st);
int remove_meta(const char *id);
int init_storage(void);
int lock_acquire(const char *path);
int lock_release(int fd);
int allocate_id(char *id);
int metadata_save(const char *id, const struct metadata *m);
int metadata_load(const char *id, struct metadata *m);
int recover_pending(void);
int trash_delete(const char *path);
int trash_list(void);
int trash_restore(const char *id);
int trash_purge(const char *id);
int trash_auto_purge(const char *id);
int capacity_command(const char *arg);
int capacity_prepare(uint64_t incoming);
int capacity_trim(const char *protected_id);
void signal_handler(int signo);
int cleanup(int fd);
void test_point(const char *name);
#endif

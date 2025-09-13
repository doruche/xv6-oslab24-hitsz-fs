#ifndef _NEWFS_H_
#define _NEWFS_H_

#define FUSE_USE_VERSION 26
#include "stdio.h"
#include "stdlib.h"
#include <unistd.h>
#include "fcntl.h"
#include "string.h"
#include "fuse.h"
#include <stddef.h>
#include "ddriver.h"
#include "errno.h"
#include "types.h"
#include "stdint.h"

#define NEWFS_MAGIC           0x004E4557
#define NEWFS_DEFAULT_PERM    0777   /* 全权限打开 */
#define NEWFS_SUPER_BLK_IDX   0

// base is 2's power
#define ROUNDUP(base, num) (((num) + (base) - 1) & ~((base) - 1))
#define ROUNDDOWN(base, num) ((num) & ~((base) - 1))

#define DDRIVER_BLK_SIZE	512
#define NEWFS_BLK_SIZE		1024

#define NEWFS_ROOT_INO	 0
/******************************************************************************
* SECTION: newfs.c
*******************************************************************************/
void* 			   newfs_init(struct fuse_conn_info *);
void  			   newfs_destroy(void *);
int   			   newfs_mkdir(const char *, mode_t);
int   			   newfs_getattr(const char *, struct stat *);
int   			   newfs_readdir(const char *, void *, fuse_fill_dir_t, off_t,
						                struct fuse_file_info *);
int   			   newfs_mknod(const char *, mode_t, dev_t);
int   			   newfs_write(const char *, const char *, size_t, off_t,
					                  struct fuse_file_info *);
int   			   newfs_read(const char *, char *, size_t, off_t,
					                 struct fuse_file_info *);
int   			   newfs_access(const char *, int);
int   			   newfs_unlink(const char *);
int   			   newfs_rmdir(const char *);
int   			   newfs_rename(const char *, const char *);
int   			   newfs_utimens(const char *, const struct timespec tv[2]);
int   			   newfs_truncate(const char *, off_t);
			
int   			   newfs_open(const char *, struct fuse_file_info *);
int   			   newfs_opendir(const char *, struct fuse_file_info *);

/******************************************************************************
* SECTION: newfs_utils.c
*******************************************************************************/
int			newfs_dev_read(int offest, void* out_content, int size);
int			newfs_dev_write(int offset, void* in_content, int size);

int			newfs_mount();
int			newfs_unmount();

int			newfs_write_superblock();
int			newfs_flush_bitmaps();

uint32_t	newfs_data_offset(uint32_t data_blk_idx);
int			newfs_alloc_block();
int			newfs_read_block(uint32_t block_idx, void* out_content);
int			newfs_write_block(uint32_t block_idx, void* in_content);
int			newfs_free_block(uint32_t block_idx);

uint32_t	newfs_inode_offset(uint32_t ino);
int			newfs_alloc_inode();
int			newfs_acquire_inode(struct newfs_inode* ino_buf, uint32_t ino);
int			newfs_flush_inode(struct newfs_inode* inode);
int			newfs_free_inode(uint32_t ino);

char*		newfs_niter(const char* buf, char** ctx);
int			newfs_diriter(uint32_t ino, uint32_t* ctx, struct newfs_dentry* buf);
int			newfs_nlookup(const char* path, uint32_t* parent_ino);
int			newfs_append_dent(uint32_t dir_ino, const char* name, uint32_t ino);
char*		newfs_parent_path(const char* path);
char*		newfs_basename(const char* path);
#endif  /* _newfs_H_ */
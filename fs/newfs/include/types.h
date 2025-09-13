#ifndef _TYPES_H_
#define _TYPES_H_

#define MAX_NAME_LEN    124     
#define BLK_PER_INODE   5

#define NEWFS_TYPE_DIR  1
#define NEWFS_TYPE_REG  2

typedef unsigned char byte;
typedef unsigned int uint32_t;


struct custom_options {
	const char*        device;
};

// For the sake of simplicity, we do not separate on-disk and in-memory structures,
// thus some fields are redundant to be write back to disk, such as fd in super block.
struct newfs_super {
    uint32_t magic;
    int      fd;

    uint32_t vol_size; // in bytes

    uint32_t inode_bitmap;
    uint32_t data_bitmap;
    uint32_t inodes;
    uint32_t data;

    uint32_t num_inode;
    uint32_t num_data_blk;
    uint32_t num_used_inode;
    uint32_t num_used_data_blk;    
};

// 32 bytes 
struct newfs_inode {
    uint32_t ino;
    uint32_t size;
    uint32_t mode;
    uint32_t blk_index[BLK_PER_INODE];
};

// 128 bytes, 8 entries per block
struct newfs_dentry {
    uint32_t ino;
    char     name[MAX_NAME_LEN];
};

struct newfs_dir {
    struct newfs_dentry* entries;
};

#endif /* _TYPES_H_ */
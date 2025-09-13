#define __USE_XOPEN

#include "../include/types.h"
#include "../include/newfs.h"
#include <sys/stat.h>

extern struct newfs_super super;
extern struct custom_options newfs_options;
extern byte* data_bitmap;
extern byte* inode_bitmap;

int
newfs_dev_read(int offset, void* out_content, int size) {
    int end = offset + size;
    off_t aligned_start = ROUNDDOWN(DDRIVER_BLK_SIZE, offset);
    off_t aligned_end = ROUNDUP(DDRIVER_BLK_SIZE, end);
    size_t to_readin = aligned_end - aligned_start;
    char* buf = malloc(to_readin);
    if (buf == NULL) {
        return -1;
    }


    if (ddriver_seek(super.fd, aligned_start, SEEK_SET) < 0) {
        perror("newfs_dev_read: ddriver_seek");
        return -1;
    }

    while (to_readin > 0) {
        if (ddriver_read(
            super.fd,
            buf + (aligned_end - aligned_start - to_readin),
            DDRIVER_BLK_SIZE
        ) < 0) {
            perror("newfs_dev_read: ddriver_read");
            return -1;
        }
        to_readin -= DDRIVER_BLK_SIZE;
    }

    memcpy(out_content, buf + (offset - aligned_start), size);

    free(buf);    
    return 0;
}

int
newfs_dev_write(int offset, void* in_content, int size) {
    int end = offset + size;
    off_t aligned_start = ROUNDDOWN(DDRIVER_BLK_SIZE, offset);
    off_t aligned_end = ROUNDUP(DDRIVER_BLK_SIZE, end);
    size_t to_writein = aligned_end - aligned_start;
    char* buf = malloc(to_writein);
    if (buf == NULL) {
        return -1;
    }

    if (ddriver_seek(super.fd, aligned_start, SEEK_SET) < 0) {
        perror("newfs_dev_write: ddriver_seek");
        return -1;
    }

    // read the original content first
    while (to_writein > 0) {
        if (ddriver_read(
            super.fd,
            buf + (aligned_end - aligned_start - to_writein),
            DDRIVER_BLK_SIZE
        ) < 0) {
            perror("newfs_dev_write: ddriver_read");
            return -1;
        }
        to_writein -= DDRIVER_BLK_SIZE;
    }

    // modify the content
    memcpy(buf + (offset - aligned_start), in_content, size);

    // write back
    to_writein = aligned_end - aligned_start;
    if (ddriver_seek(super.fd, aligned_start, SEEK_SET) < 0) {
        perror("newfs_dev_write: ddriver_seek");
        return -1;
    }
    while (to_writein > 0) {
        if (ddriver_write(
            super.fd,
            buf + (aligned_end - aligned_start - to_writein),
            DDRIVER_BLK_SIZE
        ) < 0) {
            perror("newfs_dev_write: ddriver_write");
            return -1;
        }
        to_writein -= DDRIVER_BLK_SIZE;
    }

    free(buf);
    return 0;
}

void
newfs_fake() {

}

int
newfs_mount() {
    int dev_fd = ddriver_open(newfs_options.device);
    if (dev_fd < 0) {
        perror("newfs_mount: ddriver_open");
        return -1;
    }
    super.fd = dev_fd;

    uint32_t magic;
    if (newfs_dev_read(0, &magic, sizeof(magic)) < 0) {
        perror("newfs_mount: newfs_dev_read");
        ddriver_close(dev_fd);
        return -1;
    }

    struct newfs_super super_tmp;

    int to_init = 0;
    if (magic == NEWFS_MAGIC) {
        // already formatted, simply read in.
        if (newfs_dev_read(0, &super_tmp, sizeof(struct newfs_super)) < 0) {
            perror("newfs_mount: newfs_dev_read");
            ddriver_close(dev_fd);
            return -1;
        }
    } else {
        to_init = 1;
        // init
        super_tmp.magic = NEWFS_MAGIC;
        super_tmp.fd = dev_fd;

        ddriver_ioctl(dev_fd, IOC_REQ_DEVICE_SIZE, &super_tmp.vol_size);

        // calculate layout approximately
        // 672 inodes, with each one assumed to ocupy a maximum of 6 blocks, thus we need 21 blocks
        // 1 block for inode bitmap, 1 block for data bitmap, 1 block for super block
        // and the remaining 4072 blocks for data.

        super_tmp.num_inode = 672;
        super_tmp.num_used_inode = 0;
        super_tmp.num_data_blk = 4072;
        super_tmp.num_used_data_blk = 0;
        
        super_tmp.inode_bitmap = 1 * NEWFS_BLK_SIZE ;
        super_tmp.data_bitmap = super_tmp.inode_bitmap + 1 * NEWFS_BLK_SIZE;
        super_tmp.inodes = super_tmp.data_bitmap + 1 * NEWFS_BLK_SIZE;
        super_tmp.data = super_tmp.inodes + 21 * NEWFS_BLK_SIZE;

        // clear bitmaps on disk in case of rubbish
        byte* zero_buf = calloc(1, NEWFS_BLK_SIZE);
        if (zero_buf == NULL) {
            perror("newfs_mount: calloc");
            ddriver_close(dev_fd);
            return -1;
        }
        if (newfs_dev_write(
            super_tmp.inode_bitmap,
            zero_buf,
            NEWFS_BLK_SIZE
        ) < 0) {
            perror("newfs_mount: newfs_dev_write inode_bitmap");
            ddriver_close(dev_fd);
            free(zero_buf);
            return -1;
        }
        if (newfs_dev_write(
            super_tmp.data_bitmap,
            zero_buf,
            NEWFS_BLK_SIZE
        ) < 0) {
            perror("newfs_mount: newfs_dev_write data_bitmap");
            ddriver_close(dev_fd);
            free(zero_buf);
            return -1;
        }
        free(zero_buf);
    }

    super = super_tmp;

    data_bitmap = malloc(super.num_data_blk / 8);
    inode_bitmap = malloc(super.num_inode / 8);
    if (!data_bitmap || !inode_bitmap) {
        perror("newfs_mount: malloc");
        ddriver_close(dev_fd);
        return -1;
    }
    // readin on-disk bitmaps
    if (newfs_dev_read(
        super.data_bitmap,
        data_bitmap,
        super.num_data_blk / 8
    ) < 0) {
        perror("newfs_mount: newfs_dev_read data_bitmap");
        ddriver_close(dev_fd);
        free(data_bitmap);
        free(inode_bitmap);
        return -1;
    }
    if (newfs_dev_read(
        super.inode_bitmap,
        inode_bitmap,
        super.num_inode / 8
    ) < 0) {
        perror("newfs_mount: newfs_dev_read inode_bitmap");
        ddriver_close(dev_fd);
        free(data_bitmap);
        free(inode_bitmap);
        return -1;
    } 

    if (to_init) {
        // create root directory
        int root_ino = newfs_alloc_inode();
        if (root_ino != NEWFS_ROOT_INO) {
            perror("newfs_mount: newfs_alloc_inode");
            ddriver_close(dev_fd);
            return -1;
        }
        struct newfs_inode root_inode;
        root_inode.ino = NEWFS_ROOT_INO;
        root_inode.size = 0;
        root_inode.mode = NEWFS_TYPE_DIR;
        for (int i = 0; i < BLK_PER_INODE; i++) {
            root_inode.blk_index[i] = (uint32_t)-1;
        }
        newfs_flush_inode(&root_inode);
    }

    return 0;
}

int
newfs_unmount() {
    // no need to flush file data to disk,
    // as we already write through on every write.
    // this is tremendously inefficient, but simple.

    if (newfs_write_superblock() < 0) {
        perror("newfs_unmount: newfs_write_superblock");
        return -1;
    }
    if (newfs_flush_bitmaps() < 0) {
        perror("newfs_unmount: newfs_flush_bitmaps");
        return -1;
    }

    if (ddriver_close(super.fd) < 0) {
        perror("newfs_unmount: ddriver_close");
        return -1;
    }

    free(data_bitmap);
    free(inode_bitmap);

    return 0;
}

int
newfs_write_superblock() {
    if (newfs_dev_write(0, &super, sizeof(struct newfs_super)) < 0) {
        perror("newfs_write_superblock: newfs_dev_write");
        return -1;
    }
    return 0;
}

int
newfs_flush_bitmaps() {
    if (newfs_dev_write(
        super.data_bitmap,
        data_bitmap,
        super.num_data_blk / 8
    ) < 0) {
        perror("newfs_flush_bitmaps: newfs_dev_write data_bitmap");
        return -1;
    }
    if (newfs_dev_write(
        super.inode_bitmap,
        inode_bitmap,
        super.num_inode / 8
    ) < 0) {
        perror("newfs_flush_bitmaps: newfs_dev_write inode_bitmap");
        return -1;
    } 
    return 0;
}

uint32_t
newfs_data_offset(uint32_t data_blk_idx) {
    return super.data + data_blk_idx * NEWFS_BLK_SIZE;
}

int
newfs_alloc_block() {
    // we got 4072 data blocks, thus we need 4072 bits in the bitmap,
    // which is 4072 / 8 = 509 bytes, occupying 1 block.
    
    // bit traversing
    // do not use sizeof(bitmap) as upper bound here
    // as it is actually a size of a pointer.
    for (int byte_idx = 0; byte_idx < sizeof(super.num_data_blk / 8); byte_idx++) {
        if (data_bitmap[byte_idx] != 0xFF) { // not fully used
            for (int bit_idx = 0; bit_idx < 8; bit_idx++) {
                if (!(data_bitmap[byte_idx] & (1 << bit_idx))) {
                    // found a free block
                    data_bitmap[byte_idx] |= (1 << bit_idx);
                    super.num_used_data_blk++;
                    return byte_idx * 8 + bit_idx;
                }
            }
        }
    }

    return -1;
}

// following 2 methods must be called with a buffer of size NEWFS_BLK_SIZE 
int
newfs_read_block(uint32_t block_idx, void* out_content) {
    uint32_t disk_offset = newfs_data_offset(block_idx);
    if (newfs_dev_read(
        disk_offset,
        out_content,
        NEWFS_BLK_SIZE
    ) < 0) {
        perror("newfs_read_block: newfs_dev_read");
        return -1;
    }
    return 0;
}

int
newfs_write_block(uint32_t block_idx, void* in_content) {
    uint32_t disk_offset = newfs_data_offset(block_idx);
    if (newfs_dev_write(
        disk_offset,
        in_content,
        NEWFS_BLK_SIZE
    ) < 0) {
        perror("newfs_write_block: newfs_dev_write");
        return -1;
    }
    return 0;
}

int
newfs_free_block(uint32_t block_idx) {
    // we do not clear the block content on disk,
    // cz we assume user's access is always legal.

    if (block_idx >= super.num_data_blk) {
        perror("newfs_free_block: invalid block index");
        return -1;
    }
    int byte_idx = block_idx / 8;
    int bit_idx = block_idx % 8;
    if (!(data_bitmap[byte_idx] & (1 << bit_idx))) {
        perror("newfs_free_block: block already free");
        return -1;
    }
    data_bitmap[byte_idx] &= ~(1 << bit_idx);
    super.num_used_data_blk--;
    return 0;
}

uint32_t
newfs_inode_offset(uint32_t ino) {
    return super.inodes + ino * sizeof(struct newfs_inode);
}

int
newfs_alloc_inode() {
    // 672 inodes -> 672 bits -> 84 bytes -> 1 block
    for (int byte_idx = 0; byte_idx < sizeof(super.num_inode / 8); byte_idx++) {
        if (inode_bitmap[byte_idx] != 0xFF) { // not fully used
            for (int bit_idx = 0; bit_idx < 8; bit_idx++) {
                if (!(inode_bitmap[byte_idx] & (1 << bit_idx))) {
                    // found a free inode
                    inode_bitmap[byte_idx] |= (1 << bit_idx);
                    super.num_used_inode++;

                    // initialize the inode on disk
                    struct newfs_inode ino_init;
                    ino_init.ino = byte_idx * 8 + bit_idx;
                    ino_init.size = 0;
                    ino_init.mode = 0;
                    for (int i = 0; i < BLK_PER_INODE; i++) {
                        ino_init.blk_index[i] = (uint32_t)-1;
                    }
                    if (newfs_flush_inode(&ino_init) < 0) {
                        perror("newfs_alloc_inode: newfs_flush_inode");
                        inode_bitmap[byte_idx] &= ~(1 << bit_idx);
                        super.num_used_inode--;
                        return -1;
                    }

                    // printf("\nnewfs_alloc_inode: allocated inode %u\n", ino_init.ino);
                    return byte_idx * 8 + bit_idx;
                }
            }
        }
    }
    return -1;
}

int
newfs_acquire_inode(
    struct newfs_inode* ino_buf,
    uint32_t ino
) {
    if (ino >= super.num_inode) {
        perror("newfs_acquire_inode: invalid inode number");
        return -1;
    }
    if (newfs_dev_read(
        newfs_inode_offset(ino),
        (void*)ino_buf,
        sizeof(struct newfs_inode)
    ) < 0) {
        perror("newfs_acquire_inode: newfs_dev_read");
        return -1;
    }
    return 0;
}

// must be called after modifying the inode content
int
newfs_flush_inode(struct newfs_inode* inode) {
    uint32_t disk_offset = newfs_inode_offset(inode->ino);
    if (newfs_dev_write(
        disk_offset,
        (void*)inode,
        sizeof(struct newfs_inode)
    ) < 0) {
        perror("newfs_flush_inode: newfs_dev_write");
        return -1;
    }
    return 0;
}

int
newfs_free_inode(uint32_t ino) {
    // we do not clear the inode content on disk,
    // cz we'll do that on allocation.

    if (ino >= super.num_inode) {
        perror("newfs_free_inode: invalid inode number");
        return -1;
    }
    int byte_idx = ino / 8;
    int bit_idx = ino % 8;
    if (!(inode_bitmap[byte_idx] & (1 << bit_idx))) {
        perror("newfs_free_inode: inode already free");
        return -1;
    }
    inode_bitmap[byte_idx] &= ~(1 << bit_idx);
    super.num_used_inode--;

    struct newfs_inode ino_tofree;
    if (newfs_acquire_inode(&ino_tofree, ino) < 0) {
        perror("INTERNAL ERROR\nnewfs_free_inode: newfs_acquire_inode");
        return -1;
    }
    
    for (int i = 0; i < BLK_PER_INODE; i++) {
        if (ino_tofree.blk_index[i] != (uint32_t)-1) {
            if (newfs_free_block(ino_tofree.blk_index[i]) < 0) {
                perror("newfs_free_inode: newfs_free_block");
                return -1;
            }
        }
    }

    // printf("\nnewfs_free_inode: freed inode %u\n", ino);

    return 0;
}


// Iterate the path, each component one by one.
// This function use ctx to store the current position in path,
// thus being reentrant.
// Returns a malloced string containing the next component,
// or NULL if no more component.
// The caller is responsible for freeing the returned string.
char*
newfs_niter(
    const char* path,
    char** ctx
) {
    if (*ctx == NULL) {
        // first call
        if (path == NULL || path[0] != '/') {
            return NULL;
        }
        *ctx = (char*)path + 1; // Start from the character after the leading '/'
    }

    while (**ctx == '/') {
        (*ctx)++;
    }
    if (**ctx == '\0') {
        return NULL;
    }

    const char* start = *ctx;
    while (**ctx != '/' && **ctx != '\0') {
        (*ctx)++;
    }

    size_t len = *ctx - start;
    char* component = (char*)malloc(len + 1);
    if (component == NULL) {
        return NULL;
    }
    
    strncpy(component, start, len);
    component[len] = '\0';
    
    return component;
}


// we delibrately set a dentry's size to 128 bytes,
// so the calculation should be rather easy, as no need
// to consider cross-block situation.
// ctx should be set to NULL to indicate the first call.
int
newfs_diriter(
    uint32_t ino,
    uint32_t* ctx,
    struct newfs_dentry* buf
) {
    struct newfs_inode dir_ino;
    if (newfs_acquire_inode(&dir_ino, ino) < 0) {
        perror("newfs_readdir: newfs_acquire_inode");
        return -1;
    }
    if ((dir_ino.mode & NEWFS_TYPE_DIR) == 0) {
        perror("newfs_readdir: not a directory");
        return -1;
    }

    uint32_t entries_per_block = NEWFS_BLK_SIZE / sizeof(struct newfs_dentry);
    uint32_t num_dentries = dir_ino.size / sizeof(struct newfs_dentry);

    if (ctx == NULL) {
        // first call
        *ctx = 0;
    }

    if (*ctx >= num_dentries) {
        // no more entries
        return -1;
    }

    uint32_t block_idx = *ctx / entries_per_block;
    uint32_t block_offset = (*ctx % entries_per_block) * sizeof(struct newfs_dentry);
    *ctx += 1;


    if (block_idx >= BLK_PER_INODE) {
        perror("newfs_readdir: invalid block index");
        return -1;
    }
    if (dir_ino.blk_index[block_idx] == (uint32_t)-1) {
        perror("newfs_readdir: block not allocated");
        return -1;
    }
    
    byte* block_buf = malloc(NEWFS_BLK_SIZE);
    if (block_buf == NULL) {
        perror("newfs_readdir: malloc");
        return -1;
    }
    if (newfs_read_block(
        dir_ino.blk_index[block_idx],
        block_buf
    ) < 0) {
        perror("newfs_readdir: newfs_read_block");
        free(block_buf);
        return -1;
    }

    memcpy(
        buf,
        block_buf + block_offset,
        sizeof(struct newfs_dentry)
    );

    free(block_buf);
    return 0;
}

// Returns the inode number of the target file if found.
// If -2 is returned, then parent does exist but target does not.
// If -1 is returned, then both parent and target do not exist.
// If parent_ino is not NULL, it will be set to the inode number
// of the parent directory of the target file.
// path must be an absolute path starting with '/'.
int
newfs_nlookup(
    const char* path,
    uint32_t* parent_ino
) {
    // printf("\n\nnewfs_nlookup: path=%s", path);

    // start from root
    uint32_t cur_parent_ino = -1;
    uint32_t cur_ino = NEWFS_ROOT_INO;
    char* name_ctx = NULL;
    char* component = NULL;
    struct newfs_dentry dentry_buf;

    while ((component = newfs_niter(path, &name_ctx)) != NULL) {
        // search component in cur_parent_ino
        cur_parent_ino = cur_ino;

        int found = 0;
        uint32_t diriter_ctx = 0;
        while (newfs_diriter(cur_parent_ino, &diriter_ctx, &dentry_buf) == 0) {
            if (strcmp(dentry_buf.name, component) == 0) {
                // found
                found = 1;
                cur_ino = dentry_buf.ino;
                break;
            }
        }
        free(component);
        if (!found) {
            // check whether current component is the last one
            char* next_component = newfs_niter(path, &name_ctx);
            if (next_component == NULL) {
                // last component, parent exists
                if (parent_ino) {
                    *parent_ino = cur_parent_ino;
                }
                return -2;
            } else {
                free(next_component);
                return -1;
            }
        }    
    }
    
    if (parent_ino) {
        *parent_ino = cur_parent_ino;
    }
    return cur_ino;    
}

// Append a dentry to the directory specified by dir_ino_num.
// Returns 0 on success, -1 on failure.
int
newfs_append_dent(
    uint32_t dir_ino,
    const char* name,
    uint32_t ino
) {
    struct newfs_inode dir_inode;
    if (newfs_acquire_inode(&dir_inode, dir_ino) < 0) {
        perror("newfs_append_dent: newfs_acquire_inode");
        return -1;
    }
    if ((dir_inode.mode & NEWFS_TYPE_DIR) == 0) {
        perror("newfs_append_dent: not a directory");
        return -1;
    }
    if (strlen(name) >= MAX_NAME_LEN) {
        perror("newfs_append_dent: name too long");
        return -1;
    }

    struct newfs_dentry new_dent;
    new_dent.ino = ino;
    strcpy(new_dent.name, name);
    uint32_t dent_offset = dir_inode.size; // append to the end
    uint32_t dent_block_idx = dent_offset / NEWFS_BLK_SIZE;
    uint32_t dent_block_offset = dent_offset % NEWFS_BLK_SIZE;

    if (dent_block_idx >= BLK_PER_INODE) {
        perror("newfs_append_dent: invalid block index");
        return -1;
    }

    if (dir_inode.blk_index[dent_block_idx] == (uint32_t)-1) {
        // need to allocate a new block
        int new_blk = newfs_alloc_block();
        if (new_blk < 0) {
            perror("newfs_append_dent: newfs_alloc_block");
            return -1;
        }
        dir_inode.blk_index[dent_block_idx] = new_blk;
        
    }
    dir_inode.size += sizeof(struct newfs_dentry);
    if (newfs_flush_inode(&dir_inode) < 0) {
        perror("newfs_append_dent: newfs_flush_inode");
        return -1;
    }

    byte* block_buf = malloc(NEWFS_BLK_SIZE);
    if (block_buf == NULL) {
        perror("newfs_append_dent: malloc");
        return -1;
    }

    if (newfs_read_block(dir_inode.blk_index[dent_block_idx], block_buf) < 0) {
        perror("newfs_append_dent: newfs_read_block");
        free(block_buf);
        return -1;
    }

    memcpy(block_buf + dent_block_offset, &new_dent, sizeof(struct newfs_dentry));

    if (newfs_write_block(dir_inode.blk_index[dent_block_idx], block_buf) < 0) {
        perror("newfs_append_dent: newfs_write_block");
        free(block_buf);
        return -1;
    }

    free(block_buf);
    return 0;
}

// Return a malloced string containing the parent path of the given path.
// User is responsible for freeing the returned string.
// NULL will be returned if the input path is invalid or memory allocation fails.
char*
newfs_parent_path(
    const char* path
) {
    if (path == NULL || path[0] != '/') {
        return NULL;
    }
    const char* last_slash = strrchr(path, '/');
    if (last_slash == path) {
        // parent is root
        char* parent = (char*)malloc(2);
        if (parent == NULL) {
            return NULL;
        }
        strcpy(parent, "/");
        return parent;
    }
    size_t len = last_slash - path;
    char* parent = (char*)malloc(len + 1);
    if (parent == NULL) {
        return NULL;
    }
    strncpy(parent, path, len);
    parent[len] = '\0';
    return parent;
}

// Extract the file name from the given path.
// The returned string is just a pointer to the original path,
// no memory allocation is performed.
char*
newfs_basename(
    const char* path   
) {
    if (path == NULL || path[0] != '/') {
        return NULL;
    }
    const char* last_slash = strrchr(path, '/');
    if (last_slash == NULL) {
        return NULL;
    }
    return (char*)(last_slash + 1);
}
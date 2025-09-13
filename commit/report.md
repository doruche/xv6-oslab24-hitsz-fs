## 简单的文件系统Demo
算是用来熟悉实验框架的简单示例，照着指导做就可以了。

## 实现青春版EXT2文件系统
这里实现了一个`newfs`文件系统，可以进行要求的挂载、卸载、创建和显示目录与文件的功能。实际编写的代码量大概800-900行。它的布局如下：

| BSIZE = 1024 B |
| Super(1) | Inode Map(1) | DATA Map(1) | INODE(21) | DATA(*) |

代码结构上，遵从这样的自底向上的设计：
- `ddriver_xxx()`：存储设备驱动接口，提供对存储设备的基本读写功能。这部分代码由实验框架提供。
- `newfs_dev_read()`和`newfs_dev_write()`：建立在驱动上一层的对存储设备读写的更方便的抽象，允许缓冲区为任意大小。
- `newfs_block_xxx()`系列函数：数据块操作函数，包括分配，释放，读写等。
- `newfs_inode_xxx()`系列函数：索引节点操作函数，包括分配，释放，读写等。同时管理索引节点的数据块。
- `newfs_dir_xxx()`系列函数：目录操作函数，包括创建目录项，查找目录项等。
- `newfs_xxx()`系列函数：实现最上层的fuse接口，包括挂载，卸载，创建文件/目录，显示目录等。
- 此外，还有一些辅助函数，如路径解析，块索引映射等等。

## 实现细节
- `newfs`的数据结构的大小是经过设计的。比如`inode`的大小为32字节，`dirent`的大小为128字节，这样一个数据块恰好可以存储32个`inode`或8个`dirent`。这大大简化了索引计算和数据块管理。同时，各数据结构基本没有冗余的字段，因此直接统一了内存和存储设备上的布局，避免了序列化和反序列化的开销(~~其实基本没有吧哈哈，还是太懒()~~)。
- `newfs`的缓存设计相当简单：并不对数据块本身缓存，而是仅仅缓存了超级块与两个位图。它们在挂载时被加载进内存，在卸载时写回存储设备。这样做大大简化了实现，但也带来了一些性能上的损失。

## 附注
不知为何，实验框架提供的`test.sh`脚本在我的环境下无法正常工作。不过手动执行测试脚本中给出的如下命令，是可以得到正确结果的。

- __mkdir__
```bash
mkdir ./tests/mnt/dir0
mkdir ./tests/mnt/dir0/dir0
mkdir ./tests/mnt/dir0/dir0/dir0
mkdir ./tests/mnt/dir1
```

- __touch__
```bash
touch ./tests/mnt/file0
touch ./tests/mnt/dir0/file0
touch ./tests/mnt/dir0/dir0/file0
touch ./tests/mnt/dir0/dir0/dir0/file0
touch ./tests/mnt/dir1/file0
```
- __ls__
```bash
mkdir ./tests/mnt/dir0
touch ./tests/mnt/file0
mkdir ./tests/mnt/dir0/dir1
mkdir ./tests/mnt/dir0/dir1/dir2
touch ./tests/mnt/dir0/dir1/dir2/file4
touch ./tests/mnt/dir0/dir1/dir2/file5
touch ./tests/mnt/dir0/dir1/dir2/file6
touch ./tests/mnt/dir0/dir1/file3
touch ./tests/mnt/dir0/file1

ls ./tests/mnt
ls ./tests/mnt/dir0
ls ./tests/mnt/dir0/dir1
ls ./tests/mnt/dir0/dir1/dir2
```

- __remount__
```bash
fusermount -u ./tests/mnt

ddriver -r
mkdir ./tests/mnt/dir0
mkdir ./tests/mnt/dir0/dir1
mkdir ./tests/mnt/dir0/dir1/dir2
touch ./tests/mnt/dir0/dir1/dir2/file4
touch ./tests/mnt/dir0/dir1/dir2/file5
touch ./tests/mnt/dir0/dir1/dir2/file6
fusermount -u ./tests/mnt

ls ./tests/mnt/dir0/dir1/dir2

ddriver -r
touch ./tests/mnt/hello
ls ./tests/mnt
fusermount -u ./tests/mnt
python3 ./tests/checkbm/checkbm.py -l ./include/fs.layout -r ./tests/checkbm/golden.json -n "hello"
```
struct file {
  enum { FD_NONE, FD_PIPE, FD_INODE, FD_DEVICE } type;
  int ref; // reference count
  char readable;
  char writable;
  struct pipe *pipe; // FD_PIPE
  struct inode *ip;  // FD_INODE and FD_DEVICE
  uint off;          // FD_INODE and FD_DEVICE
  short major;       // FD_DEVICE
  short minor;       // FD_DEVICE
};

#define major(dev)  ((dev) >> 16 & 0xFFFF)    
#define minor(dev)  ((dev) & 0xFFFF)
#define	mkdev(m,n)  ((uint)((m)<<16| (n)))

// in-memory copy of an inode
struct inode {
  uint dev;           // Device number
  uint inum;          // Inode number
  int ref;            // Reference count
  struct sleeplock lock; // protects everything below here
  int valid;          // inode has been read from disk?

  short type;         // copy of disk inode   |type of file (T_DIR, T_FILE, T_DEVICE), it's a short because in stat.h these are defined to be 1, 2 and 3|
  short major;        // major number = device identifier --> which driver handles this file
  short minor;        // minor number = part of device (disk1, disk2, etc) --> which specific device of that driver (i.e.: if the same driver manages multiple things, like multiple disks or multiple serial ports)
  short nlink;
  uint size;
  uint addrs[NDIRECT+2];
};

// map major device number to device functions.
struct devsw {
  int (*read)(struct file *, int, uint64, int);
  int (*write)(struct file *, int, uint64, int);
};

extern struct devsw devsw[];       //devsw[major] gives you the function pointers to the read/write handlers of the device

#define DISK      0
#define CONSOLE   1

// new device files for lab FS
#define NULLDEV   2
#define ZERO      3
#define RANDOM    4
#define UPTIME    5

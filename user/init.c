// init: The initial user-level program

#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fcntl.h"

char *argv[] = { "sh", 0 };

int
main(void)
{
  int pid, wpid;

  if(open("console", O_RDWR) < 0){
    mknod("console", 1, 1);
    open("console", O_RDWR);
  }

  // init is the first process to run on boot up, so the fd table is empty. we opened console so fd0 becomes console
  // doing dup(0) twices sets fd1 and fd2 to both the console, and they are used as stdin, stdout and stderr
  dup(0);  // stdout
  dup(0);  // stderr

  mkdir("dev");
  mknod("dev/null", 2, 1);
  mknod("dev/zero", 3, 1);
  mknod("dev/random", 4, 1);
  mknod("dev/uptime", 5, 1);

  for(;;){
    printf("init: starting sh\n");
    pid = fork();
    if(pid < 0){
      printf("init: fork failed\n");
      exit(1);
    }
    if(pid == 0){
      exec("sh", argv);
      printf("init: exec sh failed\n");
      exit(1);
    }

    for(;;){
      // this call to wait() returns if the shell exits,
      // or if a parentless process exits.
      wpid = wait((int *) 0);
      if(wpid == pid){
        // the shell exited; restart it.
        break;
      } else if(wpid < 0){
        printf("init: wait returned an error\n");
        exit(1);
      } else {
        // it was a parentless process; do nothing.
      }
    }
  }
}

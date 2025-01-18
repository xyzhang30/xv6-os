#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/syscall.h"


int main(int argc, char *argv[]){
    if (argc <= 1) {
        printf("Invalid input: please enter duration of timeout");
        exit(1);
    }
    
    int timeout = atoi(argv[1]); //number of seconds to timeout (from input)

    if (timeout <= 0){
        printf("Invalid input: timeout duration must a positive number.");
        exit(1);
    }

    sleep(timeout);
    exit(0);
}
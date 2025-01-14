#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/syscall.h"


int main(int argc, char *argv[]){
    if (argc != 1) {
        printf("Invalid argument.");
        exit(1);
    }

    int count = countsys();
    fprintf(1, "%d\n", count);
    exit(0);
}
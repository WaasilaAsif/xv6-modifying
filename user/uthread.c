#include "kernel/types.h"
#include "kernel/stat.h"

#include "user/user.h"

extern void thread_switch(uint64, uint64);
#define FREE 0
#define RUNNING 1
#define RUNNABLE 2
#define MAX_THREAD 4    

struct context
{
    /* data */
    uint64 ra;
    uint64 sp;
    uint64 s0;
    uint64 s1;
    uint64 s2;
    uint64 s3;
    uint64 s4;
    uint64 s5;
    uint64 s6;
    uint64 s7;
    uint64 s8;
    uint64 s9;
    uint64 s10;
    uint64 s11;

};

struct thread{
    char stack[8192];
    int state;
    struct context context;
};

struct thread all_thread[MAX_THREAD];
struct thread *current_thread;

int main() {
    printf("hello\n");
    exit(0);
}



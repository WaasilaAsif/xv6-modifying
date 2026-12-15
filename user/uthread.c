#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

extern void thread_switch(uint64, uint64);

#define FREE       0
#define RUNNING    1
#define RUNNABLE   2
#define MAX_THREAD 4
#define STACK_SIZE 8192

struct context {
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

struct thread {
    char stack[STACK_SIZE];
    int state;
    struct context context;
};

struct thread all_thread[MAX_THREAD];
struct thread *current_thread;

void thread_init(void)
{
    current_thread = &all_thread[0];
    current_thread->state = RUNNING;
}

int thread_create(void (*func)())
{
    int i;

    if (func == 0)
        return -1;

    for (i = 0; i < MAX_THREAD; i++) {
        if (all_thread[i].state == FREE)
            break;
    }

    if (i == MAX_THREAD)
        return -1;

    all_thread[i].state = RUNNABLE;

    all_thread[i].context.ra = (uint64)func;

    all_thread[i].context.sp =
        (uint64)(all_thread[i].stack + STACK_SIZE) & ~0xFUL;

    return 0;
}

int main(int argc, char *argv[])
{
    thread_init();          
    printf("hello\n");
    exit(0);
}
#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// xv6 loads user code at address 0, so whatever function sits there looks
// like NULL. This empty function takes that spot so real ones never do.
// (needs *(.text.first) in user/user.ld)
__attribute__((section(".text.first"), used, noinline))
void addr0_placeholder(void) { }

extern void thread_switch(uint64, uint64);

#define FREE       0
#define RUNNING    1
#define RUNNABLE   2
#define MAX_THREAD 4          // slot 0 is main, so 3 extra threads
#define STACK_SIZE 8192

// ORDER MATTERS: uthread_switch.S uses these offsets (ra=0, sp=8, s0=16 ... s11=104)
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
    void (*func)(void *);     // function the thread runs
    void *arg;                // argument passed to it
};

struct thread all_thread[MAX_THREAD];
struct thread *current_thread;

static void thread_schedule(void);

void thread_init(void)
{
    current_thread = &all_thread[0];   // main program becomes thread 0
    current_thread->state = RUNNING;
}

// every new thread starts here instead of directly in func, so that
// when func returns there's somewhere safe to go
static void thread_start(void)
{
    current_thread->func(current_thread->arg);
    current_thread->state = FREE;      // done, slot can be reused
    thread_schedule();                 // switch away, never comes back
}

// returns the thread's slot number, or -1 on error
int thread_create(void (*func)(void *), void *arg)
{
    int i;

    if (func == 0)
        return -1;                     // invalid input

    for (i = 1; i < MAX_THREAD; i++) { // skip slot 0 (main)
        if (all_thread[i].state == FREE)
            break;
    }

    if (i == MAX_THREAD)
        return -1;                     // table full

    struct thread *t = &all_thread[i];
    t->func = func;
    t->arg = arg;
    memset(&t->context, 0, sizeof(t->context));
    t->context.ra = (uint64)thread_start;
    t->context.sp = (uint64)(t->stack + STACK_SIZE) & ~0xFUL;
    t->state = RUNNABLE;

    return i;
}

// round-robin: pick the next RUNNABLE thread after the current one
static void thread_schedule(void)
{
    struct thread *next = 0;
    int start = current_thread - all_thread;

    for (int i = 1; i <= MAX_THREAD; i++) {
        struct thread *t = &all_thread[(start + i) % MAX_THREAD];
        if (t->state == RUNNABLE) {
            next = t;
            break;
        }
    }

    if (next == 0) {
        printf("thread_schedule: no runnable threads\n");
        exit(-1);
    }

    if (next != current_thread) {
        struct thread *prev = current_thread;
        next->state = RUNNING;
        current_thread = next;
        thread_switch((uint64)&prev->context, (uint64)&next->context);
    } else {
        current_thread->state = RUNNING;   // only one runnable, keep going
    }
}

void thread_yield(void)
{
    current_thread->state = RUNNABLE;
    thread_schedule();
}

// true while any thread other than main is still alive
int threads_left(void)
{
    for (int i = 1; i < MAX_THREAD; i++)
        if (all_thread[i].state != FREE)
            return 1;
    return 0;
}

// ---------- quick check that the merge works ----------
void worker(void *arg)
{
    char name = (char)(uint64)arg;
    for (int i = 0; i < 3; i++) {
        printf("thread %c: step %d\n", name, i);
        thread_yield();
    }
    printf("thread %c: done\n", name);
}

int main(int argc, char *argv[])
{
    thread_init();

    thread_create(worker, (void *)'A');
    thread_create(worker, (void *)'B');
    thread_create(worker, (void *)'C');

    while (threads_left())
        thread_yield();                // main waits by yielding

    printf("all threads finished\n");
    exit(0);
}
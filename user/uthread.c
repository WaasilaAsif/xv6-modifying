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
// run with: uthread 1 | uthread 2 | uthread 3 | uthread 4
static int my_slot(void) { return current_thread - all_thread; }

// main waits for every other thread by yielding until they're all done
static void run_all(void)
{
    while (threads_left())
        thread_yield();
}

// test 1: interleaving + stack isolation 
void worker(void *arg)
{
    char name = (char)(uint64)arg;
    int local = 0;   // lives on this thread's own stack
    struct thread *me = current_thread;
    int own = (char *)&local >= me->stack && (char *)&local < me->stack + STACK_SIZE;

    printf("thread %c (slot %d): local var on own stack? %s\n",
           name, my_slot(), own ? "yes" : "no");
    for (int i = 0; i < 3; i++) {
        printf("thread %c: step %d\n", name, i);
        local++;
        thread_yield();
    }
    // if stacks weren't separate, other threads would have messed this up
    printf("thread %c: done, local = %d (expected 3)\n", name, local);
}

void test_interleave(void)
{
    printf("test 1: interleaving\n");
    thread_create(worker, (void *)'A');
    thread_create(worker, (void *)'B');
    thread_create(worker, (void *)'C');
    run_all();
    printf("all threads finished\n");
}

// test 2: threads finishing at different times + slot reuse
struct job { char name; int steps; };
struct job jobs[] = { {'A', 1}, {'B', 3}, {'C', 5}, {'D', 2} };

void counted(void *arg)
{
    struct job *j = arg;
    for (int i = 1; i <= j->steps; i++) {
        printf("thread %c (slot %d): step %d of %d\n", j->name, my_slot(), i, j->steps);
        thread_yield();
    }
    printf("thread %c: finished\n", j->name);
}
void test_completion(void)
{
    printf("test 2: completion\n");
    thread_create(counted, &jobs[0]);   // A: 1 step
    thread_create(counted, &jobs[1]);   // B: 3 steps
    thread_create(counted, &jobs[2]);   // C: 5 steps

    int made_d = 0;
    while (threads_left()) {
        thread_yield();
        // once A's slot is free, reuse it for a new thread D
        if (!made_d && all_thread[1].state == FREE) {
            int id = thread_create(counted, &jobs[3]);
            printf("main: slot 1 is free again, created D in slot %d\n", id);
            made_d = 1;
        }
    }
    printf("all threads finished\n");
}
// test 3: full table + invalid input 
void quick(void *arg)
{
    printf("thread %d ran and finished\n", (int)(uint64)arg);
}
void test_limits(void)
{
    printf("test 3: table full + invalid input\n");
    for (int i = 1; i <= 3; i++)
        printf("create thread %d -> slot %d\n", i, thread_create(quick, (void *)(uint64)i));

    printf("create 4th (table full) -> %d (expected -1)\n", thread_create(quick, (void *)4));
    printf("create with NULL func   -> %d (expected -1)\n", thread_create(0, 0));

    run_all();
    printf("after all finished, create again -> slot %d (expected 1)\n",
           thread_create(quick, (void *)5));
    run_all();
    printf("done\n");
}
// test 4: blocking limitation 
void sleeper(void *arg)
{
    printf("A: calling pause(10) at tick %d\n", uptime());
    pause(10);   // xv6 sleep syscall, blocks the WHOLE process, not just this thread
    printf("A: woke up at tick %d\n", uptime());
}
void ticker(void *arg)
{
    for (int i = 0; i < 3; i++) {
        printf("B: step %d at tick %d\n", i, uptime());
        thread_yield();
    }
}
void test_blocking(void)
{
    printf("test 4: blocking syscall\n");
    thread_create(ticker, 0);
    thread_create(sleeper, 0);
    run_all();
    printf("done (B could not run while A was paused)\n");
}
// test 5: timing
void yielder(void *arg)
{
    int n = (int)(uint64)arg;
    for (int i = 0; i < n; i++)
        thread_yield();
}

void test_timing(int n)
{
    thread_create(yielder, (void *)(uint64)n);
    int start = uptime();
    for (int i = 0; i < n; i++)
        thread_yield();
    int end = uptime();
    run_all();
    printf("n=%d yields, elapsed ticks = %d\n", n, end - start);
}

int main(int argc, char *argv[])
{
    thread_init();

    int t = (argc > 1) ? atoi(argv[1]) : 1;
    switch (t) {
    case 1: test_interleave(); break;
    case 2: test_completion(); break;
    case 3: test_limits();     break;
    case 4: test_blocking();   break;
    case 5: test_timing(argc > 2 ? atoi(argv[2]) : 100000); break;
    default:
        printf("usage: uthread [1|2|3|4]\n");
        exit(1);
    }
    exit(0);
}
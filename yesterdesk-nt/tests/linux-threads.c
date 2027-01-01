/* A Linux process with four threads, for tests/task-manager-priority.c. */
#include <pthread.h>
#include <unistd.h>

static void *idle(void *arg)
{
    for (;;) pause();
    return NULL;
}

int main(void)
{
    pthread_t thread;
    for (int i = 0; i < 3; i++) pthread_create(&thread, NULL, idle, NULL);
    idle(NULL);
}

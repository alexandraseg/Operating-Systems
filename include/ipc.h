// header guards - prevent the same header from being included multiple times during compilation
#ifndef IPC_H
#define IPC_H

#include <stdio.h> // provides input/output like printf, scanf, fgets
#include <stdlib.h> // general utilities, memory allocation, program termination, like malloc, free, exit, rand
#include <string.h> // string manipulation like strlen, strcpy, strcmp, memset
#include <unistd.h> // POSIX os functions like fork, getpid, sleep, read, write

// System V IPC libraries
#include <sys/types.h> // system data types, e.g. pid_t
#include <sys/ipc.h> // general definitions for System V IPC
#include <sys/shm.h> // System V shared memory functions

#include <semaphore.h> // provides the POSIX semaphore interface
#include <stdatomic.h>
// #include <pthread.h> // creating and managing threads, pthread_create, pthread_join
// #include <sys/wait.h> // waiting for child processes (wait,(), waitpid())

#define MAX_MESSAGE_SIZE 1024

typedef struct {
    // sem_t must reside in shared memory so that different
    // processes can synchronize using the same semaphore

    sem_t empty; // initial value: 1 - buffer is available
    sem_t full; // initial value: 0 - no message is available

    // atomic provides safe concurrent access to that integer
    // the atomic operations are indivisible and properly synchronized according
    // to the selected memory ordering.
    // Each of the eight buffers now has its own shutdown flag.
    _Atomic int shutdown;
    char message[MAX_MESSAGE_SIZE];

} MessageBuffer;

// Each direction has its own buffer, so the two directions
// don't interfere with each other.
// I allocate just one shared-memory segment:
// SharedData *shared;
// and attach all processes to that. 
// Each process will access the buffers it needs.

typedef struct {
    MessageBuffer p1_to_enc1;
    MessageBuffer enc1_to_p1;

    MessageBuffer enc1_to_chan;
    MessageBuffer chan_to_enc1;

    MessageBuffer chan_to_enc2;
    MessageBuffer enc2_to_chan;

    MessageBuffer enc2_to_p2;
    MessageBuffer p2_to_enc2;

    double probability;
    int max_attempts;

    sem_t applications_done;  // Counts how many application processes have finished

} SharedData;

int send_message(MessageBuffer *buffer, const char *message);

int receive_message(MessageBuffer *buffer, char *message,
                    size_t message_size);

void shutdown_all(SharedData *shared);

#endif

// The sender will:
// sem_wait(&buffer->empty);
// // write msg
// sem_post(&buffer->full);

// The receiver will:
// sem_wait(&buffer->full);
// // Read message
// sem_post(&buffer->empty);

// sem initialization - the 1 means process-shared, rather than thread-shared only
// sem_init(&buffer->empty, 1, 1);
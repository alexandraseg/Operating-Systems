#include <stdio.h>
#include <sys/wait.h>
#include "ipc.h"
#include "enc.h"
#include "chan.h"
// a standard C header file that provides access to the var errno and error codes
// used by C library functions
#include <errno.h> 


// void enc1_process(SharedData *shared);

// Initializing the two semaphores of a buffer
int init_buffer(MessageBuffer *buffer) {

    // atomic_init() initializes the flag to 0, meaning shutdown has not been requested
    // we use atomic_init() rather than ordinary assignment because this is an atomic variable
    atomic_init(&buffer->shutdown, 0);

    if (sem_init(&buffer->empty, 1, 1) == -1) {
        perror("sem_init empty");
        return -1;
    }

    if (sem_init(&buffer->full, 1, 0) == -1) {
        perror("sem_init full");
        sem_destroy(&buffer->empty); // if initialization of full fails, i destroy empty, which was already initialized
        return -1;
    }

    return 0;
}

int main(int argc, char *argv[]) {

    double probability;
    int max_attempts;

    if (argc != 5 ||
        strcmp(argv[1], "-p") != 0 ||
        strcmp(argv[3], "-n") != 0) {

        printf("Usage: ./start -p <probability> -n <attempts>\n");
        return 1;
    }

    // Read probability
    char *endptr;

    errno = 0;
    probability = strtod(argv[2], &endptr);

    if (errno == ERANGE || endptr == argv[2] || *endptr != '\0' ||
        !(probability >= 0.0 && probability <= 1.0)) {

        printf("Invalid probability. It must be between 0 and 1.\n");
        return 1;
    }

    // Read maximum number of attempts
    errno = 0;
    long attempts = strtol(argv[4], &endptr, 10);

    if (errno == ERANGE || endptr == argv[4] || *endptr != '\0' ||
        attempts <= 0 || attempts > 2147483647L) {

        printf("Invalid number of attempts. It must be a positive integer.\n");
        return 1;
    }

    max_attempts = (int)attempts;

    printf("Probability: %.2f\n", probability);
    printf("Maximum attempts: %d\n", max_attempts);

    // printf("K22 - Operating Systems\n");
    // printf("Project environment is ready!\n");

    key_t key;
    int shmid;
    SharedData *shared;

    // Create shared memory
    // shmid = shmget(IPC_PRIVATE, sizeof(SharedData),
    //            IPC_CREAT | 0600);
    // IPC_PRIVATE: request a new shared-memory segment and returns its ID
    // This works when the processes are created using fork(), because children inherit
    // access to the parent's attached shared memory.

    // but P1 and P2 are started independently, so we need a way for all processes
    // to locate the same shared memory segment.

    // Generate a key for shared memory
    // ftok() generates a System V IPC key from a file path and a project identifier.
    // All independently launched processes can generate the same key and locate the same 
    // shared memory segment.
    key = ftok(".", 'K');

    if (key == -1) {
        perror("ftok");
        return 1;
    }

    // IPC_CREAT: create the segment
    // IPC_EXCL prevents accidentally reuisng an old shared memory segment
    // from a previous execution.
    // If an old segment exists, shmget() fails. We must remove the old segment before restarting.
    // proc.c will use the same ftok() key and call shmid = shmget(key, sizeof(SharedData), 0600);
    // it doesn't use IPC_CREAT: it expects the segment to have already been created by start
    // 0600: read/write permissions for the owner
    shmid = shmget(key, sizeof(SharedData),
                   IPC_CREAT | IPC_EXCL | 0600);

    if (shmid == -1) {
        perror("shmget");
        return 1;
    }

    // Attach shared memory
    // shmid: identifies the segment
    // NULL: let the os choose the attachment address
    // 0: default attachment flags
    shared = (SharedData *) shmat(shmid, NULL, 0); // returns a pointer to the shared memory

    if (shared == (void *) -1) {
        perror("shmat");
        shmctl(shmid, IPC_RMID, NULL);
        return 1;
    }

    printf("Shared memory created successfully!\n");
    printf("Shared memory ID: %d\n", shmid);

    // Store the configuration parameters in shared memory
    shared->probability = probability;
    shared->max_attempts = max_attempts;

    
    // Initialize 8 comminication buffers
    // Using an array of pointers instead of writing eight separate calls: init_buffer(&shared->p1_to_enc1); etc
    // Putting the addresses of the eight buffers into an array and use a loop.
    MessageBuffer *buffers[] = {
        &shared->p1_to_enc1,
        &shared->enc1_to_p1,
        &shared->enc1_to_chan,
        &shared->chan_to_enc1,
        &shared->chan_to_enc2,
        &shared->enc2_to_chan,
        &shared->enc2_to_p2,
        &shared->p2_to_enc2
    };

    // Initialize all buffers
    int i;

    for (i = 0; i < 8; i++) {
        if (init_buffer(buffers[i]) == -1) {
            // Destroy the buffers already initialized
            for (int j = 0; j < i; j++) {
                sem_destroy(&buffers[j]->empty);
                sem_destroy(&buffers[j]->full);
            }

            shmdt(shared);
            shmctl(shmid, IPC_RMID, NULL); // controls the shared-memory segment, including deleting it
            return 1;
        }
    }

    printf("All buffers initialized successfully!\n");

    // Initialize the semaphore that counts completed applications
    // The initial value is 0 because neither P1 nor P2 has finished yet.
    if (sem_init(&shared->applications_done, 1, 0) == -1) {
        perror("sem_init applications_done");

        for (int i = 0; i < 8; i++) {
            sem_destroy(&buffers[i]->empty);
            sem_destroy(&buffers[i]->full);
        }

        shmdt(shared);
        shmctl(shmid, IPC_RMID, NULL);
        return 1;
    }

    // Create the three child processes
    pid_t pids[3];

    char *process_names[] = {"ENC1", "ENC2", "CHAN"};

    for (int i = 0; i < 3; i++) {

        pids[i] = fork();

        if (pids[i] == -1) {
            perror("fork");
            return 1;
        }
        else if (pids[i] == 0) {
            // Child process
            printf("%s started. PID: %d\n", process_names[i], getpid());
            
            // because char *process_names[] = {"ENC1", "ENC2", "CHAN"};
            if (i == 0) {
                enc1_process(shared);
            }
            else if (i == 1) {
                enc2_process(shared);
            }
            else if (i == 2) {
                chan_process(shared, shared->probability);
            }

            // Detach child's shared-memory attachment
            shmdt(shared);
            return 0;
        }
        else {
            // Parent process
            printf("%s created. PID: %d\n", process_names[i], pids[i]);
        }
    }

    // we are now in hte parent process... only the parent performs the final cleanup
    // Wait for all three child processes
    for (int i = 0; i < 3; i++) {
        waitpid(pids[i], NULL, 0);
    }

    // Wait until both P1 and P2 have finished
    // Twice because each application will call sem_post() once when it finishes.
    // The parent needs to receive both signals.
    sem_wait(&shared->applications_done);
    sem_wait(&shared->applications_done);

    // Destroy the semaphores
    for (int i = 0; i < 8; i++) {
        sem_destroy(&buffers[i]->empty);
        sem_destroy(&buffers[i]->full);
    }

    sem_destroy(&shared->applications_done);

    // Detach parent's shared-memory attachment
    shmdt(shared);

    // Remove shared memory
    shmctl(shmid, IPC_RMID, NULL);

    // // removing it just as a test
    // // never destroy a semaphore while another process is still using it



    return 0;
}
#include <stdio.h>
#include <stdlib.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <unistd.h>
#include <pthread.h>

#include "proc.h" // defines proc_run() and includes ipc.h

// Information shared by the two threads of P1 or P2
typedef struct {
    SharedData *shared; // give both threads access to shared memory
    int process_number; // tells the threads whether they belong to P1 or P2
    sem_t response_sem; // allows the outgoing thread to wait until and ACK/NACK arrives
    char response[10]; // stores the response received by the incoming thread
} ProcContext;


void *proc_send(void *arg) {

    ProcContext *context = (ProcContext *)arg;

    MessageBuffer *outgoing_buffer;

    // Select the correct outgoing buffer
    if (context->process_number == 1) {
        outgoing_buffer = &context->shared->p1_to_enc1;
    } else {
        outgoing_buffer = &context->shared->p2_to_enc2;
    }

    char message[MAX_MESSAGE_SIZE];

    while (1) {

        printf("P%d - Enter message (TERM to quit): ",
               context->process_number);
        fflush(stdout);

        if (fgets(message, sizeof(message), stdin) == NULL) {
            break;
        }

        // Remove the newline character
        message[strcspn(message, "\n")] = '\0';

        // Send TERM without checksum or retransmission
        if (strcmp(message, "TERM") == 0) {
            send_message(outgoing_buffer, "TERM");
            break;
        }

        // Try to deliver the message
        int delivered = 0;

        for (int attempt = 1;
             attempt <= context->shared->max_attempts;
             attempt++) {

            printf("P%d: Sending attempt %d/%d\n",
                   context->process_number,
                   attempt,
                   context->shared->max_attempts);

            if (send_message(outgoing_buffer, message) == -1) {
                break;
            }

            // Wait until the incoming thread receives ACK or NACK
            if (sem_wait(&context->response_sem) == -1) {
                perror("sem_wait response");
                break;
            }

            if (strcmp(context->response, "ACK") == 0) {
                printf("P%d: Message delivered successfully.\n",
                       context->process_number);
                delivered = 1;
                break;
            }

            printf("P%d: Received NACK.\n", context->process_number);
        }

        if (!delivered) {
            printf("P%d: Message was not delivered after %d attempts.\n",
                   context->process_number,
                   context->shared->max_attempts);
        }
    }

    return NULL;
}


void *proc_receive(void *arg) {

    ProcContext *context = (ProcContext *)arg;

    MessageBuffer *incoming_buffer;

    // Select the correct incoming buffer
    if (context->process_number == 1) {
        incoming_buffer = &context->shared->enc1_to_p1;
    } else {
        incoming_buffer = &context->shared->enc2_to_p2;
    }

    char message[MAX_MESSAGE_SIZE];

    while (1) {

        // Wait for an incoming message
        if (receive_message(incoming_buffer, message,
                            sizeof(message)) == -1) {
            break;
        }

        // Check for termination
        if (strcmp(message, "TERM") == 0) {
            printf("P%d: Received TERM. Terminating.\n",
                   context->process_number);
            break;
        }

        // Check for ACK or NACK
        if (strcmp(message, "ACK") == 0 ||
            strcmp(message, "NACK") == 0) {

            strcpy(context->response, message);

            // Notify the outgoing thread
            sem_post(&context->response_sem);
        }

        // Otherwise, this is a normal incoming message
        else {
            printf("\nP%d received: %s\n",
                   context->process_number, message);
        }
    }

    return NULL;
}


// Attach P1 or P2 to the shared memory created by start
void proc_run(int process_number) {

    key_t key; // IPC key, an identifier used to locate an IPC resource. Will be assigned value using ftok()
    int shmid; // This stores the shared-memory identifier returned by shmget()
    SharedData *shared; // Pointer to our SharedData structure (messageBuffers, prob, max_attempts)

    // Generate the same key used by start
    // ".": the current working directory, which refers to an existing filesystem object
    // 'K': a project identifier, simply a character chosen, provided that all
    // participating processes use the same identifier. In main.c we also have that.
    // Both main.c and proc.c must generate the same key so that P1 and P2 can locate
    // the shared memory segment created by start.
    // main.c and proc.c must run from the same working directory, otherwise '.' may
    // refer to a different filesystem location and generate a different key.
    key = ftok(".", 'K');

    if (key == -1) {
        perror("ftok"); // without a valid key, we can't locate the shared memory
        exit(1);
    }

    // Locate the existing shared-memory segment
    // We don't use IPC_CREAT because main.c must create it first
    // P1 and P2 must connect to the segment that already exists
    // in main.c we have: shmget(key, sizeof(SharedData), IPC_CREAT | IPC_EXCL | 0600);
    shmid = shmget(key, sizeof(SharedData), 0600); // 0600: perimissions: read and write for the owner

    // shmget() only locates the shared-memory segment and returns its identifier
    // it doesn't give us a pointer that we can use to access the contents
    // that's what shmat does: attaches the shared-memory segment to the process's
    // virtual address space.

    if (shmid == -1) {
        perror("shmget");
        exit(1);
    }

    // Attach to shared memory
    // NULL: lets the os choose the virtual address
    // 0: default attachment flags
    // shmat returns a generic pointer (void *), so we cast it to (SharedData *)
    // because we want to treat the memory as our SharedData structure
    shared = (SharedData *)shmat(shmid, NULL, 0);

    if (shared == (void *)-1) {
        perror("shmat");
        exit(1);
    }

    printf("P%d connected successfully. PID: %d\n",
           process_number, getpid());

    // Initialize the application context
    ProcContext context;
    context.shared = shared;
    context.process_number = process_number;

    // Initialize a semaphore shared only between this process's threads
    // sem_init(sem_t *sem, int pshared, unsigned int value);
    // pshared: 0 = semaphore shared between threads of the same process
    // value: 0 = initial semaphore value, because there is no ACK or NACK waiting 
    // to be received. When the incoming thread receives one, it executes:
    // sem_post(&context->response_sem);
    // This increments the semaphore and wakes the outgoing thread, which is blocked
    // here: sem_wait(&context->response_sem);
    // we have two threads inside P1: proc_send and proc_receive and they
    // need to communicate through response_sem. 
    // They belong to the same process, so we use 0. It would be 1 if it was used 
    // by different processes like P1, ENC1, CHAN, as it is with semaphores in main.c
    if (sem_init(&context.response_sem, 0, 0) == -1) {
        perror("sem_init response");
        shmdt(shared);
        exit(1);
    }

    pthread_t send_thread;
    pthread_t receive_thread;

    // Create the outgoing thread
    pthread_create(&send_thread, NULL, proc_send, &context);

    // Create the incoming thread
    pthread_create(&receive_thread, NULL, proc_receive, &context);

    // Wait for both threads to finish
    pthread_join(send_thread, NULL);
    pthread_join(receive_thread, NULL);

    // Clean up
    sem_destroy(&context.response_sem);
    shmdt(shared);
}

int main(int argc, char *argv[]) {

    // Check that the user provided the process number
    if (argc != 2) {
        printf("Usage: ./proc <1|2>\n");
        return 1;
    }

    // Convert the argument to an integer
    int process_number = atoi(argv[1]);

    // Accept only P1 or P2
    if (process_number != 1 && process_number != 2) {
        printf("Invalid process number. Use 1 or 2.\n");
        return 1;
    }

    // Start the selected process
    proc_run(process_number);

    return 0;
}

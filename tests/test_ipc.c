#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include "ipc.h"

int main() {

    // Create shared memory for one message buffer
    MessageBuffer *buffer = mmap(NULL, sizeof(MessageBuffer),
                                 PROT_READ | PROT_WRITE,
                                 MAP_SHARED | MAP_ANONYMOUS, -1, 0);

    if (buffer == MAP_FAILED) {
        perror("mmap");
        return 1;
    }

    // Initialize the semaphores
    sem_init(&buffer->empty, 1, 1);
    sem_init(&buffer->full, 1, 0);

    // Create a child process
    pid_t pid = fork();

    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        // Child: sender
        char message[] = "Hello from the child!";

        printf("Sender: sending message...\n");

        send_message(buffer, message);

        printf("Sender: message sent!\n");

        munmap(buffer, sizeof(MessageBuffer));
        _exit(0);
    }
    else {
        // Parent: receiver
        char received_message[MAX_MESSAGE_SIZE];

        printf("Receiver: waiting for message...\n");

        receive_message(buffer, received_message, sizeof(received_message));

        printf("Receiver: received: %s\n", received_message);

        waitpid(pid, NULL, 0);
    }

    // Clean up
    sem_destroy(&buffer->empty);
    sem_destroy(&buffer->full);

    munmap(buffer, sizeof(MessageBuffer));

    return 0;
}
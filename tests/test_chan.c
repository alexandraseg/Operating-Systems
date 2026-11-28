
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include "chan.h"

int main() {

    // Create shared memory for testing
    SharedData *shared = mmap(NULL, sizeof(SharedData),
                              PROT_READ | PROT_WRITE,
                              MAP_SHARED | MAP_ANONYMOUS, -1, 0);

    if (shared == MAP_FAILED) {
        perror("mmap");
        return 1;
    }

    // Initialize the four buffers used by CHAN
    MessageBuffer *buffers[] = {
        &shared->enc1_to_chan,
        &shared->chan_to_enc2,
        &shared->enc2_to_chan,
        &shared->chan_to_enc1
    };

    for (int i = 0; i < 4; i++) {
        sem_init(&buffers[i]->empty, 1, 1);
        sem_init(&buffers[i]->full, 1, 0);
    }

    // Create CHAN process
    pid_t pid = fork();

    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid == 0) {
        chan_process(shared, 1.0);
        munmap(shared, sizeof(SharedData));
        _exit(0);
    }

    char received[MAX_MESSAGE_SIZE];

    // Test direction ENC1 -> CHAN -> ENC2
    printf("Testing ENC1 -> CHAN -> ENC2\n");

    send_message(&shared->enc1_to_chan, "HELLO:372");
    receive_message(&shared->chan_to_enc2, received, sizeof(received));

    printf("Received: %s\n", received);

    // Test direction ENC2 -> CHAN -> ENC1
    printf("\nTesting ENC2 -> CHAN -> ENC1\n");

    send_message(&shared->enc2_to_chan, "WORLD:392");
    receive_message(&shared->chan_to_enc1, received, sizeof(received));

    printf("Received: %s\n", received);

    // Send TERM in both directions
    send_message(&shared->enc1_to_chan, "TERM");
    send_message(&shared->enc2_to_chan, "TERM");

    receive_message(&shared->chan_to_enc2, received, sizeof(received));
    printf("\nENC2 received: %s\n", received);

    receive_message(&shared->chan_to_enc1, received, sizeof(received));
    printf("ENC1 received: %s\n", received);

    // Wait for CHAN to terminate
    waitpid(pid, NULL, 0);

    // Clean up
    for (int i = 0; i < 4; i++) {
        sem_destroy(&buffers[i]->empty);
        sem_destroy(&buffers[i]->full);
    }

    munmap(shared, sizeof(SharedData));

    return 0;
}

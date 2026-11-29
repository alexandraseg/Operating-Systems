#include <stdio.h>
#include <string.h>
#include "ipc.h"


int send_message(MessageBuffer *buffer, const char *message) {

    // we check the flag before waiting: perhaps shutdown has already started
    if (atomic_load(&buffer->shutdown)) {
        return -1;
    }

    // Check that the message fits in the buffer
    if (strlen(message) >= MAX_MESSAGE_SIZE) {
        return -1;
    }

    // Wait until the buffer is empty
    if (sem_wait(&buffer->empty) == -1) {
        perror("sem_wait empty");
        return -1;
    }

    // Check again after waking up: perhaps shutdown started while this thread was blocked
    if (atomic_load(&buffer->shutdown)) {
        return -1;
    }

    // Copy the message into shared memory
    strcpy(buffer->message, message);

    // Notify the receiver that a message is available
    if (sem_post(&buffer->full) == -1) {
        perror("sem_post full");
        return -1;
    }

    return 0;
}


int receive_message(MessageBuffer *buffer, char *message,
                    size_t message_size) {

    if (atomic_load(&buffer->shutdown)) {
        return -1;
    }

    // Wait until a message is available
    if (sem_wait(&buffer->full) == -1) {
        perror("sem_wait full");
        return -1;
    }

    // Check again after waking up.
    if (atomic_load(&buffer->shutdown)) {
        return -1;
    }

    // Check that the destination array is large enough
    size_t length = strlen(buffer->message);

    if (length >= message_size) {
        sem_post(&buffer->empty);
        return -1;
    }

    // Copy the message from shared memory
    strcpy(message, buffer->message);

    // Notify the sender that the buffer is available again
    if (sem_post(&buffer->empty) == -1) {
        perror("sem_post empty");
        return -1;
    }

    return 0;
}

void shutdown_all(SharedData *shared) {


    // array of pointers to our eight message buffers 
    // pointers, as we want to access and modify the actual buffers inside shared memory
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

    int number_of_buffers = 8;

    // First, mark all buffers as shutting down.
    for (int i = 0; i < number_of_buffers; i++) {
        atomic_store(&buffers[i]->shutdown, 1);
    }

    // Then wake threads waiting on these buffers.
    // A sender might be blocked on empty, waiting for space
    // A receiver might be blocked on full, waiting for a message
    // We post both so that either kind of waiting thread can wake up
    for (int i = 0; i < number_of_buffers; i++) {

        sem_post(&buffers[i]->empty);
        sem_post(&buffers[i]->full);
    }
}
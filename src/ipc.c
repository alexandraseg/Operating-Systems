#include <stdio.h>
#include <string.h>
#include "ipc.h"


int send_message(MessageBuffer *buffer, const char *message) {

    // Check that the message fits in the buffer
    if (strlen(message) >= MAX_MESSAGE_SIZE) {
        return -1;
    }

    // Wait until the buffer is empty
    if (sem_wait(&buffer->empty) == -1) {
        perror("sem_wait empty");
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

    // Wait until a message is available
    if (sem_wait(&buffer->full) == -1) {
        perror("sem_wait full");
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
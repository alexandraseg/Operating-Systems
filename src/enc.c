#include <stdio.h>
#include <pthread.h>
#include "enc.h"
#include <unistd.h> // because getpid is declared here
// // POSIX os functions like fork, getpid, sleep, read, write


// Simple error-detection checksum: additive checksum.
// For every character, we adds its ASCII value to a running total and we append the checksum
// to the original message.
// e.g. HELLO. H=72, E=69, L=76, L=76, 0=79. Total = 372
// appending the checksum to the original message: HELLO:372

// NOTE1: two different messages may have the same checksum, e.g. AB = 65+66 = 131, while BA = 66 + 65 = 131.
// So, it doesn't find out all the alterations.

// NOTE2: CHAN may corrupt both parts in such a way that the new
// checksum happens to match the corrupted text; this is called a checksum collision / undetected error.
// Additive checksum is simple, but it cannot detect every possible combination of errors.

// In C, you get the ASCII value of a character simply by using the characted as a number.
// unsigned char: ensures that each character is treated as a non-negative byte value
// (0-255), avoiding problems with signed char values.

unsigned long calculate_checksum(const char *message) {

    unsigned long checksum = 0;

    for (int i = 0; message[i] != '\0'; i++) {
        checksum += (unsigned char) message[i];
    }

    return checksum;
}

// message: the original text
// result: where we store the text with the checksum
// result_size: the available size of the destination buffer
// snprintf() prevents writing beyond the destination buffer

void append_checksum(const char *message, char *result, size_t result_size) {
    unsigned long checksum = calculate_checksum(message);

    snprintf(result, result_size, "%s:%lu", message, checksum);
}


// received_message, e.g. "HELLO:424", const char because we only need to read it, not modify it
// original_message: an empty character array where we'll store the extracted text, e.g. "HELLO"
// message_size: the capacity of that array
int verify_checksum(const char *received_message, char *original_message,
                    size_t message_size) {
    
    // using strrchr() rather than strchr() because it finds the last colon.
    // strrcher() searches for the last occurrence of a particular character in a string
    // here we search for ':'
    // That allows the original text to contain colons too, e.g."HELLO:WORLD:324"
    char *separator = strrchr(received_message, ':');


    // If there is no colon, we can't identify where the original text ends
    // and the checksum begins. We return 0, meaning invalid message.
    if (separator == NULL) {
        return 0;
    }

    // Using strtoul() to convert the checksum from a string (e.g. "463" into an unsigned integer)
    // separator + 1: moves the pointer one character forward, skipping :, so it points to "324"
    // we aren't interested in where the conversion stops.
    // 10 tells the function to interpret the number as decimal (base 10)
    unsigned long received_checksum = strtoul(separator + 1, NULL, 10);

    // received_message points to the beginning
    // separator points to the colon
    // subtracting them gives the number of characters before the colon
    size_t text_length = separator - received_message;

    // if the destination array isn't large enough (message_size = the capacity of that array)
    // we return 0 rather than risk writing outside its boundaries
    if (text_length >= message_size) {
        return 0;
    }

    // memcpy() copies a specified number of bytes from one memory location to another
    // but it doesn't add the terminating character '\0'
    // in 'HELLO', since text_length is 5, original_message[5]='\0'
    // now original_message is a properly terminated C string
    // calculate_checksum() expects a C string
    memcpy(original_message, received_message, text_length);
    original_message[text_length] = '\0';

    // Calculate the checksum again
    unsigned long calculated_checksum =
        calculate_checksum(original_message);

    if (calculated_checksum == received_checksum) {
        return 1; // Checksum matches. Message is valid.
    }

    return 0; // Checksum doesn't match, or the message has an invalid format.
}

void *enc1_send(void *arg) {

    SharedData *shared = (SharedData *)arg;

    char original_message[MAX_MESSAGE_SIZE];
    char encoded_message[MAX_MESSAGE_SIZE];

    printf("ENC1 outgoing thread started. PID: %d\n", getpid());

    // while (1) means ENC1 keeps waiting for new messages. 
    // Later, will terminate properly when it receives TERM.
    while (1) {

        // Receive the original message from P1
        // Receive_message() blocks at sem_wait until a message arrives
        if (receive_message(&shared->p1_to_enc1,
                            original_message,
                            sizeof(original_message)) == -1) {
            // receive_message() returns -1 when shutdown has started or due to a semaphore or buffer error
            break; 
        }

        // TERM is a control message, so don't calculate a checksum.
        if (strcmp(original_message, "TERM") == 0) {

            if (send_message(&shared->enc1_to_chan, "TERM") == -1) {
                break;
            }

            break;
        }

        // Calculate and append the checksum
        append_checksum(original_message, encoded_message,
                        sizeof(encoded_message));

        // Send the encoded message to CHAN
        if (send_message(&shared->enc1_to_chan, encoded_message) == -1) {
            break;
        }
    }

    return NULL;
}



void *enc1_receive(void *arg) {

    SharedData *shared = (SharedData *)arg;

    char received_message[MAX_MESSAGE_SIZE];
    char original_message[MAX_MESSAGE_SIZE];

    printf("ENC1 incoming thread started. PID: %d\n", getpid());

    while (1) {

        // Receive a message from CHAN
        if (receive_message(&shared->chan_to_enc1,
                            received_message,
                            sizeof(received_message)) == -1) {
            break;
        }

        // Check for termination
        if (strcmp(received_message, "TERM") == 0) {

            if (send_message(&shared->enc1_to_p1, "TERM") == -1) {
                break;
            }

            break;
        }

        // Check whether this is an ACK or NACK for a message sent by P1
        if (strcmp(received_message, "ACK") == 0 ||
            strcmp(received_message, "NACK") == 0) {

            if (send_message(&shared->enc1_to_p1,
                            received_message) == -1) {
                break;
            }
        }

        // Otherwise, this is an incoming data message
        else {

            if (verify_checksum(received_message, original_message,
                                sizeof(original_message))) {

                // Deliver the original message to P1
                send_message(&shared->enc1_to_p1, original_message);

                // Inform the sender that the message was received correctly
                send_message(&shared->enc1_to_chan, "ACK");

                printf("ENC1: Message verified successfully.\n");
            }

            else {

                // Discard the corrupted message and request retransmission
                send_message(&shared->enc1_to_chan, "NACK");

                printf("ENC1: Message corrupted. Checksum mismatch.\n");
            }
        }
    }

    return NULL;
}



void enc1_process(SharedData *shared) {

    pthread_t send_thread;
    pthread_t receive_thread;

    // Create the outgoing thread
    // &send_thread: address where the thread ID will be stored
    // NULL: default thread attributes
    // enc1_send: function that the new thread will execute
    // shared: argument passed to that function
    pthread_create(&send_thread, NULL, enc1_send, shared);

    // Create the incoming thread
    pthread_create(&receive_thread, NULL, enc1_receive, shared);

    // Wait for both threads to finish
    // Without pthread_join(), enc1_process() could return and the ENC1 process
    // could terminate while its threads are still working.
    pthread_join(send_thread, NULL); // NULL means we don't need to collect a return value from the thread
    pthread_join(receive_thread, NULL);
}

void *enc2_send(void *arg) {

    SharedData *shared = (SharedData *)arg;

    char original_message[MAX_MESSAGE_SIZE];
    char encoded_message[MAX_MESSAGE_SIZE];

    printf("ENC2 outgoing thread started. PID: %d\n", getpid());

    while (1) {

        // Receive the original message from P2
        if (receive_message(&shared->p2_to_enc2,
                            original_message,
                            sizeof(original_message)) == -1) {
            break;
        }

        // TERM is a control message, so do not calculate a checksum.
        if (strcmp(original_message, "TERM") == 0) {

            if (send_message(&shared->enc2_to_chan, "TERM") == -1) {
                break;
            }

            break;
        }

        // Calculate and append the checksum
        append_checksum(original_message, encoded_message,
                        sizeof(encoded_message));

        // Send the encoded message to CHAN
        if (send_message(&shared->enc2_to_chan, encoded_message) == -1) {
            break;
        }
    }

    return NULL;
}



void *enc2_receive(void *arg) {

    SharedData *shared = (SharedData *)arg;

    char received_message[MAX_MESSAGE_SIZE];
    char original_message[MAX_MESSAGE_SIZE];

    printf("ENC2 incoming thread started. PID: %d\n", getpid());

    while (1) {

        // Receive a message from CHAN
        if (receive_message(&shared->chan_to_enc2,
                            received_message,
                            sizeof(received_message)) == -1) {
            break;
        }

        // Check for termination
        if (strcmp(received_message, "TERM") == 0) {

            if (send_message(&shared->enc2_to_p2, "TERM") == -1) {
                break;
            }

            break;
        }

        // Check whether this is an ACK or NACK for a message sent by P2
        if (strcmp(received_message, "ACK") == 0 ||
            strcmp(received_message, "NACK") == 0) {

            if (send_message(&shared->enc2_to_p2,
                             received_message) == -1) {
                break;
            }
        }

        // Otherwise, this is an incoming data message
        else {

            if (verify_checksum(received_message, original_message,
                                sizeof(original_message))) {

                // Deliver the original message to P2
                if (send_message(&shared->enc2_to_p2,
                                 original_message) == -1) {
                    break;
                }

                // Inform the sender that the message was received correctly
                if (send_message(&shared->enc2_to_chan, "ACK") == -1) {
                    break;
                }

                printf("ENC2: Message verified successfully.\n");
            }

            else {

                // Discard the corrupted message and request retransmission
                if (send_message(&shared->enc2_to_chan, "NACK") == -1) {
                    break;
                }

                printf("ENC2: Message corrupted. Checksum mismatch.\n");
            }
        }
    }

    return NULL;
}


void enc2_process(SharedData *shared) {

    pthread_t send_thread;
    pthread_t receive_thread;

    // Create the outgoing thread
    pthread_create(&send_thread, NULL, enc2_send, shared);

    // Create the incoming thread
    pthread_create(&receive_thread, NULL, enc2_receive, shared);

    // Wait for both threads
    pthread_join(send_thread, NULL);
    pthread_join(receive_thread, NULL);
}
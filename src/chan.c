#include <stdio.h>
#include <stdlib.h> // for rand, srand, rand_max
#include <string.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include "chan.h"


// Structure containing the information needed by each CHAN thread
typedef struct {
    MessageBuffer *input; // e.g. CHAN receives messages from shared->enc1_to_chan
    MessageBuffer *output; // the buffer where the thread forwards messages, e.g. shared->chan_to_enc2
    double probability; // the p that each character will be corrupted, double for real number
} ChanThreadArgs; // typedef struct in order to use the shorter name instead of struct ChanTh...


// Replace characters randomly with probability p
void corrupt_message(char *message, double probability) {

    // TERM, ACK and NACK must never be corrupted
    // strcmp compares two strings and returns 0 if they are identical, negative if they differ
    if (strcmp(message, "TERM") == 0 ||
        strcmp(message, "ACK") == 0 ||
        strcmp(message, "NACK") == 0) {
        return;
    }

    // Examine every character, including the checksum
    for (int i = 0; message[i] != '\0'; i++) {

        // rand() generates a pseudo-random integer between 0 and RAND_MAX
        // RAND_MAX Is a constant defined in stdlib.h, representing the maximum value returned
        // by rand().
        // e.g. rand()=25000, RAND_MAX-32767, random_probability = 25000/32767 = 0.763
        double random_probability = (double)rand() / RAND_MAX; // cast converts integer into double / floating-point

        // if random_prob < prob we corrupt the character
        if (random_probability < probability) {

            char new_char;

            // Generate a different printable ASCII character
            // The ASCII codes for printable characters range from 32 (space) to 126 (~)
            // There are 95 possible characters in this range: rand() % 95 produces a number
            // between 0 and 94
            // adding 32 produces a number between 32 and 126
            // and since new_char is a char, the numeric value is stored as a character, e.g. 65 -> A
            do {
                new_char = 32 + rand() % 95;
            } while (new_char == message[i]);

            message[i] = new_char; // replace the original character
        }
    }
}


// Receive, corrupt and forward messages
// void * because it is a pthread function. POSIX threads expect 
// the function passed to pthread_create() to have this signature:
// void *function(void *arg)
void *chan_forward(void *arg) {

    // pthread_create() accepts a generic pointer (void *)
    // we know that we passed a pointer to a ChanThreadArgs structure, so we convert it
    // back to the correct type
    // and we can access its fields: args->input etc similar to (*args).input
    // type cacsting

    ChanThreadArgs *args = (ChanThreadArgs *)arg;

    // local character array where the thread will temporarily store the msg it receives
    char message[MAX_MESSAGE_SIZE];

    // infinite loop: CHAN needs to keep receiving and forwarding messages.
    while (1) {

        // Receive a message. We call the function from ipc.c. It vlocks at sem_wait()
        // until a message becomes available.
        if (receive_message(args->input, message, sizeof(message)) == -1) {
            break; //exits the entire while loop
        }

        // Corrupt the message with probability p
        corrupt_message(message, args->probability);

        // Forward the message
        // args->output points to shared->chan_to_enc2 or 1
        if (send_message(args->output, message) == -1) {
            break;
        }

        // Forward TERM and then terminate this thread
        if (strcmp(message, "TERM") == 0) {
            break;
        }
    }

    return NULL;
}


// CHAN process
void chan_process(SharedData *shared, double probability) {

    // We need to threads because CHAN must handle both communication directions
    // simultaneously
    // Thread 1: ENC1 -> CHAN -> ENC2
    // Thread 2: ENC2 -> CHAN -> ENC1
    pthread_t thread1;
    pthread_t thread2;

    ChanThreadArgs args1 = {
        &shared->enc1_to_chan, // input
        &shared->chan_to_enc2, // output
        probability
    };

    ChanThreadArgs args2 = {
        &shared->enc2_to_chan,
        &shared->chan_to_enc1,
        probability
    };

    // Initialize the random number generator
    // It sets the starting point (seed) of the pseudo-random sequence
    // rand() generates numbers | this is inside the corrupt_message()
    // NOTE: rand() uses shared internal state, so two threads calling it concurrently 
    // can raise thread-safety concerns. 
    // So we should eventually use a thread-safe random generator 
    // or protect access with a mutex.
    srand(time(NULL) ^ getpid());

    // Create the two communication threads
    pthread_create(&thread1, NULL, chan_forward, &args1);
    pthread_create(&thread2, NULL, chan_forward, &args2);

    // Wait for both threads to finish
    pthread_join(thread1, NULL);
    pthread_join(thread2, NULL);
}

#include <stdio.h>
#include "enc.h"

int main() {
    char message[] = "HELLO";
    char encoded[1024];
    char decoded[1024];

    append_checksum(message, encoded, sizeof(encoded));

    printf("Encoded message: %s\n", encoded);

    if (verify_checksum(encoded, decoded, sizeof(decoded))) {
        printf("Valid message: %s\n", decoded);
    } else {
        printf("Invalid message!\n");
    }

    return 0;
}
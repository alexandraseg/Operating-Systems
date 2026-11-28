#ifndef ENC_H
#define ENC_H

#include "ipc.h"

// this header declares the functions that main.c will call

void enc1_process(SharedData *shared);
void enc2_process(SharedData *shared);

unsigned long calculate_checksum(const char *message);

void append_checksum(const char *message, char *result, size_t result_size);

int verify_checksum(const char *received_message, char *original_message,
                    size_t message_size);

#endif
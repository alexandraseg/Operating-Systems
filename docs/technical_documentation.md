# Technical Documentation
## Bidirectional Message Communication System

### 1. Introduction

This project implements a bidirectional message communication system in C using five independent processes: P1, ENC1, CHAN, ENC2 and P2. The application processes P1 and P2 allow users to exchange text messages. ENC1 and ENC2 add and verify checksums, while CHAN simulates transmission errors by randomly changing characters.

The system supports retransmission when an error is detected and uses the special control message `TERM` to request termination. The implementation combines System V shared memory, POSIX unnamed semaphores and POSIX threads.

### 2. System Architecture

The five processes form the following communication chain:

```text
P1 <-> ENC1 <-> CHAN <-> ENC2 <-> P2
```

Communication is bidirectional. P1 sends messages through ENC1, CHAN and ENC2 to P2; P2 uses the reverse path to send messages to P1.

- **P1 and P2:** Read keyboard input, send messages, handle ACK/NACK responses and display incoming messages.
- **ENC1 and ENC2:** Append checksums to outgoing messages, verify incoming messages and forward valid original text to the application.
- **CHAN:** Forwards messages in both directions and randomly corrupts data-message characters according to probability `p`. It forwards `TERM`, `ACK` and `NACK` unchanged.

The `start` program creates the shared-memory segment, initializes the buffers and semaphores, and creates ENC1, ENC2 and CHAN using `fork()`. P1 and P2 are launched separately and attach to the existing shared-memory segment.

### 3. Inter-Process Communication and Synchronization

#### 3.1 Shared memory

The program creates one System V shared-memory segment containing a `SharedData` structure. It stores the configuration parameters and eight directional message buffers:

1. P1 to ENC1
2. ENC1 to P1
3. ENC1 to CHAN
4. CHAN to ENC1
5. CHAN to ENC2
6. ENC2 to CHAN
7. ENC2 to P2
8. P2 to ENC2

Each buffer contains a message array, two semaphores (`empty` and `full`) and an atomic shutdown flag. The maximum message-buffer size is defined by `MAX_MESSAGE_SIZE` (1024 bytes).

The `start` process generates a key with `ftok()`, creates the segment with `shmget()` and attaches it with `shmat()`. P1 and P2 use the same key to locate and attach to the segment. Consequently, all processes must be launched from the same working directory.

#### 3.2 Semaphore-based buffer access

Each message buffer uses two process-shared POSIX unnamed semaphores:

- `empty` is initialized to 1, indicating that the buffer is available.
- `full` is initialized to 0, indicating that no message is available.

A sender waits on `empty`, copies the message into the buffer and posts `full`. A receiver waits on `full`, copies the message out and posts `empty`. The `sem_wait()` calls block when the required condition is unavailable; the implementation does not poll buffer state using busy waiting.

The semaphores are initialized with `pshared = 1`, allowing synchronization between processes sharing the memory segment. Each application process also has a local semaphore, `response_sem`, initialized with `pshared = 0`. It coordinates the two threads within that application: the receiving thread posts it when an ACK or NACK arrives, and the sending thread waits on it before deciding whether to retransmit.

### 4. Message Processing and Error Detection

#### 4.1 Checksum calculation

ENC1 and ENC2 use a simple additive checksum. The checksum is calculated by adding the unsigned byte values of all characters in the original message:

```text
checksum = sum of the character values
```

The checksum is appended after a colon. For example, the checksum of `HELLO` is 372, so the transmitted message becomes:

```text
HELLO:372
```

The receiving ENC process locates the last colon, extracts the original text and the received checksum, and calculates the checksum of the extracted text again. If the two values match, the message is accepted; otherwise, it is rejected.

An additive checksum is simple, but it cannot detect every possible alteration. Different messages can have the same sum, and some combinations of changes to the text and checksum may produce an undetected error.

#### 4.2 Channel corruption

CHAN examines each character of a data message, including the appended checksum. For each character, it generates a pseudo-random value and compares it with `p`. If the value is below `p`, the character is replaced by a different printable ASCII character.

The control messages `TERM`, `ACK` and `NACK` are forwarded unchanged. This allows control and termination messages to operate even when data-message corruption is enabled.

#### 4.3 ACK, NACK and retransmission

When an ENC process receives a data message:

- If the checksum is valid, it forwards the original text to the application and sends `ACK` back through CHAN.
- If the checksum is invalid, it discards the message and sends `NACK` back through CHAN.

The sending application retains the original text and waits for a response. After `ACK`, it reports successful delivery and can accept another message. After `NACK`, it retransmits the same message. The maximum number of transmission attempts, including the first attempt, is configured by `-n`. If all attempts fail, the application informs the user.

### 5. Threads and Concurrent Operation

P1 and P2 each create two threads:

- The **sending thread** reads keyboard input, sends messages and waits for ACK/NACK responses.
- The **receiving thread** waits for incoming messages, displays them and handles control responses.

This separation allows an application to receive messages while its sending thread is waiting for keyboard input or an acknowledgement.

ENC1 and ENC2 also create two threads each: one handles outgoing messages from the local application, and the other handles incoming messages from CHAN. CHAN creates two forwarding threads, one for each direction. Both directions can therefore be handled concurrently.

Threads within the same process share that process's address space. Communication between different processes takes place through the shared-memory buffers and their process-shared semaphores.

### 6. Termination and Resource Cleanup

The special message `TERM` requests termination. It is sent without a checksum and forwarded unchanged through the communication chain. When the other application receives `TERM`, it initiates the global shutdown procedure.

Each message buffer has an atomic shutdown flag. The `shutdown_all()` function sets all eight flags and posts both semaphores (`empty` and `full`) in every buffer. This wakes threads that may be blocked while waiting for an available buffer or an incoming message. After waking, the send and receive functions check the shutdown flag and return instead of continuing normal communication.

The receiving thread in the application also cancels its local sending thread, which may be blocked waiting for keyboard input or an ACK/NACK response. The application joins its threads and signals completion through `applications_done`.

The parent `start` process waits for ENC1, ENC2 and CHAN to finish, and then waits for both application processes to report completion. It destroys the semaphores, detaches from shared memory and removes the shared-memory segment.

### 7. Compilation and Execution

From the project directory, compile the two executables with:

```bash
make
```

Start the communication system with a corruption probability and a maximum number of attempts. For example:

```bash
./start -p 0.1 -n 5
```

Then, from two other terminals opened in the same project directory, launch the application processes:

```bash
./proc 1
```

```bash
./proc 2
```

The probability `p` must be between 0 and 1, and the maximum number of attempts `n` must be a positive integer. To remove the generated executables, run:

```bash
make clean
```

### 8. Testing Considerations

The system should be tested with different values of `p` and `n`. Useful cases include `p = 0` (no intentional corruption), `p = 1` (every data character is selected for corruption) and `n = 1` (only one transmission attempt). Additional tests should cover messages in both directions, simultaneous sending, invalid command-line arguments, termination initiated by either application and messages close to the buffer-size limit.

The additive checksum is an error-detection mechanism, not a guarantee that every corrupted message will be detected. Also, the checksum is appended to the original message, so the encoded message must fit in the fixed-size buffer.

### 9. Conclusion

The project combines process creation, shared-memory IPC, POSIX semaphores and multithreading to implement bidirectional communication. The checksum and ACK/NACK protocol provide basic error detection and retransmission, while CHAN simulates an unreliable communication channel. Shutdown flags and semaphore notifications provide a way to wake blocked communication threads and release IPC resources.
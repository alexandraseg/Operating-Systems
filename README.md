# Bidirectional Message Communication System

A C-based inter-process communication project that implements a bidirectional messaging system using **five independent processes**, **System V shared memory**, **POSIX semaphores**, and **POSIX threads**.

The system allows two application processes (`P1` and `P2`) to exchange text messages through two encoding processes (`ENC1`, `ENC2`) and a simulated communication channel (`CHAN`). The channel can randomly corrupt transmitted characters, while checksum verification and ACK/NACK messages provide basic error detection and retransmission.

## Architecture

```text
P1 <-> ENC1 <-> CHAN <-> ENC2 <-> P2
```

- **P1 / P2** – Read user input, send messages, receive messages, and handle acknowledgements.
- **ENC1 / ENC2** – Append an additive checksum to outgoing messages and verify incoming messages.
- **CHAN** – Forwards messages in both directions and randomly corrupts data characters according to probability `p`. Control messages (`TERM`, `ACK`, and `NACK`) are forwarded unchanged.

## Main features

- Bidirectional communication between two application processes.
- System V shared memory containing eight directional message buffers.
- Process-shared POSIX unnamed semaphores for buffer synchronization.
- POSIX threads for concurrent sending and receiving.
- Additive checksum calculation and verification.
- Random character corruption with configurable probability.
- ACK/NACK-based retransmission with a configurable maximum number of attempts.
- TERM-based shutdown and shared-memory cleanup.

## Requirements

- Linux
- GCC
- GNU Make
- POSIX threads and semaphores

## Build

Clone the repository and enter the project directory:

```bash
git clone https://github.com/alexandraseg/Operating-Systems.git
cd Operating-Systems
```

Compile both executables:

```bash
make
```

## Run

Start the communication system first:

```bash
./start -p 0.1 -n 5
```

Arguments:

- `-p` – Character corruption probability, from `0` to `1`.
- `-n` – Maximum number of transmission attempts (a positive integer).

Then open **two additional terminals**, in the same project directory, and start the application processes:

Terminal 2:

```bash
./proc 1
```

Terminal 3:

```bash
./proc 2
```

Enter text in either application terminal to send a message to the other side. Enter `TERM` to request termination.

## Project structure

```text
.
├── include/       # Header files
├── src/           # C source files
├── docs/          # Technical documentation
├── Makefile
└── README.md
```

## Technical documentation

See [`docs/technical_documentation.md`](docs/technical_documentation.md) for a more detailed description of the architecture, IPC design, synchronization, checksum mechanism, threads, and termination procedure.

## Notes

The checksum is an additive error-detection mechanism. It is intentionally simple and cannot detect every possible combination of message alterations.

# Delay-Tolerant-UDP

A robust, reliable transport protocol designed for real-time streaming scenarios. This project implements a hybrid error recovery system combining aggressive Forward Error Correction (FEC) via piggybacking and a delay-tolerant Automatic Repeat reQuest (ARQ) mechanism to handle packet loss and network jitter efficiently.

## Features

- **Hybrid FEC & ARQ Recovery:** 
  - **Piggybacking:** Appends the previous frame's payload to ~90% of all outgoing packets. This provides immediate, zero-computational recovery for isolated single-packet drops, massively reducing average playout delay.
  - **Delay-Tolerant ARQ:** Employs a targeted NACK mechanism for burst drops that exceed piggybacking capabilities (e.g., multi-packet bursts). 
- **Smart NACK Logic:** NACKs incorporate an 8ms grace period to filter out harmless jitter-induced reordering false alarms, reducing unnecessary bandwidth overhead.
- **Optimized Jitter Buffer:** Uses a fully static $O(1)$ circular array that manages modulo index overflow safely via signed 32-bit delta math.
- **Strict Bandwidth Control:** Adheres to a strict < 2.0x bandwidth limit through selective piggybacking and throttled loopback operations.
- **Zero HOL Blocking:** Forwards valid frames immediately to the player without enforcing a strict sliding window, preventing healthy packets from missing deadlines.

## Architecture

The system is split into two primary components:
- **`sender.cpp`**: Transmits frames, handles piggybacking logic, and responds to NACKs with retransmissions.
- **`receiver.cpp`**: Buffers incoming frames, extracts piggybacked data to recover dropped packets instantly, and issues NACKs for persistent sequence gaps.

## Prerequisites

- C++17 compliant compiler (e.g., `g++` or `clang++`)
- Python 3.x for running the simulation harness
- `make` build system

## Building the Project

To compile the `sender` and `receiver` binaries, simply run:

```bash
make
```

## Running the Simulation

The project includes a Python harness to simulate network conditions (delay, jitter, loss) using test profiles (e.g., `profiles/A.json`, `profiles/B.json`).

Run an experiment using the provided test runner:

```bash
# Run with Profile B (tougher network conditions) and a 100ms delay target
python3 run.py --profile profiles/B.json --delay_ms 100
```

### Customizing the Run

You can adjust simulation parameters via command line flags:
- `--profile`: Path to the network condition profile (simulating packet drops and jitter).
- `--delay_ms`: Target playout delay in milliseconds.
- `--duration`: Duration of the test in seconds.

```bash
python3 run.py --profile profiles/A.json --delay_ms 40 --duration 30
```

## Performance Highlights

Through iterative testing detailed in the `RUNLOG.md`, the implementation successfully minimizes missed deadlines even under severe packet loss (Profile B) while staying within the bandwidth limit:

- **Naïve Baseline Profile B (60ms delay):** ~60% Miss Rate (No recovery mechanism)
- **Final Optimized Profile B (100ms delay):** 0.2% Miss Rate, 1.88x Bandwidth Overhead (Using FEC + ARQ with a grace period)

# CPU and Interrupt Simulator (Operating Systems, Project 1)

A small computer simulated in C, with a tiny operating system running on it.

## What it does
- **Hardware:** 4096 words of memory, CPU registers (PC, IR, AC), and 11 instructions (LOAD, STORE, ADD, SUB, JUMP, SYSCALL, and more).
- **User and kernel modes:** user programs can't touch protected memory or run privileged instructions like HALT and OUT.
- **Interrupts:** system calls, illegal instructions, memory faults, and a timer that fires every 20 instructions. The CPU saves its state, hands control to the OS, then picks up where it left off.
- **Operating system:** boots user programs, handles system calls, and stops programs that misbehave.

## How to run
```
gcc CPUInterruptSimulator.c -o cpu
./cpu            # normal run
./cpu --trace    # shows every instruction and interrupt as it happens
```

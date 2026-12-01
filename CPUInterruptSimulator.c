#include <stdio.h>
#include <string.h>

#define MEM_SIZE 4096
#define USER_START 0x100
#define TIMER_INTERVAL 20

/* Instruction opcodes */
#define HALT 0
#define LOAD 1
#define STORE 2
#define ADD 3
#define SUB 4
#define LOADI 5
#define JUMP 6
#define JZ 7
#define JNEG 8
#define SYSCALL 9
#define OUT 10

/* Interrupt types */
#define INT_SYSCALL 0
#define INT_ILLEGAL 1
#define INT_MEMFAULT 2
#define INT_TIMER 3
#define NUM_INTS 4

/* CPU modes */
#define USER_MODE 0
#define KERNEL_MODE 1

/* Build a 16-bit instruction */
#define INS(op, addr) (((op) << 12) | ((addr) & 0xFFFF))

/* Part 1: the hardware */

/* Memory */
int memory[MEM_SIZE];

/* CPU registers */
int PC;    /* Program Counter */
int IR;    /* Instruction Register */
int AC;    /* Accumulator */
int MODE;  /* USER_MODE or KERNEL_MODE */
int IE;    /* Interrupt Enable */

/* Saved state for interrupts */
int saved_PC;
int saved_MODE;
int saved_IE;

/* Machine state */
int halted;
int pending[NUM_INTS];
int syscall_number;
int fault_address;
int fault_pc;        /* address of the instruction that caused a problem */
int current_pc;      /* address of the instruction being run */

int instr_count;
int timer_count;
int syscall_count;
int timer_counter;

int trace;           /* 1 if --trace was given */

void os_handle_interrupt(int type);

/* Purpose: To mark an interrupt as waiting to be handled */
void raise_interrupt(int type)
{
    pending[type] = 1;
}

/* Purpose: To convert a 16-bit word into a signed number */
int to_signed(int value)
{
    value = value & 0xFFFF;
    if (value >= 0x8000)
        value = value - 0x10000;
    return value;
}

/* Purpose: To check if the address is allowed right now */
int address_ok(int address)
{
    if (address < 0 || address >= MEM_SIZE)
        return 0;
    if (MODE == USER_MODE && address < USER_START)
        return 0;
    return 1;
}

/* Purpose: To read a word from memory. Raises MEMFAULT if address not allowed */
int mem_read(int address, int *value)
{
    if (!address_ok(address)) {
        fault_address = address;
        fault_pc = current_pc;
        raise_interrupt(INT_MEMFAULT);
        return 0;
    }
    *value = memory[address];
    return 1;
}

/* Purpose: To write a word from memory. Raises MEMFAULT if address not allowed */
int mem_write(int address, int value)
{
    if (!address_ok(address)) {
        fault_address = address;
        fault_pc = current_pc;
        raise_interrupt(INT_MEMFAULT);
        return 0;
    }
    memory[address] = value & 0xFFFF;
    return 1;
}

/* Purpose: To decode the instructionin IR and perform the operation */
void execute(void)
{
    int opcode;
    int address;
    int value;

    /* Extract opcode from IR */
    opcode = (IR >> 12) & 0xF;
    /* Extract address/value from IR */
    address = IR & 0xFFF;

    switch (opcode) {

        case LOADI:
            AC = address;
            break;

        case LOAD:
            if (mem_read(address, &value))
                AC = to_signed(value);
            break;

        case STORE:
            mem_write(address, AC);
            break;

        case ADD:
            if (mem_read(address, &value))
                AC = to_signed(AC + value);
            break;

        case SUB:
            if (mem_read(address, &value))
                AC = to_signed(AC - value);
            break;

        case JUMP:
            PC = address;
            break;

        case JZ:
            if (AC == 0)
                PC = address;
            break;

        case JNEG:
            if (AC < 0)
                PC = address;
            break;

        case SYSCALL:
            syscall_number = address;
            raise_interrupt(INT_SYSCALL);
            break;

        case HALT:
            /* only allowed in kernel mode */
            if (MODE == KERNEL_MODE) {
                halted = 1;
            } else {
                fault_pc = current_pc;
                raise_interrupt(INT_ILLEGAL);
            }
            break;

        case OUT:
            /* only allowed in kernel mode */
            if (MODE == KERNEL_MODE) {
                printf("%d\n", AC);
            } else {
                fault_pc = current_pc;
                raise_interrupt(INT_ILLEGAL);
            }
            break;

        default:
            /* opcodes 11-15 are not used */
            fault_pc = current_pc;
            raise_interrupt(INT_ILLEGAL);
            break;
    }
}

/* Purpose: To count instructions and raise a timer interrupt every TIMER_INTERVAL */
void timer_tick(void)
{
    timer_counter++;
    if (timer_counter == TIMER_INTERVAL) {
        timer_counter = 0;
        raise_interrupt(INT_TIMER);
    }
}

/* Purpose: To save the CPU state, let the OS handle it, then restore the state afterward */
void interrupt(int type)
{
    saved_PC = PC;
    saved_MODE = MODE;
    saved_IE = IE;

    MODE = KERNEL_MODE;
    IE = 0;

    if (trace)
        printf("  interrupt %d: saved PC=0x%03X, now in kernel mode\n", type, saved_PC);

    os_handle_interrupt(type);

    if (!halted) {
        PC = saved_PC;
        MODE = saved_MODE;
        IE = saved_IE;
        if (trace)
            printf("  back from interrupt: PC=0x%03X, user mode\n", PC);
    }
}

/* Purpose: To look for pending interrupts and give each one to interrupt in priority order */
void check_interrupts(void)
{
    int type;

    for (type = 0; type < NUM_INTS; type++) {
        if (halted)
            return;
        if (pending[type] == 1) {
            /* the timer waits if interrupts are turned off */
            if (type == INT_TIMER && IE == 0)
                continue;
            pending[type] = 0;
            interrupt(type);
        }
    }
}

/* Purpose: To print the operation */
void print_trace(void)
{
    int opcode = (IR >> 12) & 0xF;
    int address = IR & 0xFFF;

    printf("PC=0x%03X IR=0x%04X ", current_pc, IR);

    if (opcode == HALT)
        printf("HALT");
    else if (opcode == LOAD)
        printf("LOAD 0x%03X", address);
    else if (opcode == STORE)
        printf("STORE 0x%03X", address);
    else if (opcode == ADD)
        printf("ADD 0x%03X", address);
    else if (opcode == SUB)
        printf("SUB 0x%03X", address);
    else if (opcode == LOADI)
        printf("LOADI %d", address);
    else if (opcode == JUMP)
        printf("JUMP 0x%03X", address);
    else if (opcode == JZ)
        printf("JZ 0x%03X", address);
    else if (opcode == JNEG)
        printf("JNEG 0x%03X", address);
    else if (opcode == SYSCALL)
        printf("SYSCALL %d", address);
    else if (opcode == OUT)
        printf("OUT");
    else
        printf("???");

    printf(" AC=%d\n", AC);
}

/* Purpose: To repeat fetch, decode, execute, timer, interrupts until machine halts */
void run(void)
{
    int word;

    while (!halted) {
        /* Fetch */
        current_pc = PC;
        if (mem_read(PC, &word)) {
            IR = word;
            PC = PC + 1;

            /* Decode and Execute */
            execute();

            /* Display trace information if requested */
            if (trace)
                print_trace();
        }

        /* Update instruction count */
        instr_count++;

        /* Update timer */
        timer_tick();

        /* Check interrupts */
        check_interrupts();
    }
}

/* Part 2: the operating system */


/* Purpose: To perform the system call service requested by the user program */
void os_syscall(void)
{
    syscall_count++;

    if (syscall_number == 0) {
        /* exit */
        printf("[os] program exited: %d instructions, %d timer interrupts, %d system calls\n",
               instr_count, timer_count, syscall_count);
        halted = 1;
    } else if (syscall_number == 1) {
        /* print the number in AC */
        printf("%d ", AC);
    } else if (syscall_number == 2) {
        /* newline */
        printf("\n");
    } else {
        printf("[os] unknown system call %d at 0x%03X. Program stopped.\n",
               syscall_number, current_pc);
        halted = 1;
    }
}

/* Purpose: To respond to a given interrupt based on type of interrupt */
void os_handle_interrupt(int type)
{
    switch (type) {
        case INT_SYSCALL:
            os_syscall();
            break;

        case INT_ILLEGAL:
            printf("[os] ILLEGAL: privileged instruction in user mode at 0x%03X. Program stopped.\n",
                   fault_pc);
            halted = 1;
            break;

        case INT_MEMFAULT:
            printf("[os] MEMFAULT: bad memory access to 0x%03X at 0x%03X. Program stopped.\n",
                   fault_address, fault_pc);
            halted = 1;
            break;

        case INT_TIMER:
            timer_count++;
            break;
    }
}

/* Purpose: To initialize the os, lead a program at 0x100 and start it in a USER_MODE */
void os_boot(const char *name, int program[], int length)
{
    int i;

    /* 1. Initialize the machine */
    for (i = 0; i < MEM_SIZE; i++)
        memory[i] = 0;
    for (i = 0; i < NUM_INTS; i++)
        pending[i] = 0;
    AC = 0;
    IR = 0;
    halted = 0;
    instr_count = 0;
    timer_count = 0;
    syscall_count = 0;
    timer_counter = 0;

    /* 2. Copy the program into memory starting at 0x100 */
    for (i = 0; i < length; i++)
        memory[USER_START + i] = program[i];

    /* 3-5. Start at the first instruction, in user mode, interrupts on */
    PC = USER_START;
    MODE = USER_MODE;
    IE = 1;

    printf("[boot] memory %d words, timer every %d instructions\n", MEM_SIZE, TIMER_INTERVAL);
    printf("[boot] loaded '%s' at 0x%03X, switching to user mode\n", name, USER_START);
}

/* Part 3: user programs and main() */

/* Purpose: Prints 5 4 3 2 1 */
int countdown[] = {
    INS(LOADI, 5),        /* 100: AC = 5 */
    INS(STORE, 0x10A),    /* 101: count = AC */
    INS(LOAD, 0x10A),     /* 102: AC = count */
    INS(SYSCALL, 1),      /* 103: print AC */
    INS(SUB, 0x10B),      /* 104: AC = AC - 1 */
    INS(STORE, 0x10A),    /* 105: count = AC */
    INS(JZ, 0x108),       /* 106: if AC is 0 go to 108 */
    INS(JUMP, 0x102),     /* 107: go back to 102 */
    INS(SYSCALL, 2),      /* 108: newline */
    INS(SYSCALL, 0),      /* 109: exit */
    0,                    /* 10A: count */
    1                     /* 10B: the number 1 */
};

/* Purpose: To add 10 + 9 + ... + 1 and print the answer */
int sum[] = {
    INS(LOADI, 0),        /* 100 */
    INS(STORE, 0x110),    /* 101: total = 0 */
    INS(LOADI, 10),       /* 102 */
    INS(STORE, 0x111),    /* 103: i = 10 */
    INS(LOAD, 0x110),     /* 104: AC = total */
    INS(ADD, 0x111),      /* 105: AC = total + i */
    INS(STORE, 0x110),    /* 106: total = AC */
    INS(LOAD, 0x111),     /* 107: AC = i */
    INS(SUB, 0x112),      /* 108: AC = i - 1 */
    INS(STORE, 0x111),    /* 109: i = AC */
    INS(JZ, 0x10C),       /* 10A: if i is 0 go to 10C */
    INS(JUMP, 0x104),     /* 10B: go back to 104 */
    INS(LOAD, 0x110),     /* 10C: AC = total */
    INS(SYSCALL, 1),      /* 10D: print */
    INS(SYSCALL, 2),      /* 10E: newline */
    INS(SYSCALL, 0),      /* 10F: exit */
    0,                    /* 110: total */
    0,                    /* 111: i */
    1                     /* 112: the number 1 */
};

/* Purpose: Prints 0 1 1 2 3 5 8 13 21 34, which are a subset of fibonacci numbers*/
int fib[] = {
    INS(LOADI, 0),        /* 100 */
    INS(STORE, 0x115),    /* 101: a = 0 */
    INS(LOADI, 1),        /* 102 */
    INS(STORE, 0x116),    /* 103: b = 1 */
    INS(LOADI, 10),       /* 104 */
    INS(STORE, 0x117),    /* 105: n = 10 */
    INS(LOAD, 0x115),     /* 106: AC = a */
    INS(SYSCALL, 1),      /* 107: print a */
    INS(ADD, 0x116),      /* 108: AC = a + b */
    INS(STORE, 0x118),    /* 109: t = a + b */
    INS(LOAD, 0x116),     /* 10A */
    INS(STORE, 0x115),    /* 10B: a = b */
    INS(LOAD, 0x118),     /* 10C */
    INS(STORE, 0x116),    /* 10D: b = t */
    INS(LOAD, 0x117),     /* 10E */
    INS(SUB, 0x119),      /* 10F */
    INS(STORE, 0x117),    /* 110: n = n - 1 */
    INS(JZ, 0x113),       /* 111: if n is 0 go to 113 */
    INS(JUMP, 0x106),     /* 112: go back to 106 */
    INS(SYSCALL, 2),      /* 113: newline */
    INS(SYSCALL, 0),      /* 114: exit */
    0,                    /* 115: a */
    0,                    /* 116: b */
    0,                    /* 117: n */
    0,                    /* 118: t */
    1                     /* 119: the number 1 */
};

/* Purpose: TO try to use OUT in user mode, should be stopped */
int illegal_output[] = {
    INS(LOADI, 7),
    INS(OUT, 0),
    INS(SYSCALL, 0)
};

/* Purpose: To try to write into OS memory, should be stopped */
int illegal_memory[] = {
    INS(LOADI, 9),
    INS(STORE, 0x050),
    INS(SYSCALL, 0)
};

/* Purpose: To create a long loop, so the timer goes off many times */
int longloop[] = {
    INS(LOADI, 100),      /* 100 */
    INS(STORE, 0x10B),    /* 101: n = 100 */
    INS(LOAD, 0x10B),     /* 102: AC = n */
    INS(SUB, 0x10C),      /* 103: AC = n - 1 */
    INS(STORE, 0x10B),    /* 104: n = AC */
    INS(JZ, 0x107),       /* 105: if n is 0 go to 107 */
    INS(JUMP, 0x102),     /* 106: go back to 102 */
    INS(LOADI, 100),      /* 107: AC = 100 */
    INS(SYSCALL, 1),      /* 108: print */
    INS(SYSCALL, 2),      /* 109: newline */
    INS(SYSCALL, 0),      /* 10A: exit */
    0,                    /* 10B: n */
    1                     /* 10C: the number 1 */
};

/* Purpose: Main function to run */
int main(int argc, char *argv[])
{
    char *name = NULL;
    int i;

    /* Read the program name and check for --trace */
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--trace") == 0)
            trace = 1;
        else
            name = argv[i];
    }

    if (name == NULL) {
        printf("usage: ./project1 <program> [--trace]\n");
        printf("programs: countdown sum fib illegal_output illegal_memory longloop badout\n");
        return 1;
    }

    /* Pick the program, boot it, and run it */
    if (strcmp(name, "countdown") == 0)
        os_boot(name, countdown, sizeof(countdown) / sizeof(int));
    else if (strcmp(name, "sum") == 0)
        os_boot(name, sum, sizeof(sum) / sizeof(int));
    else if (strcmp(name, "fib") == 0)
        os_boot(name, fib, sizeof(fib) / sizeof(int));
    else if (strcmp(name, "illegal_output") == 0 || strcmp(name, "badout") == 0)
        os_boot(name, illegal_output, sizeof(illegal_output) / sizeof(int));
    else if (strcmp(name, "illegal_memory") == 0)
        os_boot(name, illegal_memory, sizeof(illegal_memory) / sizeof(int));
    else if (strcmp(name, "longloop") == 0)
        os_boot(name, longloop, sizeof(longloop) / sizeof(int));
    else {
        printf("unknown program '%s'\n", name);
        return 1;
    }

    run();
    return 0;
}

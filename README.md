# kacchiOS

CSE 3202 OS lab project. Built on top of the [kacchiOS](https://github.com/farhan-shakib/kacchiOS) starter.

Added 3 things:
- **memory manager** - stack + heap alloc/free
- **process manager** - process table, states, kill, simple message passing
- **scheduler** - round robin + aging, timer based context switch

## Build & run

Build (WSL):
```
cd kacchiOS/src
make
```

Run (Windows QEMU):
```
"C:\Program Files\qemu\qemu-system-i386.exe" -kernel src\kernel.elf -m 64M -serial stdio -display none
```
Quit QEMU with `Ctrl+A` then `X`.

## Commands

```
help              list commands
ps                process table
spawn             create a worker (prints "alive" every 2s)
server            create a server (sleeps until it gets a message)
kill <pid>        kill a process (pid 0 can't be killed)
send <pid> <msg>  send a message
inbox             read shell's own mailbox
quantum <ticks>   change time quantum (100 ticks = 1s)
busy <ticks>      keep the shell busy (to see aging)
mem               memory stats
memtest           memory self test
```

## Server example

```
kacchiOS> server
created server with pid 1 (try: send 1 hello)
kacchiOS> send 1 hello
message sent (pid 1: BLOCKED -> READY)
[server 1] woke up (READY -> CURRENT), received: hello
[server] waiting for next message (-> BLOCKED)
kacchiOS> send 1 quit
message sent (pid 1: BLOCKED -> READY)
[server 1] woke up (READY -> CURRENT), received: quit
[server] exiting (CURRENT -> TERMINATED)
```

The server loops, so after a normal message it goes back to `BLOCKED`
(that's why `ps` shows BLOCKED again). Send `quit` to make it exit.

## Files

```
src/kernel.c      boot + shell + worker/server
src/memory.c      stack pool (16 x 8KB) + 8MB heap (first fit)
src/process.c     process table, states, ipc
src/scheduler.c   picks next process, aging
src/isr.S         timer/yield interrupt, swaps ESP (context switch)
src/interrupts.c  IDT, PIC, timer setup
```

## How it works (short)

- Timer fires 100 times/sec. On each tick the old process's ESP gets saved,
  the scheduler picks the next one, and its ESP is loaded back.
- Next process = highest `priority + wait_ticks/10`, so processes that wait a
  long time also get a turn eventually (aging).
- States: `READY -> CURRENT -> READY`, `CURRENT -> BLOCKED` (waiting for a
  message), `BLOCKED -> READY` (message came), and anything `-> TERMINATED`.
- Mailbox holds 1 message. If it's still full, the next `send` fails.

## Limitations

No user mode, no paging, single CPU, serial input only.

## Team (Section A, Dept. of CSE, RUET)

- Md. Rofaz Hasan Rafiu (2203036)
- Md Taufiqur Islam Rabbi (2203043)
- Md. Isteak Ahamed Imon (2203044)
- Tausif Ul Huda (2203047)
- Mahdi Hosen Ruan (2203053)
- Tanzirul Islam (2203054)

Starter code by Md Farhan Shakib.  
Assistant Professor, Dept. of CSE, RUET.

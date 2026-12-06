#ifndef PROCESS_H
#define PROCESS_H

#include "types.h"

#define PROCESS_MAX         16
#define PROCESS_NAME_MAX    16
#define PROCESS_NONE        (-1)
#define PROCESS_IPC_MSG_MAX 32

enum process_state {
    PROCESS_CURRENT,
    PROCESS_READY,
    PROCESS_TERMINATED,
    PROCESS_BLOCKED
};

struct process {
    int        in_use;
    int        pid;
    int        state;
    char name[PROCESS_NAME_MAX];
    void (*entry)(void); 
    uint8_t*   stack_base;
    uint32_t   stack_size;
    uint32_t   saved_esp;  
    int        priority;
    int        wait_ticks; 
    char       mailbox[PROCESS_IPC_MSG_MAX];
    int        has_message;
};

void process_table_init(void);

int process_create(const char* name, void (*entry)(void),
                   uint32_t stack_size, int priority);

struct process* process_get(int pid);

int process_set_state(int pid, int state);

int process_terminate(int pid);

void process_exit(void);

int         process_current_pid(void);
int         process_get_state(int pid);
const char* process_get_name(int pid);
uint32_t    process_get_stack_size(int pid);
int         process_count(void);

int ipc_send(int to_pid, const char* msg);
int ipc_receive(char* buf, uint32_t bufsize);
int ipc_receive_wait(char* buf, uint32_t bufsize);

#endif

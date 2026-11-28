#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

int main(void) {

    pid_t pid;

    pid = fork();

    if (pid == -1) {
        perror("fork");
        return 1;
    }
    else if (pid == 0) {
        // Child process
        printf("I am the child. PID: %d\n", getpid());
    }
    else {
        // Parent process
        printf("I am the parent. PID: %d\n", getpid());
        printf("My child's PID is: %d\n", pid);

        wait(NULL);
    }

    return 0;
}
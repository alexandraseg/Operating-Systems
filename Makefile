.PHONY: all start proc clean # .PHONY ensures that these are treated as commands, not files to create
all: start proc # when you execute make, it builds both start and proc

# 'make' automatically executes the first target in the Makefile when
# you don't specify one. Here, the first target is 'all'.

# Compile the main program and its modules
# Compiler options:
# -Wall: enable common compiler warnings
# -Wextra: enable additional compiler warnings
# -Iinclude: specify the directory containing header files
# -pthread: enable POSIX thread support
start:
	gcc -Wall -Wextra -Iinclude -pthread src/main.c src/enc.c src/chan.c src/ipc.c -o start

# Compile the user processes
proc:
	gcc -Wall -Wextra -Iinclude -pthread src/proc.c src/ipc.c -o proc

# Remove the compiled executables
clean:
	rm -f start proc

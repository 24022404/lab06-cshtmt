[![Open in Codespaces](https://classroom.github.com/assets/launch-codespace-2972f46106e565e64193e422d61a12cf1da4916b45550586e14ef0a7c637dd04.svg)](https://classroom.github.com/open-in-codespaces?assignment_repo_id=21483006)
# HW 2: Shell (cnt)

## Pipes
Other times, it is useful to provide the output of a program as the input of another program. The syntax `[process A] |[process B]` tells your shell to pipe the output of process A to the input of process B. In other words, the output of program A becomes the input of program B. Modify your shell so that it supports pipes between programs. You can assume there will always be spaces around the special character `|`.You must support an indefinite number of pipes in series, as seen in the example below.
``` bash
[process A] | [process B] | [process C]
```

To implement this part of the shell, you will need to use the pipe syscall. An explanation for how this syscall works is provided below. Historically, this portion of the homework has been the most difficult for students to implement due to students not fully understanding what’s actually going on when they create pipes. Thus, we highly recommend that you first fully understand how pipes work on a conceptual level before you begin coding. Course staff reserves the right to not help you debug your code if you prove that you started coding without first attempting to understand the fundamental concepts outlined below.

### Background
A pipe is a mechanism for inter-process communication, where one process writes to the “write end” of the pipe, and another process reads from the “read end”. Understanding the implementation details of pipes is not required for this homework.

#### How the pipe syscall works
To create a pipe in code, we use the `pipe` syscall: `int pipe(int fds[2])`.

As a bit of review, when a process opens a regular file (using the `open` syscall), a file description is created and it is assigned a file descriptor (remember, this is just a non-negative integer). This mapping between file descriptor and description is stored in the process’s FDT.

On the other hand, when a process opens a pipe (using the `pipe` syscall), two file descriptions are created: one for the read end and one for the write end. After calling pipe, `fds[0]` gets set to the file descriptor for the read end of the pipe, and `fds[1]` gets set to that of the write end.

Just as the `read` and `write` syscalls operate on file descriptors in the “regular file” case, `read` and `write` are used to interact with the file descriptors corresponding to the read and write ends of the pipe respectively.

When a process tries to read from the read end of the pipe, it will block until data shows up at the write end (i.e. another process writes to the write end). When all file descriptors pointing to the write end of the pipe have been closed, calling `read` on the read end of the pipe will return `EOF` (i.e. 0).

Pipes have limited capacity, meaning they can only store so much data. When a process tries to write to the write end of the pipe and the pipe is full (i.e. another process hasn’t read from the read end to “empty out the pipe”), the writing process will block. When all file descriptors pointing to the read end of the pipe have been closed, writing to the pipe will raise the `SIGPIPE` signal.

### Walkthrough of a simple pipe example

Let’s say that we want a parent process P1 to write data to a pipe and have its child process P2 read the data.

P1 first creates a pipe and then creates P2 using `fork()`. The diagram below depicts the FDTs of P1 and P2, assuming that the `pipe` syscall set FDs 3 and 4 to point to the read and write end of the pipe respectively. Remember that because P2 was created using `fork()`, P1 and P2 have identical FDTs that point to the same file descriptions.

![](./images/pipe.jpg)

P1 calls `close(3)` and P2 calls `close(4)`. Now, P1 only has an open file descriptor for the write end of the pipe, and P2 only has an open descriptor for the read end. P1 can happily write data to the write end and P2 will continue to read this data until either

P1 chooses to stop sending data, in which case P1 would simply call `close(4)`. P2 chooses to stop reading from the pipe, in which case P2 would simply call `close(3)`. In case 1, after P1 closes its write-end FD, P2 will be notified that there’s nothing left to read (the read syscall will return 0 bytes read), so it won’t block indefinitely. In case 2, after P2 closes its read-end FD, P1 will be notified that there’s no one left to read the data (via the `SIGPIPE` signal, which P1 can choose to handle gracefully so as to not exit), so it also won’t block.

![](./images/pipe2.jpg)

The steps above where the writer process closes its read-end FD and the reader process closes its write-end FD are extremely important. Let’s consider the importance of each step separately.

Recall that a process that reads from a pipe will continue to expect data to show up at the write end as long as there are open file descriptors pointing to the write end. Thus, if P2 doesn’t call `close(4)`, even when P1 is done sending its data through the pipe and closes its own write-end FD, P2 will continue to hang, waiting for data that will never come.

Similarly, consider the case where P1 doesn’t call `close(3)`. Let’s assume that in this scenario, P1’s job is to keep writing data to the pipe until there are no longer any processes reading from the pipe. Consider what happens when P2 finishes execution at some point in time. When P2 exits, all of its FDs get closed. However, there remains an open FD for the read end of the pipe in P1’s FDT, so P1 thinks that there’s still a process that’s reading data from the pipe. P1 continues writing data to the pipe and eventually, the pipe fills up completely, since there’s no longer a reader to “empty it out”. When P1 attempts to write to the full pipe, it will get blocked indefinitely.

#### Recommended approach for implementing piping

Let’s say that the user inputs a command that involves creating `n` processes, where process `i` treats the output of process `i - 1` as its stdin and process `i` sends its stdout into process `i + 1`’s stdin. Having `n` processes means we need `n - 1` pipes.

1. Create an array of `n - 1` pipes in the shell process. Let’s call this array pipe_arr.

2. Use a for loop to `fork()` the n child processes.

3. For every index `i` (aside from the first and last, which are edge cases), processi changes its `stdin` FD (0) to point to the read end of `pipe_arr[i - 1]` and changes its `stdout` FD (1) to point to the write end of `pipe_arr[i]`. The `dup2` syscall will prove to be useful here. The idea here is that for every index `i` (other than the edge cases), process `i` is responsible for writing to the ith pipe in pipe_arr. Because every process does this, process `i` can read from the read end of `pipe_arr[i - 1]` to get data that’s being written by process i - 1.

4. After changing its `stdin` and `stdout`, process `i` must close all of its pipe FDs. If these FDs are not closed, the process will hang for the reasons provided in the previous section. After closing all of these pipe FDs, the process will still have access to a single read-end FD and a single write-end FD for the appropriate pipes due to using dup2.

5. The shell process also needs to close all of the pipe FDs since it doesn’t make use of them at all (remember, the pipes are used exclusively by the child processes).


Hopefully, these guidelines allow you to implement piping in a relatively hassle-free manner. Remember, if you ever run into issues with your code hanging, there’s a very high chance that you didn’t close all of the necessary pipe FDs.

## Signal handling
Most shells let you stop or pause processes with special keystrokes. These special keystrokes, such as `Ctrl-C` or `Ctrl-Z`, work by sending signals to the shell’s subprocesses. For example, pressing `CTRL-C` sends the `SIGINT` signal, which usually stops the current program; pressing `CTRL-Z` sends the `SIGTSTP` signal, which usually sends the current program to the background.

Recall that your terminal window is running a shell program itself. The shell must make sure that these keystrokes do not stop the shell program itself. If you try these keystrokes in your homemade shell right now, the signals are sent directly to the shell process itself. This means that attempting to `CTRL-Z` a subprocess of your shell, for example, will also stop the shell itself. We want to have the signals affect only the subprocesses that our shell creates.

#### Example: shells in shells

We’ll primarily be making use of two commands, ps and jobs. Recall that ps gives you information about all processes running on the system, while jobs gives you a list of jobs that the current shell is managing. Enter the following commands in your terminal, and you should see similar behavior:

```bash
$ ps
PID TTY TIME CMD
20970 ttys002 0:01.30 -bash
$ sh
sh-3.2$ ps
PID TTY TIME CMD
20970 ttys002 0:00.63 -bash
22323 ttys004 0:00.01 sh
At this point, we have started a sh shell within our bash shell.
```

Notice how the output of ps changes to include the sh process that we just started. Now, let’s try running the jobs command:

```bash
sh-3.2$ cat
hello
hello
world
world
^Z
[1]+ Stopped(SIGTSTP) cat
sh-3.2$ ps
PID TTY TIME CMD
20970 ttys004 0:00.63 -bash
22323 ttys004 0:00.02 sh
22328 ttys004 0:00.01 cat
Notice how sending a CTRL-Z while the cat program was running did not suspend the sh nor the bash programs.
```

Now, let’s try running the jobs command:

```bash
sh-3.2$ jobs
[1]+ Stopped(SIGTSTP) cat
sh-3.2$ exit
$ ps
PID TTY TIME CMD
20970 ttys004 0:00.65 -bash
```

Since `exit` terminates the shell, we terminated the `sh` program. Enter exit again and your terminal will close.

Before we explain how you can achieve this effect, let’s discuss some more operating system concepts.

### Process groups
We have already established that every process has a unique process ID (pid). Every process also has a (possibly non-unique) process group ID (pgid) which, by default, is the same as the pgid of its parent process. Processes can get and set their process group ID with `getpgid()`, `setpgid()`, `getpgrp()`, or `setpgrp()`. See the man pages for more information.

Keep in mind that when your shell starts a new program, that program might require multiple processes to function correctly. All of these processes will inherit the same process group ID of the original process. So it may be a good idea to put each shell subprocess in its own process group to simplify your bookkeeping. When you move each subprocess into its own process group, the pgid should be equal to the pid.

### Foreground terminal
Every terminal has an associated “foreground” process group ID. When you type `CTRL-C`, your terminal sends a signal to every process inside the foreground process group. You can change which process group is in the foreground of a terminal with `tcsetpgrp(int fd, pid_t pgrp)`. The `fd` should be 0 for “standard input”.

### Overview of signals

ignals are asynchronous messages that are delivered to processes. They are identified by their signal number, but they also have somewhat human-friendly names that all start with SIG. Some common ones include:

SIGINT

    Delivered when you type CTRL-C. By default, this stops the program.

SIGQUIT

    Delivered when you type CTRL-. By default, this also stops the program, but programs treat this signal more seriously than SIGINT. This signal also attempts to produce a core dump of the program before exiting.

SIGKILL

    There is no keyboard shortcut for this. This signal stops the program forcibly and cannot be overridden by the program.

SIGTERM

    There is no keyboard shortcut for this either. It behaves the same way as SIGQUIT.

SIGTSTP

    Delivered when you type CTRL-Z. By default, this pauses the program. In bash, if you type CTRL-Z, the current program will be paused, and bash (which can detect that you paused the current program) will start accepting more commands.

SIGCONT

    Delivered when you run fg or fg %NUMBER in bash. This signal resumes a paused program.

SIGTTIN

    Delivered to a background process that is trying to read input from the keyboard. By default, this pauses the program, since background processes cannot read input from the keyboard. When you resume the background process with SIGCONT and put it in the foreground, it can try to read input from the keyboard again.

SIGTTOU

    Delivered to a background process that is trying to write output to the terminal console, but there is another foreground process that is using the terminal. Behaves the same as SIGTTIN by default.

### Task
In your shell, you can use `kill -XXX PID`, where XXX is the human-friendly suffix of the desired signal, to send any signal to the process with process id PID. For example, `kill -TERM PID` sends a `SIGTERM` to the process with process id `PID`.

In C, you can use the `sigaction` system call to change how signals are handled by the current process. The shell should basically ignore most of these signals, whereas the shell’s subprocesses should respond with the default action. For example, the shell should ignore `SIGTTOU`, but the subprocesses should not.

Beware: forked processes will inherit the signal handlers of the original process. Reading `man 2 sigaction` and `man 7 signal` will provide more information. Be sure to check out the `SIG DFL` and `SIG IGN` constants. For more information on process group and terminal signaling, please go through this tutorial.

Your task is to ensure that each program you start is in its own process group. When you start a process, its process group should be placed in the foreground. Stopping signals should only affect the foregrounded program, not the backgrounded shell.

## Background processes
So far, your shell waits for each program to finish before starting the next one. Many shells allow you run a command in the background by putting an `&` at the end of the command line. After the background program is started, the shell allows you to start more processes without waiting for the background process to finish.

Modify your shell so that it runs commands that end in an & in the background. Once you’ve implemented this feature, you should be able to run programs in the background with a command such as `/bin/ls &`.

You should also add a new built-in command `wait`, which waits until all background jobs have terminated before returning to the prompt.

You can assume that there will always be spaces around the `&` character. You can assume that, if there is a `&` character, it will be the last token on that line.

## Foreground/background switching
Most shells allow for running processes to be toggled between running in the foreground versus in the background. You can optionally add two built-in commands to support this:
``` bash
fg [pid]
```

Move the process with id `pid` to the foreground. The process should resume if it was paused. If `pid` is not specified, then move the most recently launched process to the foreground.
``` bash
bg [pid]
```

Resume a paused background process. If pid is not specified, then resume the most recently launched process.

You should keep a list of all existing processes (whether they are in the foreground or background) and their pids. Inside this list, you should also keep a struct termios to store the terminal settings of each program.
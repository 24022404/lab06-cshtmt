[![Open in Codespaces](https://classroom.github.com/assets/launch-codespace-2972f46106e565e64193e422d61a12cf1da4916b45550586e14ef0a7c637dd04.svg)](https://classroom.github.com/open-in-codespaces?assignment_repo_id=21483008)
# HW 2: Shell

In this homework, you’ll be building a shell, similar to the bash shell you use on your Github Codespace. When you open a terminal window on your computer, you are running a shell program. The purpose of a shell is to provide an interface for users to access an operating system’s services, which include file and process management. sh (Bourne shell) is the original Unix shell, and there are many different flavors of shells available. Some other examples include ksh (Korn shell), tcsh (TENEX C shell), and zsh (Z shell). Shells can be interactive or non-interactive.

For instance, you are using bash non-interactively when you run a bash script. bash is interactive when invoked without arguments, or when the -i flag is explicitly provided. The operating system kernel provides well-documented interfaces for building shells. By building your own, you’ll become more familiar with these interfaces and you’ll probably learn more about other shells as well.

## Getting Started

We have added starter code for your shell which includes a string tokenizer that splits strings into words. To run the shell

```bash
$ make
$ ./shell
```

## Directory commands

The skeleton code for your shell has a dispatcher for “built-in” commands. Every shell needs to support a number of built-in commands, which are functions in the shell itself, not external programs. For example, the exit command needs to be implemented as a built-in command. So far, the only two built-ins supported are `?`, which brings up the help menu, and `exit`, which exits the shell.

Add a new built-in `pwd` that prints the current working directory to standard output. Then, add a new built-in cd that takes one argument, a directory path, and changes the current working directory to that directory. You may find the syscalls `chdir` and `getcwd` helpful. Check out man pages for usage details.

## Program Execution
If you try to type something into your shell that isn’t a built-in command, you’ll get a message that the shell doesn’t know how to execute programs. Modify your shell so that it can execute programs when they are entered into the shell. The first word of the command is the name of the program. The rest of the words are the command-line arguments to the program.

You can assume that the first word of the command will be the full path to the program. So instead of running `wc`, you would have to run `/usr/bin/wc`. In the following parts, you will implement support for simple program names like `wc`. However, you can pass some autograder tests by only supporting full paths.

You should use the functions given in `tokenizer.h` for separating the input text into words. You do not need to support any parsing features that are not supported by `tokenizer.h`. When your shell needs to execute a program, it should fork a child process, which calls one of the functions from the exec family to run the new program. You may not use `execvp` (see Path resolution). The parent process should wait until the child process completes and then continue listening for more commands.

Once you implement this functionality, you should be able to execute programs.

``` bash
./shell
0: /usr/bin/wc shell.c
    77      262     1843 shell.c
1: exit
```

## Path resolution
You probably found that it was a pain to test your shell in the previous part because you had to type the full path of every program. Luckily, every program (including your shell program) has access to a set of environment variables, which is structured as a hashtable of string keys to string values. One of these environment variables is the PATH variable. You can print the `PATH` variable of your development environment.
```
$ echo $PATH
/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin:...
```
When `bash` or any other shell executes a program like `wc`, it looks for a program called `wc` in each directory listed in the `PATH` environment variable and runs the first one that it finds. The directories in `PATH` are separated with a colon. You may find the function `strtok_r` to be useful for parsing the `PATH` string.

Modify your shell so that it uses the `PATH` variable from the environment to resolve program names. Typing in the full pathname of the executable should still be supported.

## Redirection
the program. The redirection operators are `<` and `>`. The `<` operator redirects standard input from a file, and the `>` operator redirects standard output to a file. For example, the command `wc < shell.c` should run the `wc` program with standard input redirected from the file `shell.c`. The command `wc shell.c > out.txt` should run the `wc` program with standard output redirected to the file `out.txt`. The command `wc shell.c > out.txt < shell.c` should run the `wc` program with standard input redirected from the file `shell.c` and standard output redirected to the file `out.txt`.
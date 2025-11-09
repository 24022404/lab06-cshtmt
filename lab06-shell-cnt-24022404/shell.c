#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <signal.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include "tokenizer.h"

/* Convenience macro to silence compiler warnings about unused function parameters. */
#define unused __attribute__((unused))

/* Whether the shell is connected to an actual terminal or not. */
bool shell_is_interactive;

/* File descriptor for the shell input */
int shell_terminal;

/* Terminal mode settings for the shell */
struct termios shell_tmodes;

/* Process group id for the shell */
pid_t shell_pgid;

/* Maximum number of background jobs */
#define MAX_JOBS 256

/* Job structure */
struct job {
    pid_t pid;
    int active;
    char command[256];
    struct termios tmodes;
};

struct job jobs[MAX_JOBS];
int job_count = 0;

/* Built-in command functions */
int cmd_exit(struct tokens *tokens);
int cmd_help(struct tokens *tokens);
int cmd_pwd(struct tokens *tokens);
int cmd_cd(struct tokens *tokens);
int cmd_wait(struct tokens *tokens);

/* Built-in command lookup table */
typedef int cmd_fun_t(struct tokens *tokens);

typedef struct fun_desc {
  cmd_fun_t *fun;
  char *cmd;
  char *doc;
} fun_desc_t;

fun_desc_t cmd_table[] = {
  {cmd_help, "?", "show this help menu"},
  {cmd_exit, "exit", "exit the command shell"},
  {cmd_pwd, "pwd", "prints the current working directory"},
  {cmd_cd, "cd", "changes the current working directory"},
  {cmd_wait, "wait", "wait for all background jobs to complete"},
};

/* Signal handlers */
void sigchld_handler(int sig) {
    int status;
    pid_t pid;
    
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        for (int i = 0; i < job_count; i++) {
            if (jobs[i].pid == pid && jobs[i].active) {
                jobs[i].active = 0;
                break;
            }
        }
    }
}

void setup_signal_handlers() {
    struct sigaction sa;
    
    /* Handle SIGCHLD to reap zombie processes */
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigaction(SIGCHLD, &sa, NULL);
    
    /* Ignore interactive-job-control signals in the shell */
    signal(SIGINT, SIG_IGN);
    signal(SIGQUIT, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);
    signal(SIGTTIN, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);
}

/* Add job to jobs list */
void add_job(pid_t pgid, char *command) {
    if (job_count < MAX_JOBS) {
        jobs[job_count].pid = pgid;
        jobs[job_count].active = 1;
        strncpy(jobs[job_count].command, command, sizeof(jobs[job_count].command) - 1);
        jobs[job_count].command[sizeof(jobs[job_count].command) - 1] = '\0';
        job_count++;
    }
}

/* Finds the executable path */
char *resolve_path(char *command) {
    if (strchr(command, '/')) {
        if (access(command, X_OK) == 0) {
            return strdup(command);
        }
        return NULL;
    }

    char *path_env = getenv("PATH");
    if (!path_env) {
        return NULL;
    }

    char *paths = strdup(path_env);
    char *saveptr;
    char *dir = strtok_r(paths, ":", &saveptr);

    while (dir) {
        char full_path[4096];
        snprintf(full_path, sizeof(full_path), "%s/%s", dir, command);

        if (access(full_path, X_OK) == 0) {
            free(paths);
            return strdup(full_path);
        }

        dir = strtok_r(NULL, ":", &saveptr);
    }

    free(paths);
    return NULL;
}

/* Check if command is a built-in */
int lookup(char cmd[]) {
  for (unsigned int i = 0; i < sizeof(cmd_table) / sizeof(fun_desc_t); i++)
    if (cmd && (strcmp(cmd_table[i].cmd, cmd) == 0))
      return i;
  return -1;
}

/* Initialize the shell */
void init_shell() {
  shell_terminal = STDIN_FILENO;
  shell_is_interactive = isatty(shell_terminal);

  if (shell_is_interactive) {
    while (tcgetpgrp(shell_terminal) != (shell_pgid = getpgrp()))
      kill(-shell_pgid, SIGTTIN);

    shell_pgid = getpid();
    if (setpgid(shell_pgid, shell_pgid) < 0) {
      perror("Couldn't put the shell in its own process group");
      exit(1);
    }

    tcsetpgrp(shell_terminal, shell_pgid);
    tcgetattr(shell_terminal, &shell_tmodes);
  }
  
  setup_signal_handlers();
}

/* Execute a pipeline */
pid_t execute_pipeline(struct tokens *tokens, int start, int end, int background) {
    /* Count commands and find pipe positions */
    int cmd_count = 1;
    int pipe_positions[256];
    int pipe_count = 0;
    
    for (int i = start; i < end; i++) {
        if (strcmp(tokens_get_token(tokens, i), "|") == 0) {
            pipe_positions[pipe_count++] = i;
            cmd_count++;
        }
    }

    /* Create pipes */
    int pipes[256][2];
    for (int i = 0; i < cmd_count - 1; i++) {
        if (pipe(pipes[i]) == -1) {
            perror("pipe");
            return -1;
        }
    }

    pid_t pgid = 0;
    pid_t pids[256];
    
    /* Execute each command in the pipeline */
    int cmd_start = start;
    for (int cmd_idx = 0; cmd_idx < cmd_count; cmd_idx++) {
        int cmd_end;
        if (cmd_idx < pipe_count) {
            cmd_end = pipe_positions[cmd_idx];
        } else {
            cmd_end = end;
        }

        /* Build argv for this command */
        int argc = cmd_end - cmd_start;
        char **argv = malloc((argc + 1) * sizeof(char*));
        for (int i = 0; i < argc; i++) {
            argv[i] = tokens_get_token(tokens, cmd_start + i);
        }
        argv[argc] = NULL;

        pid_t pid = fork();
        if (pid == 0) {
            /* Child process */
            
            /* Reset signal handlers */
            signal(SIGINT, SIG_DFL);
            signal(SIGQUIT, SIG_DFL);
            signal(SIGTSTP, SIG_DFL);
            signal(SIGTTIN, SIG_DFL);
            signal(SIGTTOU, SIG_DFL);
            signal(SIGCHLD, SIG_DFL);

            /* Set process group */
            if (cmd_idx == 0) {
                setpgid(0, 0);
                pgid = getpid();
            } else {
                setpgid(0, pgid);
            }

            /* Set up pipes */
            if (cmd_idx > 0) {
                dup2(pipes[cmd_idx - 1][0], STDIN_FILENO);
            }
            if (cmd_idx < cmd_count - 1) {
                dup2(pipes[cmd_idx][1], STDOUT_FILENO);
            }

            /* Close all pipe file descriptors */
            for (int i = 0; i < cmd_count - 1; i++) {
                close(pipes[i][0]);
                close(pipes[i][1]);
            }

            /* Execute command */
            char *resolved = resolve_path(argv[0]);
            if (resolved) {
                execv(resolved, argv);
                free(resolved);
            } else {
                execvp(argv[0], argv);
            }
            perror("execv");
            exit(1);
        } else if (pid > 0) {
            /* Parent process */
            if (cmd_idx == 0) {
                pgid = pid;
            }
            setpgid(pid, pgid);
            pids[cmd_idx] = pid;
        } else {
            perror("fork");
            free(argv);
            return -1;
        }

        free(argv);
        cmd_start = cmd_end + 1;
    }

    /* Close all pipe file descriptors in parent */
    for (int i = 0; i < cmd_count - 1; i++) {
        close(pipes[i][0]);
        close(pipes[i][1]);
    }

    /* Wait for children if foreground */
    if (!background && shell_is_interactive) {
        tcsetpgrp(shell_terminal, pgid);
        for (int i = 0; i < cmd_count; i++) {
            int status;
            waitpid(pids[i], &status, 0);
        }
        tcsetpgrp(shell_terminal, shell_pgid);
    }

    return pgid;
}

/* Execute command with pipes and background support */
void execute_command(struct tokens *tokens) {
    size_t token_count = tokens_get_length(tokens);
    if (token_count == 0) return;

    /* Check for background execution */
    int background = 0;
    int end_token = token_count;

    if (strcmp(tokens_get_token(tokens, token_count - 1), "&") == 0) {
        background = 1;
        end_token = token_count - 1;
        if (end_token == 0) return;
    }

    /* Check if single builtin command without pipes */
    int has_pipes = 0;
    for (int i = 0; i < end_token; i++) {
        if (strcmp(tokens_get_token(tokens, i), "|") == 0) {
            has_pipes = 1;
            break;
        }
    }

    if (!has_pipes && !background) {
        int fundex = lookup(tokens_get_token(tokens, 0));
        if (fundex >= 0) {
            cmd_table[fundex].fun(tokens);
            return;
        }
    }

    /* Execute pipeline */
    pid_t pgid = execute_pipeline(tokens, 0, end_token, background);
    if (pgid <= 0) return;

    if (background) {
        /* Build command string for job tracking */
        char command_str[256] = "";
        for (int i = 0; i < end_token; i++) {
            strncat(command_str, tokens_get_token(tokens, i), 
                   sizeof(command_str) - strlen(command_str) - 1);
            if (i < end_token - 1) {
                strncat(command_str, " ", sizeof(command_str) - strlen(command_str) - 1);
            }
        }
        add_job(pgid, command_str);
    }
}

/* Built-in command implementations */
int cmd_exit(unused struct tokens *tokens) {
  exit(0);
}

int cmd_help(unused struct tokens *tokens) {
  for (unsigned int i = 0; i < sizeof(cmd_table) / sizeof(fun_desc_t); i++)
    printf("%s - %s\n", cmd_table[i].cmd, cmd_table[i].doc);
  return 1;
}

int cmd_pwd(unused struct tokens *tokens) {
  char cwd[1024];
  if (getcwd(cwd, sizeof(cwd)) != NULL) {
    printf("%s\n", cwd);
  } else {
    perror("getcwd() error");
    return 0;
  }
  return 1;
}

int cmd_cd(unused struct tokens *tokens) {
  if (tokens_get_length(tokens) > 1) {
    char *path = tokens_get_token(tokens, 1);
    if (chdir(path) != 0) {
      perror("cd");
    }
  } else {
    char *home = getenv("HOME");
    if (home && chdir(home) != 0) {
      perror("cd");
    }
  }
  return 1;
}

int cmd_wait(unused struct tokens *tokens) {
    for (int i = 0; i < job_count; i++) {
        if (jobs[i].active) {
            int status;
            waitpid(jobs[i].pid, &status, 0);
            jobs[i].active = 0;
        }
    }
    return 1;
}

int main(unused int argc, unused char *argv[]) {
  init_shell();

  static char line[4096];
  int line_num = 0;

  /* Please only print shell prompts when standard input is not a tty */
  if (shell_is_interactive)
    fprintf(stdout, "%d: ", line_num);

  while (fgets(line, 4096, stdin)) {
    /* Split our line into words. */
    struct tokens *tokens = tokenize(line);

    /* Skip empty lines */
    if (tokens_get_length(tokens) == 0) {
      tokens_destroy(tokens);
      if (shell_is_interactive)
        fprintf(stdout, "%d: ", ++line_num);
      continue;
    }

    /* Find which built-in function to run. */
    int fundex = lookup(tokens_get_token(tokens, 0));

    if (fundex >= 0) {
      cmd_table[fundex].fun(tokens);
    } else {
      execute_command(tokens);
    }

    if (shell_is_interactive)
      fprintf(stdout, "%d: ", ++line_num);

    /* Clean up memory */
    tokens_destroy(tokens);
  }

  return 0;
}
#include "swish_funcs.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string.h>

#include "string_vector.h"

#define MAX_ARGS 10

/*
 * Helper function to run a single command within a pipeline. You should make
 * make use of the provided 'run_command' function here.
 * tokens: String vector containing the tokens representing the command to be
 * executed, possible redirection, and the command's arguments.
 * pipes: An array of pipe file descriptors.
 * n_pipes: Length of the 'pipes' array
 * in_idx: Index of the file descriptor in the array from which the program
 *         should read its input, or -1 if input should not be read from a pipe.
 * out_idx: Index of the file descriptor in the array to which the program
 *          should write its output, or -1 if output should not be written to
 *          a pipe.
 * Returns 0 on success or -1 on error.
 */
int run_piped_command(strvec_t *tokens, int *pipes, int n_pipes, int in_idx, int out_idx) {
    if (in_idx != -1) { // if in_idx is == -1, we will read from keyboard, otherwise read from pipe
        if (dup2(pipes[in_idx], STDIN_FILENO) == -1) { //check if redirection failed
            perror("dup2 stdin");
            return -1;
        }
    }
    if (out_idx != -1) { //if out_idx is == -1, we will write to standard out, otherwise write to pipe
        if (dup2(pipes[out_idx], STDOUT_FILENO) == -1) { //error check again
            perror("dup2 stdout");
            return -1;
        }
    }

    for (int i = 0; i < 2*n_pipes; i++) { //close all pipes because we dont need them now that dup2 has been called
        close(pipes[i]);
    }

    run_command(tokens); //overrides the process's image like exec would
    return -1;
}

int run_pipelined_commands(strvec_t *tokens) {
    //count number of pipes and commands needed based on tokens
    int num_pipes = strvec_num_occurrences(tokens, "|");
    int num_commands = num_pipes + 1; //if we have n pipes we have n+1 commands

    //allocate pipe array based on num of pipes
    int *pipe_fds = malloc(2 * num_pipes * sizeof(int));
    if (pipe_fds == NULL) { //error check
        perror("malloc");
        return -1;
    }

    //populate pipe array
    for (int i = 0; i < num_pipes; i++) {
        if (pipe(&pipe_fds[2 * i]) == -1) {
            perror("pipe");
            //upon failure, we need to cleanup previously good pipes to close out
            for (int j = 0; j < i; j++) {
                close(pipe_fds[2 * j]); //read end
                close(pipe_fds[2 * j + 1]); //write end
            }
            free(pipe_fds); //malloc used to create pipe array so we need to free it
            return -1;
        }
    }

    //because we can have weird gaps between pipes, we should track where the pipes are located token wise
    int *pipe_positions = malloc((num_pipes + 2) * sizeof(int)); //define array for tracking (used malloc to keep it consistent with pipe array)
    if (pipe_positions == NULL) { //error check
        perror("malloc");
        for (int i = 0; i < 2 * num_pipes; i++) { //close out all pipes
            close(pipe_fds[i]);
        }
        free(pipe_fds);
        return -1;
    }

    pipe_positions[0] = 0; //placing start and end markers makes things easier logic wise
    int pipe_count = 0;
    for (int i = 0; i < tokens->length; i++) { //scan tokens for pipe characters
        if (strcmp(strvec_get(tokens, i), "|") == 0) { //hit a pipe character
            pipe_positions[pipe_count + 1] = i; //log pipe's position in the token array
            pipe_count++; //increment this to increment position in pipe_positions (setup for next pipe)
        }
    }
    pipe_positions[num_pipes + 1] = tokens->length;

    //now we can get to processing commands
    for (int i = 0; i < num_commands; i++) { //loop to every comamnd
        int start_index, end_index;

        //processing start and end of current command
        if (i == 0) { //first command in sequence
            start_index = 0;
            end_index = pipe_positions[1]; //position of first pipe
        } else {
            start_index = pipe_positions[i] + 1;
            if (i >= num_pipes) { //last command in sequence
                end_index = tokens->length;
            } else {
                end_index = pipe_positions[i + 1]; //position of next pipe
            }
        }

        //extract arguments from current command
        strvec_t cur_command;
        if (strvec_slice(tokens, &cur_command, start_index, end_index) == -1) {
            perror("slice");
            for (int i = 0; i < 2 * num_pipes; i++) { //close out all pipes
                close(pipe_fds[i]);
            }
            free(pipe_fds);
            free(pipe_positions);
            return -1;
        }

        pid_t pid = fork(); //spawn a child process to run our command

        if (pid == -1) { //error check
            perror("fork");
            strvec_clear(&cur_command); //free up memory associated with cur_command
            for (int i = 0; i < 2 * num_pipes; i++) { //close out all pipes
                close(pipe_fds[i]);
            }
            free(pipe_fds);
            free(pipe_positions);
            return -1;
        }
        if (pid == 0) { //child process
            //preset to -1 and change later if needed
            int in_index = -1;
            int out_index = -1;

            if (i > 0) { //not first command
                in_index = 2 * (i - 1); //reading from the previous pipe
            }

            if (i < num_commands - 1) { //not last command
                out_index = (2 * i) + 1; //writing to current pipe
            }

            run_piped_command(&cur_command, pipe_fds, num_pipes, in_index, out_index);

            //if we reach this point, something went wrong since run_piped_command should overrwite the process
            strvec_clear(&cur_command); //free up memory associated with cur_command
            free(pipe_fds);
            free(pipe_positions);

            for (int i = 0; i < 2 * num_pipes; i++) { //close out all pipes
                close(pipe_fds[i]);
            }

            exit(1);
        }

        strvec_clear(&cur_command); //free up space related to current command after this iteration
    }

    //parent side cleanup

    for (int i = 0; i < 2 * num_pipes; i++) { //close out all pipes
        close(pipe_fds[i]);
    }

    for (int i = 0; i < num_commands; i++) { //wait for all children to finish up
        int status;
        wait(&status);
    }

    free(pipe_fds); //free up pipe array
    free(pipe_positions); //free up the position array

    return 0;
}

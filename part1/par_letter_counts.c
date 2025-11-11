#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define ALPHABET_LEN 26

/*
 * Counts the number of occurrences of each letter (case insensitive) in a text
 * file and stores the results in an array.
 * file_name: The name of the text file in which to count letter occurrences
 * counts: An array of integers storing the number of occurrences of each letter.
 *     counts[0] is the number of 'a' or 'A' characters, counts [1] is the number
 *     of 'b' or 'B' characters, and so on.
 * Returns 0 on success or -1 on error.
 */
int count_letters(const char *file_name, int *counts) {
    // Open the file for reading
    FILE *file = fopen(file_name, "r");
    // Error handling for file opening
    if (file == NULL) {
        perror("fopen");
        return -1;
    }

    // Initialize counts to zero
    for (int i = 0; i < ALPHABET_LEN; i++) {
        counts[i] = 0;
    }

    // Read characters from the file and update counts
    int ch;
    while ((ch = fgetc(file)) != EOF) {
        // Check if the character is a letter
        if (isalpha(ch)) {
            // Convert to lowercase and update count
            ch = tolower(ch);
            counts[ch - 'a']++;
        }
    }

    fclose(file);
    return 0;
}

/*
 * Processes a particular file(counting occurrences of each letter)
 *     and writes the results to a file descriptor.
 * This function should be called in child processes.
 * file_name: The name of the file to analyze.
 * out_fd: The file descriptor to which results are written
 * Returns 0 on success or -1 on error
 */
int process_file(const char *file_name, int out_fd) {
    int counts[ALPHABET_LEN];
    if (count_letters(file_name, counts) == -1) {
        return -1;
    }

    // Write the results to the output file descriptor
    for (int i = 0; i < ALPHABET_LEN; i++) {
        dprintf(out_fd, "%c Count: %d\n", 'a' + i, counts[i]);
    }

    return 0;
}

int main(int argc, char **argv) {
    if (argc == 1) {
        // No files to consume, return immediately
        return 0;
    }

    // TODO Create a pipe for child processes to write their results
    int pipe_fd[2];
    if (pipe(pipe_fd) == -1) {
        perror("pipe");
        return 1;
    }

    // TODO Fork a child to analyze each specified file (names are argv[1], argv[2], ...)
    // TODO Aggregate all the results together by reading from the pipe in the parent
    for (int i = 1; i < argc; i++) {
        pid_t pid = fork();
        // Error handling for fork
        if (pid == -1) {
            perror("fork");
            return 1;
        } else if (pid == 0) {
            // Child process
            close(pipe_fd[0]); // Close read end
            // Process the file and write results to the pipe
            if (process_file(argv[i], pipe_fd[1]) == -1) {
                exit(1);
            }
            close(pipe_fd[1]); // Close write end after processing
            exit(0);
        }
    }
    // Aggregate all the results together by reading from the pipe in the parent
    close(pipe_fd[1]); // Close write end
    // Wait for all child processes to finish
    for (int i = 1; i < argc; i++) {
        wait(NULL);
    }

    // Read from the pipe and accumulate totals
    int total_counts[ALPHABET_LEN] = {0};
    FILE *pipe_data = fdopen(pipe_fd[0], "r");
    if (pipe_data == NULL) {
        perror("fdopen");
        close(pipe_fd[0]);
        return 1;
    }

    char line[256];
    while (fgets(line, sizeof(line), pipe_data) != NULL) {
        char letter;
        int count;
        if (sscanf(line, " %c Count: %d", &letter, &count) == 2) {
            if (letter >= 'a' && letter <= 'z') {
                total_counts[letter - 'a'] += count;
            }
        }
    }

    fclose(pipe_data);

    // TODO Change this code to print out the total count of each letter (case insensitive)
    for (int i = 0; i < ALPHABET_LEN; i++) {
        printf("%c Count: %d\n", 'a' + i, total_counts[i]);
    }
    return 0;
}

#include <stdio.h>
#include <fcntl.h>	//For open()
#include <unistd.h>	//For read(), close()
#include <stdlib.h>	//For exit()
#include <string.h>	//For strtok()
#include <limits.h>	//For maxpath
#include <sys/stat.h>

#define LONGEST_HEADER ((PATH_MAX) + 16 + 1)
#define INVALID "Invalid Command\n"
#define FAILED "Operation Failed\n"

ssize_t read_command_header(char *buffer, size_t max_len) {
    size_t total = 0;
    int newline_count = 0;

    while (total < max_len && newline_count < 3) {
        ssize_t n = read(0, buffer + total, 1);
        if (n == -1) { fprintf(stderr, FAILED); exit(1); }
        if (n == 0) break; // EOF

        if (buffer[total] == '\n') newline_count++;
        total += 1;
    }

    buffer[total] = '\0'; // null-terminate
    return total;
}

/*
void transfer(int from_fd, int to_fd, char *buffer, ssize_t count, ssize_t total_bytes) {
	ssize_t bytes_read = 0;
	ssize_t bytes_written = 0;
	ssize_t bytes_remaining = total_bytes;

	do{
		ssize_t bytes_to_read = (bytes_remaining < count) ? bytes_remaining : count;
        	bytes_read = read(from_fd, buffer, bytes_to_read);
                if (bytes_read == 0) break;
               	if (bytes_read == -1) {
			fprintf(stderr, FAILED);
		       	exit(1);}
                
		ssize_t total_written = 0;
		while (total_written < bytes_read){
			bytes_written = write(to_fd, buffer + total_written, bytes_read - total_written);
                	if (bytes_written == -1) {fprintf(stderr, FAILED); exit(1);}
			total_written += bytes_written;	
		}

		bytes_remaining -= bytes_read;

        } while (1);
}
*/
void transfer(int from_fd, int to_fd, char *buffer, ssize_t buf_size, ssize_t total_bytes) {
    ssize_t bytes_remaining = total_bytes;

    while (bytes_remaining > 0) {
        ssize_t to_read = (bytes_remaining < buf_size) ? bytes_remaining : buf_size;
        ssize_t bytes_read = read(from_fd, buffer, to_read);

        if (bytes_read == -1) {
            fprintf(stderr, FAILED);
            exit(1);
        }
        if (bytes_read == 0) break; // EOF before reading full content? it's okay.

        ssize_t total_written = 0;
        while (total_written < bytes_read) {
            ssize_t bytes_written = write(to_fd, buffer + total_written, bytes_read - total_written);
            if (bytes_written == -1) {
                fprintf(stderr, FAILED);
                exit(1);
            }
            total_written += bytes_written;
        }

        bytes_remaining -= bytes_read;
    }
}

//--------------------------------------------------------------------------------------------

int main(void){
	char cmd_buffer[LONGEST_HEADER] = {0};
	char io_buffer[LONGEST_HEADER] = {0};
	size_t count = sizeof(cmd_buffer);
	(void) read_command_header(cmd_buffer, count);
	char *mode = strtok(cmd_buffer, "\n");

	//GET
	if (strcmp(mode, "get") == 0) { 
		char *path_in = strtok(NULL, "\n");
		//Missing path for infile?
		if (path_in == NULL) {fprintf(stderr, INVALID); exit(1);}
		
		int in_file = open(path_in, O_RDONLY);
		//Valid infile? -- ex. file conventions good
		if (in_file == -1) { fprintf(stderr, INVALID); exit(1); }
		int out_file = 1;
		//Metadata
		struct stat sb;
		if (fstat(in_file, &sb) == -1) {fprintf(stderr, FAILED); exit(1);}
		if (S_ISDIR(sb.st_mode)) {fprintf(stderr, INVALID); exit(1);}

		//Additional content? 
		if (strtok(NULL, "\n") != NULL){fprintf(stderr, INVALID); exit(1);}

		//reading and printing
		fprintf(stderr, "File is %s\n", path_in);
		transfer(in_file, out_file, io_buffer, count, SSIZE_MAX);
		close(in_file);

	} else if (strcmp(mode, "set") == 0) {
	//SET
		int in_file = 0;
		char *path_out = strtok(NULL, "\n");
		if (path_out == NULL) {fprintf(stderr, INVALID); exit(1);}
		
		int out_file = creat(path_out, 0666);
		if (out_file == -1) { fprintf(stderr, FAILED); exit(1); }
		
		char *length_str = strtok(NULL, "\n");
		if (length_str == NULL) { fprintf(stderr, INVALID); exit(1); }	
		ssize_t length = atoi(length_str);
		if (length == -1){fprintf(stderr, INVALID);exit(1);}

		//reading and printing
		transfer(in_file, out_file, io_buffer, count, length);
		close(out_file);
		fprintf(stdout, "OK\n");
	}else{
		fprintf(stderr, INVALID);
		exit(1);
	}
	
	exit(0);
}

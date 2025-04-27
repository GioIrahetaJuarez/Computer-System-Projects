#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <regex.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/stat.h>
#include "iowrapper.h"
#include "listener_socket.h"
#include "protocol.h"

#define REQUEST_LINE_REGEX "(" TYPE_REGEX ") (" URI_REGEX ") (" HTTP_REGEX ")"
#define HEADER_FIELD SEPARATOR "(" HEADER_FIELD_REGEX ")?: (" HEADER_VALUE_REGEX ")?" 
#define SEPARATOR "\r\n" 

#define OK 200
#define CREATED 201
#define BAD_REQUEST 400
#define FORBIDDEN 403
#define NOT_FOUND 404
#define SERVER_ERROR 500
#define NOT_IMPLEMENTED 501
#define NOT_SUPPORTED 505

//Global
int status_code;

typedef struct {
	char method[8+1];
	char uri[63+2];						//1. Dot 2. null
       	char version[7+1];
	int length;
	char *leftover_cursor;
	ssize_t leftover_length;

} Header_data;

//Functions------------------------------------------------------------------------------
const char *code_message(int code){
	switch(code){
		case OK: return "OK\n";
		case CREATED: return "Created\n";
		case BAD_REQUEST: return "Bad Request\n";
		case FORBIDDEN: return "Forbidden\n";
		case NOT_FOUND: return "Not Found\n";
		case SERVER_ERROR: return "Internal Server Error\n";
		case NOT_IMPLEMENTED: return "Not Implemented\n";
		case NOT_SUPPORTED: return "Version Not Supported\n";
		default: fprintf(stderr, "ERROR NOT VALID CODE"); return "";
	}
}

const char *code_text(int code){
	switch(code){
		case OK: return "OK";
		case CREATED: return "Created";
		case BAD_REQUEST: return "Bad Request";
		case FORBIDDEN: return "Forbidden";
		case NOT_FOUND: return "Not Found";    
		case SERVER_ERROR: return "Internal Server Error";  
		case NOT_IMPLEMENTED: return "Not Implemented";  
		case NOT_SUPPORTED: return "Version Not Supported";    
		default: fprintf(stderr, "ERROR NOT VALID CODE"); return ""; 
	}
}

ssize_t write_block(int client_socket, char buffer[], ssize_t count, ssize_t total_bytes) {
    ssize_t bytes_remaining = total_bytes;
    int isEmpty = 1;
    ssize_t total_written = 0;

    while (bytes_remaining > 0) {
        ssize_t to_write = (bytes_remaining < count) ? bytes_remaining : count;
        ssize_t bytes_written = write(client_socket, buffer + (total_bytes - bytes_remaining), to_write);


        if (bytes_written == -1) {fprintf(stderr,"Error writing bytes");return -1;}
        total_written += bytes_written;
        if (bytes_written == 0 && isEmpty == 1) {return -2;}
        if (bytes_written == 0) {return total_written;}
        bytes_remaining -= bytes_written;
        isEmpty = 0;
    }

    return total_written;
}

void deliver_response(int socket, int code, Header_data *header_data){
	char buffer[MAX_HEADER_LEN];
	const char *phrase = code_text(code);
	int len;	
	if (code != OK || code != CREATED) {
		const char *message = code_message(code);
        	header_data->length = strlen(message);
    		len = snprintf(buffer, sizeof(buffer), 
			"%s %d %s\r\nContent-Length: %d\r\n\r\n%s", 
			HTTP_VERSION, code, phrase, header_data->length, message);
	}else{
		len = snprintf(buffer, sizeof(buffer),
			"%s %d %s\r\nContent-Length: %d\r\n\r\n",
			HTTP_VERSION, code, phrase, header_data->length);
	}
	
	if (len) {
		ssize_t result = write_block(socket, buffer, sizeof(buffer), len);
        	if ( result == -1) {
       		     perror("write_n_bytes failed");
        	}else{
			printf("Supposedly wrote to socket");
		}
    	}else{
		printf("Error failed in snprintf");
	}
}

int get_file_size(const char *filename) {
    struct stat st;
    if (stat(filename, &st) == 0) {
        return (int) st.st_size;
    } else {
        // Handle error
        printf("GEt file size failed");
	exit(1);
    }
}

//////////MODES////////////////////////////////////////////////
void get(int socket, Header_data  *header_data){
	printf(">>>>In get function\n");
	
	//Check URI validity
	printf("Trying to open URI: '%s'\n", header_data->uri);
	if (access(header_data->uri, F_OK) != 0) {deliver_response(socket, NOT_FOUND, header_data);return;}
	if (access(header_data->uri, R_OK) != 0) {deliver_response(socket, FORBIDDEN, header_data);return;}

	//Open and handle errors 
	int source_fd = open(header_data->uri, O_RDONLY);
	if (source_fd == -1) {printf("File not able to be opened\n"); deliver_response(socket, SERVER_ERROR, header_data); return;}

	//Get length
	if (header_data->length == -1) {
		header_data->length = get_file_size(header_data->uri);
	}
	
	//Create valid response + body
	printf("Generating response\n");
	deliver_response(socket,OK, header_data);
	pass_n_bytes(source_fd, socket, header_data->length);
	
	close(source_fd);
}


void transfer(int from_fd, int to_fd, char *buffer, ssize_t buf_size, ssize_t total_bytes) {
    ssize_t bytes_remaining = total_bytes;
    while (bytes_remaining > 0) {
        ssize_t to_read = (bytes_remaining < buf_size) ? bytes_remaining : buf_size;
        ssize_t bytes_read = read(from_fd, buffer, to_read);

        if (bytes_read == -1) {
            fprintf(stderr, "Failed to read in transfer");
            exit(1);
        }
        if (bytes_read == 0)
            break; // EOF before reading full content? it's okay.

        ssize_t total_written = 0;
        while (total_written < bytes_read) {
            ssize_t bytes_written
                = write(to_fd, buffer + total_written, bytes_read - total_written);
            if (bytes_written == -1) {
                fprintf(stderr, "Failed to write in transfer");
                exit(1);
            }
            total_written += bytes_written;
        }

        bytes_remaining -= bytes_read;
    }
}

void put(int socket, Header_data *header_data) {
    printf(">>>>In put function\n");
    int created_or_accessed = OK;

    // Check if URI is valid and can be written to
    printf("Trying to write to URI: '%s'\n", header_data->uri);
    // Check if directory exists and is accessible
    if (access(header_data->uri, F_OK)!= 0) {created_or_accessed = CREATED;}

    // Open the file for writing
    int dest_fd = creat(header_data->uri, 0644);
	if (dest_fd == -1) {
    		deliver_response(socket, FORBIDDEN, header_data);return;
	}

    // Get the content length from the header
    int content_length = header_data->length;
    if (content_length <= 0) {
        printf("Missing or invalid Content-Length\n");
	close(dest_fd);
        return;
    }

    // Write any body data we've already read
    char leftover_buffer[header_data->leftover_length];
    char transfer_buffer[MAX_HEADER_LEN];
    char *leftover_cursor = header_data->leftover_cursor;
    int result = write_block(dest_fd, leftover_cursor, sizeof(leftover_buffer), content_length);
    if (result == -1) {fprintf(stderr, "Error printing");close(dest_fd);return;} 
    if (result == 0) {fprintf(stderr, "Nothing written");} 
    
    if (content_length != 0) {
	    printf("Pure untapped body length was %zd", header_data->leftover_length);
	    transfer(socket, dest_fd, transfer_buffer, sizeof(transfer_buffer), content_length);
    }
    // Close the file
    close(dest_fd);

    // Send success response
    printf("File written successfully\n");
    deliver_response(socket, created_or_accessed, header_data);
}

void check_for_length(char *cursor, regmatch_t key, regmatch_t value, Header_data *header_data_ptr){
// Extract key string
    int key_len = key.rm_eo - key.rm_so;
    char key_str[key_len + 1];
    snprintf(key_str, key_len + 1, "%.*s", key_len, cursor + key.rm_so);
    // Compare key
    if (strcmp(key_str, "Content-Length") == 0) {
       	// Extract value string
        int val_len = value.rm_eo - value.rm_so;
        char val_str[val_len + 1];
        snprintf(val_str, val_len + 1, "%.*s", val_len, cursor + value.rm_so);

        // Convert to number safely
        char *endptr;
        long val = strtol(val_str, &endptr, 10);
        if (*endptr == '\0' && val >= 0) {
            header_data_ptr->length = (int)val;
            printf(">> Stored Content-Length: %d\n", header_data_ptr->length);
        } else {
            fprintf(stderr, "Invalid Content-Length value\n");
        }
    }
}
//////////Parsing//////////////////////////////////////////////

int parse_header(char buffer[], Header_data *header_data_ptr) {
	printf(">>> Entered parse_header\n");
	regex_t regex;
	regmatch_t header_matches[4];
	regmatch_t m[3];
	int reti;

	//Header---------------------------------------
	reti = regcomp(&regex, REQUEST_LINE_REGEX, REG_EXTENDED);
	if (reti) {fprintf(stderr, "Couldnt compile regex\n"); exit(1);}
	
	reti = regexec(&regex, buffer, 4, header_matches, 0);
	if (reti == 0){	
		//Check method
		int start = header_matches[1].rm_so;
       	        int end = header_matches[1].rm_eo;
		if (start == -1 || end == -1) {regfree(&regex);return BAD_REQUEST;}
		if (start != 0){printf("Not at the start"); regfree(&regex); return BAD_REQUEST;}

		snprintf(header_data_ptr->method, end-start+1, "%.*s", end - start, buffer + start);
		printf("Mode: %s\n", header_data_ptr->method);

		//Check uri
                start = header_matches[2].rm_so;
                end = header_matches[2].rm_eo;
                if (start == -1 || end == -1) {regfree(&regex);return BAD_REQUEST;}

		snprintf(header_data_ptr->uri, end-start+2, ".%.*s", end - start, buffer + start);
		printf("URI: %s\n", header_data_ptr->uri);

		//Check version
                start = header_matches[3].rm_so;
                end = header_matches[3].rm_eo;
                if (start == -1 || end == -1) {regfree(&regex);return BAD_REQUEST;}
		//Checking if version is correct
		size_t len_http = header_matches[3].rm_eo - header_matches[3].rm_so;
		if (len_http != strlen(HTTP_VERSION) || 
		strncmp(buffer + header_matches[3].rm_so, HTTP_VERSION, len_http) != 0){
    			regfree(&regex);
			return NOT_SUPPORTED;
		}

		snprintf(header_data_ptr->version, end-start+1, "%.*s", end - start, buffer + start);
		printf("Version: %s\n", header_data_ptr->version);

	}else{
		regfree(&regex);
                return BAD_REQUEST;
	}

	//Checking end of header
	char* cursor = buffer + header_matches[3].rm_eo;
	if (cursor[0] != '\r') {
		regfree(&regex);
		return BAD_REQUEST;
	}
	
	regfree(&regex);

	//Field List------------------------------------
	reti = regcomp(&regex, HEADER_FIELD, REG_EXTENDED);
	if (reti) {fprintf(stderr, "Couldnt compile regex\n"); exit(1);}
	

	while (1){
		
		//Checking fields end in CRTFL
		if (cursor[0] != '\r' && cursor[0] != '\n') {
                	regfree(&regex);
                	return BAD_REQUEST;
        	}

		//Stop when \r\n\r\n
		if (cursor[0] == '\r' && cursor[1] == '\n' &&
		    cursor[2] == '\r' && cursor[3] == '\n') {
			printf("exiting");
                        cursor += 4;
			break;
                }
		
		reti = regexec(&regex, cursor, 3, m, 0);
		if (reti == 0){
			//Match
			printf("Name:  %.*s\n",(int)(m[1].rm_eo - m[1].rm_so), cursor + m[1].rm_so);
			printf("Value: %.*s\n",(int)(m[2].rm_eo - m[2].rm_so), cursor + m[2].rm_so);
			//Length
			check_for_length(cursor, m[1], m[2], header_data_ptr); 
		}else{
			//Not match
			printf("Malformed header list");
			regfree(&regex);
			return BAD_REQUEST;
		}

		//advance past this header field
    		cursor += m[0].rm_eo;
	}
	
	printf("Clear that shit");	
	regfree(&regex);
	return OK;
}
     

//1 is good
//0 is empty connection 
//-1 is error 
ssize_t read_block(int client_socket, char header_buffer[], ssize_t count, ssize_t total_bytes){
	ssize_t bytes_remaining = total_bytes;
	int total_bytes_read = 0;
	int isEmpty = 1;

	while (bytes_remaining > 0){
		ssize_t to_read = (bytes_remaining < count ) ? bytes_remaining : count;
		ssize_t bytes_read = read(client_socket, header_buffer + (total_bytes - bytes_remaining), to_read);	

		if (bytes_read == -1){fprintf(stderr, "Error reading bytes");return -1;}
		total_bytes_read += bytes_read;
		if (bytes_read == 0 && isEmpty == 1){return -2;}
		if (bytes_read == 0){ return total_bytes_read;}
		bytes_remaining -= bytes_read;
		isEmpty = 0;
	}

	return total_bytes_read;
}


void dump(int client_socket, char header_buffer[], ssize_t count){
        ssize_t bytes_read;
	while (1){
                bytes_read = read(client_socket, header_buffer, count);
		if (bytes_read == -1){ return;}
		if (bytes_read == 0){ return;}
        }
        return;
}

//Main-------------------------------------------------------------
int main(int argc, char* argv[]) {
	
	char header_buffer[MAX_HEADER_LEN + 1] = {0};
	int port = atoi(argv[1]);
	if (argc > 2){printf("too many arguments");exit(1);}

	//Create socket
	printf("Creating socket with ls_new(Port:%i)\n", port);
	struct Listener_Socket* listener_socket = ls_new(port);
	if (listener_socket == NULL) {fprintf(stderr,"Invalid Port\n"); goto end;}
	
	while(1){
		int code = OK;
		//Clear buffer
		memset(header_buffer, 0, MAX_HEADER_LEN);
		//Create client connection
		int client_socket = ls_accept(listener_socket);
		if (client_socket == -1) {fprintf(stderr,"Error opening socket\n"); goto end;}
		printf("Listening into socket with ls_accept(socket)\n");
			
		//Read HTTP header
		Header_data header_data;
                header_data.length = -1;
		printf("About ot read data");
		int bytes_read = read_block(client_socket, header_buffer, MAX_HEADER_LEN, MAX_HEADER_LEN);

		if (bytes_read == -1) {fprintf(stderr, "Error reading header\n"); goto close;}
		if (bytes_read == -2) {fprintf(stderr, "Read 0 bytes\n"); code = BAD_REQUEST;} 
		header_buffer[MAX_HEADER_LEN] = '\0';	//Add null terminator

		//Finding CRLF
		header_data.leftover_cursor = strstr(header_buffer, "\r\n\r\n");
		if (header_data.leftover_cursor == NULL){
			printf("Doesnt have ctrlf");
			code = BAD_REQUEST;
			;
		}else{
			header_data.leftover_cursor += 4;
			header_data.leftover_length = ((header_buffer + bytes_read) - header_data.leftover_cursor); //Ignoring null terminator now
		}
		//Parse Header
		if (code == OK){ 
			code = parse_header(header_buffer, &header_data);
		}

		//If error
		if (code == OK){
			if (strcmp(header_data.method,"GET") == 0){
				get(client_socket, &header_data);
			}
			else if (strcmp(header_data.method,"PUT") == 0){
				put(client_socket, &header_data);
			}
			else{
				deliver_response(client_socket, NOT_IMPLEMENTED, &header_data);}
		}else{
			deliver_response(client_socket, code, &header_data);	
		}

		dump(client_socket,header_buffer,sizeof(header_buffer));
		printf("Successfully deleting connection\n");
		close(client_socket);
	}
	
	//CLOSE-------------------------------------------------
	ls_delete(&listener_socket);
	printf("Successfuly deleted socket\n");

	return 0;

	///--------------Error Handling-------------------------
close: 
	ls_delete(&listener_socket);
	exit(1);	
end:	
	exit(1);
}

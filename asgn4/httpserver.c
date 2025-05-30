#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include "rwlock.h"
#include "linked_list.h"
#include "listener_socket.h"
#include "queue.h"
#include "connection.h"
#include "request.h"
#include "response.h"

#define CREATED 1
#define OK 0
//Global: Queue
queue_t* queue = NULL;
List* link_list = NULL;

//---------------------------------------------------------
//Small Helpers
uint64_t str_to_uint64(const char *str) {
	char *endptr;
	uint64_t result = strtoull(str, &endptr, 10);
	if (*endptr != '\0') {  
		exit(1);
	}
	return result;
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

const Response_t* check_get_uri(char* URI){
	//Check URI validity for GET
	if (access(URI, F_OK) != 0) {
		return &RESPONSE_NOT_FOUND;
	}
	struct stat sb;
   	stat(URI, &sb);
    	if (S_ISDIR(sb.st_mode) == 1) {
       		return &RESPONSE_FORBIDDEN;
	}
	
	if (access(URI, R_OK) != 0) {
	    return &RESPONSE_FORBIDDEN;
	}
	return &RESPONSE_OK;
}



//Request type functions-----------------------------------
const Response_t* get(conn_t* connection, char* URI, rwlock_t* lock){
	//File Count 
	reader_lock(lock);
	//-------------------------------------------------Reader lock

	const Response_t* code = check_get_uri(URI);
	if (code != &RESPONSE_OK){
		reader_unlock(lock);//----------------------unlock
		return code;
        }
	uint64_t count = (uint64_t) get_file_size(URI);

	//Open and handle errors
	int source_fd = open(URI, O_RDONLY);
	if (source_fd == -1) {
        	printf("File not able to be opened\n;");
		reader_unlock(lock);
		return &RESPONSE_INTERNAL_SERVER_ERROR;
		//-------------------------------------------RWLOCK unlock
    	}
	//Send
	conn_send_file(connection, source_fd, count);
	reader_unlock(lock);
	//Close
	close(source_fd);
	//--------------------------------------------------RWLOCK unlock
	return &RESPONSE_OK;
}

const Response_t* put(conn_t* connection, char* URI, char* content_length, rwlock_t* lock){
	if (content_length == NULL){
		return &RESPONSE_BAD_REQUEST;
	}

	uint64_t count = str_to_uint64(content_length);
	if (count < 0) {
        	printf("Missing or invalid Content-Length\n");
        	return &RESPONSE_BAD_REQUEST;
	}

	int created_or_accessed = OK;
	
	writer_lock(lock);
	// Check if URI is valid
	if (access(URI, F_OK) != 0) {
        	created_or_accessed = CREATED;
	}
	
    	int dest_fd = creat(URI, 0644);
    	if (dest_fd == -1) {
		writer_unlock(lock);
        	return &RESPONSE_FORBIDDEN;
    	}
	
	conn_recv_file(connection,dest_fd);
	
	close(dest_fd);
	writer_unlock(lock);
	
	if (created_or_accessed == CREATED){
		return &RESPONSE_CREATED;
	}
	
	return &RESPONSE_OK;
}

//Functions==============================================================================
void* thread_function(void* arg){
	while(1){
		const Response_t* code = &RESPONSE_OK;
		void* client_socket = NULL;
		
		queue_pop(queue,&client_socket);
		int client_fd = (int)(intptr_t) client_socket;
		
		//Process
		conn_t* connection = conn_new(client_fd);
		const Response_t* response = conn_parse(connection);//THIS PASSES NULL IF OK
		if (response == NULL){
			printf("A null is loose\n");
			response = &RESPONSE_OK;
		}
		code = response;
		if (code != &RESPONSE_OK){goto end;}

		const Request_t* request_type = conn_get_request(connection);
                const char* request_type_str = request_get_str(request_type);
		char* URI = conn_get_uri(connection);
		char* content_header = "Content-Length";
		char* id_header = "Request-Id";
		char* content_length = conn_get_header(connection,content_header);
		char* request_id = conn_get_header(connection, id_header);
		
		//Access uri linked list
		printf("Entering critical section");
		pthread_mutex_lock(getlock(link_list));
		//Critical section
		rwlock_t* lock = list_find(link_list,URI);
	
		if (lock == NULL){
			printf("Couldnt find lock -- creating\n");
			list_add(link_list, URI);
			lock = list_find(link_list,URI);
		}
		//
		printf("Returning lock\n");
		pthread_mutex_unlock(getlock(link_list));		
		printf("exited just fine\n");

		//Handling Request types
		if (strcmp(request_type_str, "GET") == 0){
			printf("*****STARTED GET*****\n");
			code = get(connection, URI, lock);
			if (code != &RESPONSE_OK){
				conn_send_response(connection,code);
			}
		}
		else if (strcmp(request_type_str, "PUT") == 0){
			printf("*****STARTED PUT******\n");
			code = put(connection, URI, content_length, lock);
			conn_send_response(connection,code);
		}
		else{
			printf("*****NOT IMPLEMENTED*****");
			code = &RESPONSE_NOT_IMPLEMENTED;
end:
			conn_send_response(connection,code);
		}
		//---
		printf("Entered end\n");
		fprintf(stderr, "%s,/%s,%hu,%s\n",request_type_str,URI,response_get_code(code),request_id);
		close(client_fd);
	}
	return arg;
}

//Main===================================================================================
int main(int argc, char* argv[]){
	//Get-options--
	int thread_num = 4;
	int opt;
	while ((opt = getopt(argc,argv,"t:")) != -1){
		switch(opt) {
			case 't':
			thread_num = atoi(optarg);
			break;
			default:
		       	printf("Bad input flag");	
			exit(1);
		}
	}
	if (optind >= argc){
		printf("Missing required port");
		exit(1);
	}
	int port = atoi(argv[optind]);
	//------------
	
	//Uri-library
	//
	//Create linked list array to store uri? 

	//Queue 
	queue = queue_new(thread_num);
	//List
	link_list = list_create();
	//Threads
	pthread_t threads[thread_num];
	for (int i=0; i < thread_num; i++){
    		pthread_create(&threads[i], NULL, thread_function, NULL);
	}
	
	//Port
	Listener_Socket_t* listener_socket = ls_new(port);
	if (listener_socket == NULL) {
        	printf("Socket null %i", port);
		exit(1);
    	}

	int client_socket;
	void** connection;
	printf("In main thread\n");
	//Main Loop	
	while(1){
		client_socket = ls_accept(listener_socket);
		printf("recieved client socket\n");
		if (client_socket != -1){
			connection = (void*)(intptr_t) client_socket;
			queue_push(queue, connection);
		}
	}

	//joining threads
	for (int i=0; i < thread_num; i++){
                pthread_join(threads[i], NULL);
        }

	queue_delete(&queue);
	list_destroy(&link_list);
		//------------------------------------------------
}

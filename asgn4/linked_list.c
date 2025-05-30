#include <string.h>
#include <stdio.h>
#include <pthread.h>
#include <stdlib.h>
#include "rwlock.h"
#include "linked_list.h"

typedef struct Node {
    char* uri;              		// Identifier for the resource (e.g., file path)
    rwlock_t* lock;
    struct Node* next;
} Node;


typedef struct List {
    Node* head;
    pthread_mutex_t lock;
} List;

//------------------------------------------------

List* list_create(void){
    List* list = malloc(sizeof(List));
    if (!list) return NULL;
    list->head = NULL;
    pthread_mutex_init(&(list->lock),NULL);
    return list;
}

int list_add(List* list, char* uri) {
    if (!list) return -1;
    Node* node = malloc(sizeof(Node));
    // Copy the URI string to store
    node->uri = strdup(uri);
    if (!node->uri) {
        free(node);
        return -1;
    }
    rwlock_t* lock = rwlock_new(0,1);
    node->lock = lock;
    node->next = list->head;
    list->head = node;
    return 0;
}

void list_destroy(List** list_ptr) {
    if (!list_ptr || !*list_ptr) return;

    List* list = *list_ptr;
    Node* current = list->head;
    while (current) {
        Node* next = current->next;
        rwlock_delete(&(current->lock));
        free(current->uri);
        free(current);
        current = next;
    }
    pthread_mutex_destroy(&(list->lock));
    free(list);
    *list_ptr = NULL;  // prevent dangling pointer
}

rwlock_t* list_find(List* list, char* uri) {
    if (!list) return NULL;

    Node* current = list->head;
    while (current) {
        if (strcmp(current->uri, uri) == 0) {
            return current->lock;
        }
        current = current->next;
    }
    return NULL; // Not found
}

pthread_mutex_t* getlock(List* list){
	return (&(list->lock));
}

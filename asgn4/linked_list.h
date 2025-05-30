typedef struct Node Node;
typedef struct List List;

//------------------------------------------------

List* list_create(void);
int list_add(List* list, char* uri);
void list_destroy(List** list);
rwlock_t* list_find(List* list, char* uri);
pthread_mutex_t* getlock(List* list);

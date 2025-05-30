EXECBIN  = httpserver
OBJECTS  = httpserver.o linked_list.o

CC       = clang
FORMAT   = clang-format
CFLAGS   = -Wall -Wpedantic -Werror -Wextra -DDEBUG

.PHONY: all clean format

all: $(EXECBIN)

$(EXECBIN): $(OBJECTS)
	$(CC) $(CFLAGS) $(OBJECTS) asgn4_helper_funcs.a -o $@

httpserver.o : httpserver.c linked_list.h
	$(CC) $(CFLAGS) -c $<

linked_list.o: linked_list.c linked_list.h
	$(CC) $(CFLAGS) -c $<

clean:
	rm -f $(EXECBIN) $(OBJECTS)

nuke: clean
	rm -rf .format

format: $(FORMATS)

.format/%.c.fmt: %.c
	mkdir -p .format
	$(FORMAT) -i $<
	touch $@

.format/%.h.fmt: %.h
	mkdir -p .format
	$(FORMAT) -i $<
	touch $@

valgrind: $(EXECBIN)
	$(VALGRIND) leak-check=full --show-leak-kinds=all ./$(EXECBIN)

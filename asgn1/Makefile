EXECBIN  = memory
SOURCES  = memory.c
OBJECTS  = memory.o
FORMATS  = memory.fmt

CC       = clang
FORMAT   = clang-format
CFLAGS   = -Wall -Wextra -Werror -pedantic

# Valgrind check
VALGRIND = valgrind --leak-check=full

.PHONY: all clean format valgrind

# Default target to build the program
all: $(EXECBIN)

# Link object files to create the executable
$(EXECBIN): $(OBJECTS)
	$(CC) $(CFLAGS) -o $@ $^

# Compile source files into object files
%.o : %.c
	$(CC) $(CFLAGS) -c $<

# Clean up object and binary files
clean:
	rm -f $(EXECBIN) $(OBJECTS)

# Format the code using clang-format
format: $(FORMATS)

%.fmt: %.c
	$(FORMAT) -i $<
	touch $@

# Run the program with Valgrind
valgrind: $(EXECBIN)
	$(VALGRIND) ./$(EXECBIN)

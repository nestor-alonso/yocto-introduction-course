# Makefile - Builds libmessage.so and the hello executable that uses it.
# Homework 01-toolchain, Yocto introduction course.
# Date: 2026-12-10
# Usage: make, or make CROSS_COMPILE=aarch64-linux-gnu- for another toolchain.

CROSS_COMPILE ?= aarch64-linux-
CC = $(CROSS_COMPILE)gcc

all: hello libmessage.so

# Compile the library source as position-independent code.
message.o: message.c message.h
	$(CC) -fPIC -c -o message.o message.c

# Build the shared library and give it the SONAME libmessage.so.
libmessage.so: message.o
	$(CC) -shared -Wl,-soname,libmessage.so -o libmessage.so message.o

# Link hello against the library by name, and let it find the library in its own directory at runtime.
hello: main.c message.h libmessage.so
	$(CC) -o hello main.c -L. -lmessage -Wl,-rpath,'$$ORIGIN'

clean:
	rm -f hello libmessage.so message.o

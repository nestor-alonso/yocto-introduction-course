/*
 * message.c - Implementation of libmessage.so.
 * Homework 01-toolchain, Yocto introduction course.
 * Date: 2026-12-10
 */
#include <stdio.h>
#include "message.h"

/* Prints the greeting from the shared library */
void print_message(void)
{
    puts("Hello from a shared library!");
}

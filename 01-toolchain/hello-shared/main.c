/*
 * main.c - Executable that uses libmessage.so.
 * Homework 01-toolchain, Yocto introduction course.
 * Date: 2026-12-10
 */
#include "message.h"

/* Calls the shared library once and exits with success */
int main(void)
{
    print_message();
    return 0;
}

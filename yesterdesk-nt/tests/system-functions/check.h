/* A check per documented expectation: "ok" or "FAIL" with the values. */
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0a00
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
static int checks, failures;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf( "FAIL line %d: %s: ", __LINE__, #cond ); \
    printf( __VA_ARGS__ ); printf( "\n" ); } } while (0)
#define DONE(name) do { printf( "%s (%d-bit): %d checks, %d failures\n", name, (int)sizeof(void *) * 8, checks, failures ); \
    return failures != 0; } while (0)
#define PROC(mod, name) ((void *)GetProcAddress( LoadLibraryA( mod ), name ))

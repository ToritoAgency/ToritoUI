#include <windows.h>
#include <stdio.h>

__attribute__((noinline)) static DWORD ticks(void) {
    return GetTickCount();
}

int main(int argc, char** argv) {
    if (argc > 1)
        *(volatile int*)0 = 1;
    (void)argv;
    Sleep(1000);
    OutputDebugStringA("hello");
    DWORD a = ticks();
    printf("%lu %d\n", a, IsDebuggerPresent());
    return 0;
}

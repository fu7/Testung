/* hello: the first ring-3 program on Glass 67 */
#include "syscall.h"

int main(void)
{
    print("Hello from user space!\n");
    print("I am a real ELF binary running in ring 3, pid ");
    print_num(getpid());
    print(".\nThe kernel loaded me from the filesystem.\n");
    return 0;
}

/* count: demonstrates preemptive multitasking -- the desktop keeps
   running (clock ticks, windows drag) while this sleeps and prints. */
#include "syscall.h"

int main(void)
{
    print("counting to 5 with 500 ms naps (pid ");
    print_num(getpid());
    print(")\n");
    for (int i = 1; i <= 5; i++) {
        sleep_ms(500);
        print("  tick ");
        print_num(i);
        print("\n");
    }
    print("done -- the GUI never froze.\n");
    return 5;
}

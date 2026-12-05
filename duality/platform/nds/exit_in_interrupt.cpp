// exit() called from inside an interrupt goes straight to _exit.
//
// The power button, and L+R+START+SELECT (tested by the stock BlocksDS ARM7 program every frame),
// make the ARM7 leave its main(). Its _exit, when a loader stub is in RAM, sends the ARM9 the
// special FIFO command 0x4000B ("ARM7 asks the ARM9 to reset") and waits. libnds's FIFO interrupt
// handler on the ARM9 answers with exit(0), still inside the interrupt. picolibc's exit first takes
// the lock around the atexit list, and taking a lock reads thread-local data, which libnds forbids
// while an interrupt handler runs: the red "Using TLS from IRQ" screen.
//
// The link step wraps exit (duality.mk: -Wl,--wrap=exit): every call to exit() reaches
// __wrap_exit, which can still call the C library's own exit as __real_exit. Inside an interrupt
// it skips the C library's clean-up and calls _exit, which jumps to the loader through the stub
// (or asks the ARM7 to power off if there is none). Nothing is lost: every store closes its files,
// which writes them out. libnds's master branch (November 2026) runs FIFO messages on a thread
// instead; drop this once a release has it.

#include <cstdint>
#include <unistd.h>

extern "C" {

// libnds's interrupt dispatcher counts the handlers running (its interruptDispatcher.s).
extern volatile uint16_t irq_nesting_level;

[[noreturn]] void __real_exit(int code);

[[noreturn]] void __wrap_exit(int code)
{
    if (irq_nesting_level != 0)
        _exit(code);
    __real_exit(code);
}

} // extern "C"

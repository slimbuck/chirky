/* Linked into every game module built for the Pi (PI_MODULE_END, Makefile).

   A C++ module's global objects, and the static objects inside its
   functions, are destroyed by handlers the compiler registers as each is
   made (__cxa_atexit, under the module's own handle). When the console
   unloads a module something has to run that module's handlers, or the
   memory those objects own is never freed: Buttonbrook left about 5 MB
   behind each time it was started. A GCC toolchain's start file for shared
   libraries does this. The zig toolchain `make pi` uses links no such file,
   so this is that step. Should a toolchain do both, the second pass finds
   nothing left to run. */
extern void __cxa_finalize(void *);
extern void *__dso_handle __attribute__((visibility("hidden")));

__attribute__((destructor)) static void module_end(void)
{
    __cxa_finalize(&__dso_handle);
}

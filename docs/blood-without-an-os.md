# Blood without an operating system

What Blood 0.0.19 needs before it runs as a kernel, found while booting this one. 0.0.20 builds it the same way, 0.0.22, 0.0.23 and 0.0.28 with one more step, 0.0.30 with two.

## What works as it is

Structs, enums, `Option`, `match`, generics, traits, `fails`, `?` and `catch`, constants, arrays, string literals, and all runtime checks. None of it needs Blood's runtime. An error type of one word, `fails` on every system call and `catch` at the entry cost no allocation and no thread-local storage. The whole kernel, with the parts of `std` it uses, compiles in about a second.

## What is missing, and the way around it

| Missing | Way around |
|---|---|
| A freestanding x86-64 target | `--emit staticlib --lto full` hands LLVM bitcode to lld, where `tools/build.sh` takes it. Up to 0.0.20 it was in the library itself. Since 0.0.29 one of the files isn't bitcode: the names of functions come as an object file, which goes into the last link. The script leaves out the unit with Blood's runtime, links the rest with ours, and compiles it with kernel rules: no red zone, no vector registers, frame pointers, kernel code model |
| Inline assembly | One extern service, `Hw`, whose functions are LLVM IR with inline assembly. They are inlined at link time, so each costs its instruction and nothing more |
| Raw memory in a bare entry point | Only an `@export` may provide `std.Unsafe`, and an `@export` that can fail a check is wrapped in `setjmp`. A signal-safe `@c_fn` is a bare function but can't provide it. So memory access goes through `Hw` too |
| Atomics on an address | `std.sync.Atomic` works only on its own cells, and the address forms are closed outside `std`. Also in `Hw` |
| Entry points kept by the build | A `@c_fn` that nothing names is dropped. `bn_library`, never called, takes their addresses |
| Mutable globals | A page reserved in assembly, at fixed offsets |
| A trap handler | The compiler calls `__blood_trap_*` with the source place. `arch/boot.S` defines those and hands them to the panic code |

## Easy to get wrong

- Without `lld` installed, `--lto full` writes machine code and says nothing. `tools/build.sh` checks for it.
- A value from a program can be any number, and Blood's checks turn an overflow into a stop of the whole kernel. Check the range before the first addition.
- An inline assembly read that isn't marked as reading memory can move above the write it depends on. Reading through `%gs` as a load from address space 256 avoids it.
- In LLVM IR an instruction that changes the flags must say `~{flags}`. `~{cc}`, the name C uses, is ignored without a word, and a comparison made before a `popfq` is then read after it. `tools/gen-hw.sh` refuses unknown names.
- `match` arms that call a function which never returns still need a value of the right type.

## What must stay out for now

`Vec`, `Map`, `Box`, growing a `str`, and text with `$name` in it use Blood's heap. That needs 12 C library functions and thread-local storage, which on x86-64 is `%fs`, the register user programs own. The build stops if any thread-local access appears.

The way in later is to compile those accesses to `%gs`, give each kernel thread its own block, and put the kernel's allocator behind `malloc`. It is only worth it if a part of the kernel really wants those types.

## What would help from the compiler

In order: a freestanding `x86_64-unknown-none` target, inline assembly, a way for a bare `@c_fn` to use `std.Unsafe`, and the address forms of atomics.

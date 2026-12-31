# Vitte native C FFI status

## Architecture

`extern proc` declares a body-less function checked by the Vitte semantic
frontend and lowered to an LLVM external symbol. The compiler emits an object
file, and the `vitte` driver links it with Vitte's hosted C runtime and any
explicit native linker inputs. Selected Vitte procedures can be exported under
their source-level symbol names.

The grammar and C calling convention remain independent of LLVM. Unsupported
foreign signatures must fail with a diagnostic; LLVM type coercions must not
change the Vitte ABI silently.

## Current verified surface

The focused LLVM tests exercise scalar parameters and results (`Bool`, signed
and unsigned integers, and floating-point values), direct external C calls,
exported Vitte procedures, and host object linking on macOS ARM64 with LLVM
23.1.8. The same scalar and control-flow program passed the recorded prior
backend reference, documented in
[`tests/llvm/reference-baseline.md`](tests/llvm/reference-baseline.md).

`String` uses a Vitte representation of pointer, length, and capacity. It is not
a C `char *`. Do not pass strings, slices, arrays, or arbitrary structures by
value across C without target-specific layout and calling-convention tests.

## Limitations

Aggregate arguments and returns, pointers as general values, callbacks,
variadic calls, target-specific C typedefs, complete structure layout, and
cross-target ABI behavior are not fully supported by the LLVM backend. This
checkout does not establish Windows, Linux, FreeBSD, or Intel Mac FFI support.
A successful symbol resolution does not prove that the declared C prototype
matches the binary symbol.

## Build examples

```sh
vitte build library.vit --export add --static-lib -o libexample.a
vitte build main.vit --link-file ./build/host.o -o program
```

The driver passes linker arguments as separate process arguments. It does not
execute shell text from linker options.

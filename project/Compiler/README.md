# CBase compiler driver

Build the compiler with CMake:

```text
cmake -S project -B build
cmake --build build --config Release
```

With the Visual Studio generator, the executable is
`build\Release\cbase.exe`. Add that directory to `PATH` to use `cbase`
directly, or invoke the executable by its path. The runtime header is copied
next to the executable for `cbase run`.

Show compiler version information from a terminal with:

```text
cbase --version
```

It prints:

```text
Version: 1.0
Type: Transpiler
Compiler Version: V1
```

Running `cbase` with no arguments opens a restricted CBase prompt:

```text
cbase> help
cbase> create hello.cbase
cbase> compile hello.cbase -o generated.cpp
cbase> run hello.cbase
cbase> exit
```

The prompt accepts only CBase commands and does not execute operating-system
commands. `create` and `edit` open the built-in terminal editor. Enter C-- source
one line at a time; validation runs two seconds after the last submitted source
change, rather than reporting incomplete-code errors after every Enter. `:save`
validates immediately and refuses to save while the parser or backend reports
errors. `:help` lists the editor commands.

`compile` and `run` accept one or more `.cbase` files or directories.
Directories are searched recursively, duplicate paths are ignored, and files
are parsed in sorted path order as one program:

```text
cbase compile hello.cbase src -o generated.cpp
```

The compiler emits C++17 source. Compile it with the runtime header directory
on the include path:

```text
cl /std:c++17 /EHsc /I project\Backend generated.cpp /Fe:hello.exe
```

The terminal process stays open until `exit` or `quit`. The editor validates
after a two-second pause following a source change and validates again before
saving. Parsing is not semantic analysis: type errors may still be caught later
by the generated C++ compiler.

`run` uses the installed CMake and C++ toolchain to build the generated C++17
program in a temporary directory, executes it, and removes the temporary
files. On Windows, CMake and Visual Studio C++ Build Tools must be installed.
The shell itself is not a replacement for PowerShell; only commands entered
inside the running CBase prompt are restricted.

The bundled runtime is in `Backend/CBaseRuntime.h`. Its public APIs are:

- Output: `print(value, ...)`
- Strings: `cbase_string_length`, `cbase_string_at`,
  `cbase_string_slice`, `cbase_string_concat`
- Integer arrays: `cbase_array_int_create`, `cbase_array_int_push`,
  `cbase_array_int_get`, `cbase_array_int_set`, `cbase_array_int_length`
- String arrays: `cbase_array_string_create`, `cbase_array_string_push`,
  `cbase_array_string_get`, `cbase_array_string_set`,
  `cbase_array_string_length`
- String-to-integer maps: `cbase_map_string_int_create`,
  `cbase_map_string_int_set`, `cbase_map_string_int_get`,
  `cbase_map_string_int_contains`
- String-to-string maps: `cbase_map_string_string_create`,
  `cbase_map_string_string_set`, `cbase_map_string_string_get`,
  `cbase_map_string_string_contains`

Arrays and maps are represented in C-- as integer handles. The former
`cbase_int_array_*`, `cbase_string_array_*`, `cbase_string_int_map_*`, and
`cbase_string_map_*` names remain available as compatibility aliases.

The runtime does not yet expose file or directory APIs; the C++ compiler driver
loads `.cbase` source files and passes their text to the frontend.

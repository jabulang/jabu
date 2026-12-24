<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/banner-escuro.png">
  <img alt="Jabu" src="assets/banner-claro.png" width="100%">
</picture>

[![Release](https://img.shields.io/github/v/release/jabulang/jabu?color=7A3CE0)](https://github.com/jabulang/jabu/releases)
[![License](https://img.shields.io/github/license/jabulang/jabu?color=2BD67B)](LICENSE)
[![Discord](https://img.shields.io/discord/1584264073011527691?color=B48CFF&label=discord)](https://discord.gg/EQHv5rhUmX)

</div>

**Native by nature.** A compiled programming language that is simple and fast.

[Português](README.md) · **English**

```
fn main() {
    let name = input("What's your name? ").trim()
    print("Hi, {name}! Your name has {name.length} letters.")

    for i in 1 to 3 {
        print("round {i}")
    }

    print(double(21))
}

fn double(x: int): int {
    return x * 2
}
```

## Why Jabu?

- **Fast:** compiles to a native program, with no Node or Python needed.
- **Errors before running:** types and names are checked at compile time, with the line of the problem.
- **Safe numbers:** if a calculation overflows, the program stops instead of giving a wrong result.
- **Text done right:** `"Antônio".length` is 7 and `"ação".upper()` is `"AÇÃO"`.

## Installation

Jabu runs on Windows, Linux (x86-64 and ARM64) and Termux on Android. More at [jabu.vinipires.dev](https://jabu.vinipires.dev).

### Windows

In PowerShell:

```
irm https://jabu.vinipires.dev/install.ps1 | iex
```

Nothing else to install: Jabu comes with a small C compiler (TinyCC). If you have `gcc` installed, Jabu uses it instead, and programs run faster.

#### "An Application Control policy has blocked this file"

This is Windows 11's **Smart App Control**. It blocks every program without a digital signature, which includes Jabu and the programs it builds on your PC. The same happens with C, Rust and Go. It can't be allowed for a single program, so it has to be turned off:

1. Open **Windows Security**.
2. Go to **App & browser control** → **Smart App Control settings**.
3. Choose **Off**.

Then run `jabu version` again.

### Linux, macOS and Termux

In a terminal:

```
curl -fsSL https://jabu.vinipires.dev/install.sh | sh
```

Needs a C compiler: `sudo apt install build-essential` on Ubuntu, `xcode-select --install` on a Mac, or `pkg install clang` on Termux.

To update later, run `jabu update`.

### Without the installer

Download the file for your system from [Releases](https://github.com/jabulang/jabu/releases), or build from source:

```
git clone https://github.com/jabulang/jabu.git
cd jabu
make
sudo make install
```

## Usage

```
jabu run hello.jabu     # build and run, leaving no files behind
jabu run                # run the project (the "main" of jabu.json)
jabu build hello.jabu   # create the executable in build/hello
jabu check hello.jabu   # look for errors without building
jabu c hello.jabu       # show the generated C code
jabu version            # show the version
jabu update             # update Jabu
```

## Packages

```
jabu init               # create jabu.json, main.jabu and .gitignore
jabu install discord    # install a package and save it in jabu.json
jabu install            # install everything in jabu.json
jabu remove discord     # remove a package
```

Packages go into `jabu_modules/` and are used with `import discord`.
See the list and how to publish yours at [jabulang/packages](https://github.com/jabulang/packages).

## What works today

| Feature | Example |
| --- | --- |
| Variables | `let name = "Ana"` (fixed), `var age = 20` (changes) and `const LIMIT = 10` (whole file) |
| Types | `int`, `bool`, `str`, only some values (`"get" \| "post"`), more than one type (`int \| str`) and `any` |
| Functions | `fn double(x: int): int { return x * 2 }`, defaults (`timeout: int = 30`) and named values (`get("/", timeout: 5)`) |
| Functions as values | `let f: fn(int): int = double`, `apply(double, 5)`, lists and structs of functions |
| Conditions | `if`, `else if`, `else`, and `if` as a value: `let color = if dark { "#fff" } else { "#000" }` |
| Match | `match n { 1 => ..., 2, 3 => ..., else => ... }`, also with types: `int => ...` |
| Loops | `for i in 1 to 10`, `while`, `break`, `continue` |
| Structs | `struct User { name: str }` and `User { name: "Ana" }` |
| Lists | `[1, 2, 3]`, `[int]`, `xs[0]`, `.add()`, `.remove()`, `.has()`, `for x in xs`, `for i, x in xs` |
| Maps | `{"Ana": 20}`, `{str: int}`, `ages["Ana"]`, `.get()`, `.has()`, `.remove()`, `for name, age in ages` |
| Optionals | `int?`, `none`, `value ?? 0`, `if let x = value { }` |
| Errors | `fn divide(a: int, b: int): int ! str`, `return error("...")`, `divide(1, 0)?`, `catch` |
| Operators | `+ - * / %`, `== != < <= > >=`, `and`, `or`, `!` |
| Memory | freed on its own by a garbage collector, like Go |
| Text | `"Hi, {name}!"`, `.split()`, `.replace()`, `.slice()`, `.index_of()`, `.to_int()`, `.join()` and more |
| Input and output | `print(x)` and `input("question")` |
| Modules | `import math`, `import lib/math as m`, `import math: double`, `pub fn` to export, and `pub import` for libs split in files |
| Formatting | `jabu fmt`, and `jabu fmt --check` for CI |
| Tests | `test "sum" { check_equal(sum(1, 2), 3) }` and `jabu test` |
| Packages | `jabu install name`, `import name`, and a `jabu.json` with the dependencies |
| Files | `import jabu/fs`, `fs.read("a.txt")?`, `fs.write(...)`, `fs.list("folder")` |
| JSON | `import jabu/json`, `json.parse(text)?`, `json.encode(value)` |
| Web | `import jabu/http`, a server with routes, and `http.fetch` to call APIs |
| WebSocket | `import jabu/ws`, `ws.connect("wss://...")`, `ws.send`, `ws.receive` |
| TCP and UDP | `import jabu/net`, `net.connect(host, port, tls: true)`, `net.listen`, `net.udp`, with `jabu/bytes` |
| Time and environment | `jabu/time` (`now`, `sleep`, `format`) and `jabu/env` (`get`, `args`) |

## An API in Jabu

```
import jabu/http

fn hello(req: http.Request): http.Response {
    let name = req.params["name"]
    return http.json(200, "\{\"hi\": \"{name}\"\}")
}

fn main() {
    http.serve(8080, [http.get("/hello/:name", hello)]) catch e {
        print(e)
    }
}
```

## Documentation

The language and the standard library, with examples, are in [docs](docs/README.md) (in Portuguese).
See also the programs in [examples](examples).

## Development

```
make debug   # build with memory checks
make test    # run the tests
python3 tools/check_docs.py   # check the examples in the docs
```

## Community

Join the [Discord](https://discord.gg/EQHv5rhUmX) to ask questions and follow development.

## License

[MIT](LICENSE)

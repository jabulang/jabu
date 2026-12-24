# Changelog

All notable changes to Jabu are listed here.
Jabu follows [Semantic Versioning](https://semver.org): 1.x versions only add things, and code that works keeps working.

## 1.17.0

### Added

- TLS on Windows, with Schannel, which comes with the system: `net.connect(..., tls: true)`, `start_tls` and `verify: false` now work there too, so the PostgreSQL and Redis packages connect to databases on the internet from Windows.

### Changed

- `let` and `var` outside a function now say to use `const` for a value of the whole file, instead of only "put it inside main".

## 1.16.1

### Fixed

- A folder import (`import "./commands/"`, `import "@/commands/"`) took only the files right inside the folder: `commands/moderacao/ban.jabu` was left out without a word. Now it takes the subfolders too, in the alphabetical order of the path, skipping hidden folders, `jabu_modules` and `build`.

## 1.16.0

### Added

- `jabu/net`: TCP and UDP. `net.connect(host, port)` with an optional timeout and `tls: true` (the certificate is checked, or with `verify: false` only encrypted, for your own servers; OpenSSL on Linux and macOS), `start_tls` for protocols that upgrade on the way (PostgreSQL, MySQL, SMTP), `read`, `read_exact(n)` and `read_line` that keep what is left for the next read, `net.listen` and `accept` for servers, `net.wait` and `net.wait_any` to serve many clients from one program without threads, and `net.udp` with `send_to` and `receive`. On Windows it works without TLS for now.
- `jabu/bytes`: a block of bytes that grows, one byte of memory per byte and zero bytes included, with numbers in big and little endian (`add_u32`, `u32`, `i32_le`...), texts ended by a zero byte, `slice`, `find`, `drop`, `hex` and `base64`. It's what `jabu/net` reads and writes.
- `jabu/crypto` over bytes, for login protocols and signatures: `sha256_bytes`, `sha1_bytes`, `md5_bytes`, `hmac_sha256_bytes`, `hmac_sha1_bytes`, `pbkdf2_sha256` (in C, since it is thousands of HMACs) and `random_bytes`.

### Fixed

- `x is Type` inside a module, with a struct of that module, said the type didn't exist.
- The error for a `jabu/...` that doesn't exist listed the standard library by hand, and it was out of date. Now the list comes from the modules that exist.
- `pub import`, so a lib split in many files can be used with one import, like `export ... from` in JavaScript. With `pub import "./client.jabu"` and `pub import "./types/"` in `jabcord.jabu`, whoever uses it writes `jabcord.new_client(...)` and `jabcord.Config {}` (or `import jabcord: Config`), even though those are in other files of the lib. What has no `pub` stays private, and files imported without `pub` stay for the lib only.

## 1.15.1

### Fixed

- On Windows, `jabu run` failed with `tcc: error: undefined symbol 'GetTickCount64'` in programs that use `time.clock()` (and `jabu/time` through other libs). The tcc that comes with Jabu doesn't know that function, so the runtime now looks it up when the program starts, and falls back to `GetTickCount` on very old Windows.

## 1.15.0

### Added

- An import can take folders from a config file of the project, read while compiling: `import "@/{config.locations.commands}/"` uses the text at `locations.commands` of the `pub const config` of a file imported above it. A lib like a Discord bot framework names its config file (`jabcord.config.jabu`), each project writes its folders there, and the lib loads them, like `seyfert.config` in JavaScript. The text must be fixed and stay inside the project, and the errors say which field is missing. A folder imported this way is called by the last name in the braces.

## 1.14.0

### Added

- `jabu/image` turns and mirrors: `rotate(degrees)` (90, 180 and 270 exact, any other angle with a background), `flip()`, `flop()`, `auto_orient()` from the EXIF of a photo, and `trim()` to cut off a border of one color.
- `jabu/image` mixes images: `paste(other, x, y)` with `"multiply"` and `"screen"`, `extend(top, right, bottom, left, color)` and `flatten(color)`.
- `jabu/image` filters, all on the same pixels, without a second image: `grayscale`, `brightness`, `saturation`, `gamma`, `hue`, `negate`, `normalize`, `tint`, `channel`, `blur` (the same speed for any radius), `sharpen`, `median`, `dilate`, `erode` and `convolve(kernel)`.
- `image.info(path)` reads the size, format, transparency, file size and EXIF (date, camera, orientation, GPS) without decoding the pixels. `image.load` keeps the orientation in `img.orientation`.
- `img.save_png(path, colors)` saves a PNG with a palette of up to 256 colors, one byte per pixel instead of four: icons, emojis and screenshots get much smaller with the same look.
- `img.to_bytes("png" | "jpg" | "bmp")` and `image.from_bytes(bytes)`, to work with images in memory.
- `resize(width, height, "lanczos")`, sharper than the default box filter and good for making images bigger.

### Changed

- The compiler carries the C runtime without its comments, so it stays almost the same size with all of the above.

## 1.13.0

### Added

- A `fn(...) { }` written inside other code can use the variables around it (closures): `fn(passo: int): int { return inicio + passo }`. It keeps a copy of each one, taken when the fn is made, and can't change them. Functions inside functions work too.
- `match`: `match n { 1 => ..., 2, 3 => ..., else => ... }`, on `int`, `str`, `bool`, fixed values (`"get" | "post"`), types with `|` and `any`. Each line takes values, or types for `int | str`, where the value has that type inside the line. Without `else`, every option must have a line, and the error says which are missing.
- `==` and `!=` on lists, maps and structs, item by item and field by field. Two maps are equal with the same keys and values, in any order. `xs == []` asks if the list is empty.
- `jabu/http`: `http.before(f)` and `http.after(f)` run for every request, before and after the routes, and go in the same list; `http.limit(max, seconds)` answers 429 to an address that asks too much; `http.allow_from([...])` lets those sites call the API from the browser; `req.ip` is who asked, and `http.real_ip(req)` is who asked behind a proxy.
- `jabu fmt` writes the `.jabu` files of the project (or the one given) with the spacing and indentation of the docs, keeping comments, texts and single blank lines. `jabu fmt --check` only lists the files that would change and fails, for CI. `jabu fmt --stdin` and `jabu lsp` format for editors, so "Format Document" works.
- Tests without installing anything: `test "sum" { check(sum(1, 2) == 3) }` in files that end in `_test.jabu`, and `jabu test` runs every one of the project (or `jabu test file_test.jabu`). `check_equal(got, expected)` compares numbers, texts, lists, maps, structs and optionals, and a failure shows the file, the line and both values. A failed test does not stop the others, and `jabu test` ends with code 1 when something failed. `jabu run` ignores the tests. A `test` script in `jabu.json` still wins over the command.

## 1.12.2

### Added

- `const` outside the functions: `const LIMIT = 140`, or `pub const WHITE = "#ffffff"` for other files (`colors.WHITE`). A const can't change, and its value can be any expression.
- `if` as a value: `let color = if dark { "#fff" } else { "#000" }`, with `else if` too. Each side has one value, the `else` is required, and both sides give the same type.
- `@/` in imports starts from the project's folder (the one with `jabu.json`) instead of the importing file. A package in `jabu_modules` can read the project's folders, like `import "@/commands/"`, so a bot library can find each command file without anyone registering them.
- Defaults in parameters: `fn get(path: str, timeout: int = 30)`, called as `get("/")` or `get("/", timeout: 5)`. A default is a fixed value, like `30`, `"get"`, `true` or `[]`.

### Removed

- The AI functions (`fn f(): str = ai "..."`) and `jabu/ai`. They came in 1.12.0 and leave before they are used much: a model's answer changes on each call and costs money, which fits a package better than the language. A file that still has one gets an error that says so.

### Fixed

- A file named like a package, as `logger.jabu` with `import logger`, imported itself and gave "unknown function" errors. Now the import goes to the package in `jabu_modules`, and without one the error says the file is importing itself.
- `http.fetch` no longer passes the headers to `curl` as arguments, where other users of the same machine could see an API key with `ps`. They go in a temporary file that only your user can read, removed after the request. The body and the answer use the same kind of file.

## 1.12.1

### Added

- Named values in a call: `test("x", fn() {}, value: 7)`, or every value by name in any order. Positional values come first. An unknown name, a missing value or a value given twice is an error before the program runs.
- Fixed values as a type: `fn request(path: str, type: "get" | "post")`, or numbers like `1 | 2 | 3`. Inside, the value is a plain `str` or `int`. A call with a value that is not in the list, like `request("/", "put")`, does not compile, and the error lists the values that fit. They work in parameters, struct fields, `let`, `return` and lists.
- Types with `|`: `value: int | str | bool`, and `any` for a value of any type. `if value is int { ... }` opens the value, and inside the `if` it is an `int`. With two types, the `else` gets the other one. Lists, maps, struct fields and return types can use them too: `[int | str]`, `{str: int | str}`, `(int | str)?`.

## 1.12.0

### Added

- Functions written by a model: `fn total(order: Order): int ! str = ai "adds up the order"`. Each call asks an OpenAI-compatible server, set by `JABU_AI_KEY`, `JABU_AI_URL` and `JABU_AI_MODEL`, and checks that the answer has the function's type (`str`, `int`, `bool`, `[str]` or `[int]`). With `! str` the error comes back; without it, the program stops. Thanks to Bruno ([@ILove68](https://github.com/ILove68)).
- `jabu/image` opens PNG, JPG, BMP, GIF, TGA and PNM, and saves PNG, JPG and BMP. `image.load(path)` gives an `Image` with `width` and `height`; `pixel(x, y)` and `set(x, y, color)` read and paint pixels, `pixels()` gives every color, and `fit`, `resize`, `crop`, `copy` and `average` work on the whole image. Colors are `image.Color` (`r`, `g`, `b`, `a`), with `image.rgb`, `image.from_hex` and `color.hex()`. Decoding and encoding come from stb_image (public domain), only in programs that import `jabu/image`.
- `fs.read_bytes(path)` and `fs.write_bytes(path, bytes)` read and write files that are not text, as lists of numbers from 0 to 255.
- `list.repeat(n)` makes a new list with the items repeated n times, at its full size at once: `[false].repeat(1000)`.

### Faster

- Arithmetic checks overflow with the processor's own flag (gcc and clang), and the error paths are kept out of the fast code.
- The garbage collector no longer scans text, bytes and lists or maps of numbers and bools, which hold no pointers. Collections are faster, and the first one comes at 1 MB instead of 4 MB, so small programs use less memory.
- Numbers turn into text without `snprintf`, which was most of the time of code like `"item{i}"`.
- Copying a list of numbers, bools or text is one `memcpy`.
- The compiler stays small: stb_image goes in without the formats and comments Jabu doesn't use, and the runtime is stored in bigger pieces. With `jabu/image` inside, it went from 556 KB to 693 KB.
- In the benchmark, the map test went from 119 ms and 7.1 MB to 92 ms and 3.8 MB, and the primes test from 91 ms and 34 MB to 65 ms and 11 MB (it now makes its list with `repeat`, like the other languages do).

### Fixed

- `json.parse` reads an emoji written as two `\u` escapes (`\ud83d\ude00`) as one character.
- Installing and `jabu update` no longer use the GitHub API to find the latest version, so they don't fail with "API rate limit exceeded" when many people share one IP. They follow the redirect of `github.com/jabulang/jabu/releases/latest` instead, and use the API only if that fails. `jabu version` does the same.
- The benchmark adds Bun compiled (`bun build --compile`) and shows every language in the same order.

## 1.11.0

### Added

- `http.file(path)` sends a file as it is, byte by byte, so images, fonts and PDFs work. The `Content-Type` comes from the extension (`http.content_type`), and a missing file gives 404.
- `http.static("/", "public")` serves a folder: `/logo.png` answers with `public/logo.png`. It never leaves the folder (`..` doesn't pass), never shows hidden files, and a path with no file goes on to the other routes.
- Routes can take the rest of the path: `/docs/*page` matches `/docs/guias/api` with `req.params["page"]` as `"guias/api"`.
- `http.fallback(handler)`: your own page for when no route matches, in place of the plain "Not Found".

### Fixed

- A file whose name has symbols, like `[id].jabu` (a page of jabux), made C names that didn't compile. Those symbols now become `_` in the generated names.
- In scripts with `&&`, `|` or `;`, each command that starts with `jabu` now runs this same jabu, so they work even when jabu isn't in the PATH. On Windows the whole line goes quoted to `cmd`, which used to drop the quotes of the path.
- `jabu init` with a template that has a `dev` script tells you to run `jabu dev`.

## 1.10.0

### Added

- Scripts in `jabu.json`: `"scripts": { "start": "jabu run .", "test": "jabu run testes.jabu" }`, run with `jabu start`, `jabu test` or `jabu run start:prod`. Extra arguments go to the program, the script runs in the project's folder, and `NAME=value` at the start works on Windows too.
- Templates: `jabu init jup:bot meu-bot` starts a project from a template of a package of the registry (listed in `"templates"` of its `jabu.json`), or from a folder: `jabu init ./base/ novo`. It copies the files, names the project after the folder and installs its packages.
- `time.snowflake()` makes Discord-style snowflake IDs, unique and in order, and `time.snowflake_time(id)` tells when one was made, Discord's included.
- Functions without a name can leave out the types of their parameters when the place says them: `get("/", fn(req, res) { ... })` takes them from `get`'s `handler: fn(req: http.Request, res: Resposta)`. Works for parameters, struct fields, `let x: fn(...)` and `return`.
- Function types can name their parameters, to explain them: `fn(req: http.Request, id: int): str`. The names only show in the editor; the type is the same as `fn(http.Request, int): str`.
- A package can have a picture: `"icon": "icon.png"` in its `jabu.json`, shown in the marketplace. Its templates show on its page too.

## 1.9.0

### Added

- `jabu/crypto`, written in C inside Jabu, so it works the same on Linux, Windows and Mac with nothing to install: `sha256`, `sha512`, `sha1`, `md5`; `hmac_sha256`, `hmac_sha512`, `hmac_sha1`; `base64`, `base64url`, `hex` and their `from_` versions; `random_hex`, `random_int` and `uuid` from the system's secure random numbers; `equal` to compare secrets without leaking time; and `ed25519_verify`, to check Discord interactions.

## 1.8.0

### Added

- Folder imports: `import "./eventos/"` brings every `.jabu` file of the folder, in alphabetical order. `eventos.evento()` calls `evento()` in each file and gives a list of what they returned; alone on a line, `comandos.registrar(bot)` just runs it in each file. A new file in the folder is picked up on the next run, with no change to `main`. The errors say which file is missing the function or gives a different type.

- `jabu lsp`: a language server, so Neovim, Helix, Sublime, Zed and any editor with LSP show Jabu's errors while you type and the type of each name on hover. The guide "Editores" has the setup for each one.
- Hover now also works on functions of other modules (`util.dobro`), in the LSP and in the VS Code extension.

### Changed

- `jabu run` compiles with tcc when there is one (it comes with Jabu on Windows; `sudo apt install tcc` on Linux). It takes about 20 ms instead of 300, so running while you work feels instant. `jabu build` and `JABU_ENV=production` still use gcc with -O2, for the fastest program.

## 1.7.0

### Added

- Functions without a name, written where they are used: `http.get("/", fn(req: http.Request) { return http.text(200, "oi") })`. They see their parameters, the other functions and the modules, but not the variables around them; the error says so when one is used.
- `||` and `&&` work as `or` and `and`.
- A Docker image for every release, `ghcr.io/jabulang/jabu`, for amd64 and arm64: it installs the packages of `jabu.json` and runs the project. Two lines of Dockerfile put a Jabu project on any host with Docker.
- `time.clock()`: a clock that only goes forward, for measuring. `time.since()` uses it when the start came from `clock()`, so a change in the system time doesn't break the count.
- The `bench` folder: the same programs in Jabu, C, Go, Node, Bun and Python, and a script that checks they give the same answer before measuring time and memory.
- Names can have accents: `let preço = 10`, `struct Usuário`. An emoji or a symbol in a name gets a clear error instead of a broken character.
- `jabu info app.jabu` prints what each name is (for editors), and `--stdin` makes `check` and `info` read the file's text from standard input, so an editor can check a file that isn't saved yet. The VS Code extension 0.8 uses both to show errors while you type and types on hover.
- A warning when a `pub struct` or `pub fn` of an imported file uses a struct that isn't `pub`, since whoever imports the file can't write that type.

### Changed

- A struct name written wrong (`Pont`) no longer suggests `int`.
- `jabu run` passes SIGTERM and SIGHUP on to the program, so `docker stop` and a host's stop button end it right away, instead of after a timeout.

## 1.6.0

### Changed

- `jabu run` no longer creates a `build/` folder: it compiles in `~/.jabu/cache`, runs the program and removes it. Ctrl+C stops only the program, so the cleanup still happens.
- `jabu build` leaves only the executable in `build/`, without the `.c` file. `jabu c app.jabu` still shows the generated C.

### Added

- `jabu run`, `jabu build` and `jabu check` without a file (or with `.` or a folder) use the `"main"` of the folder's `jabu.json`, or its `main.jabu`. Arguments still work: `jabu run . a b`.
- `jabu/term`: keys one at a time (arrows, Enter, Ctrl+letter, accents, emoji), with or without a timeout, colors (by name or `#rrggbb`), bold, the cursor and the terminal size. The terminal always goes back to normal when the program ends, even with Ctrl+C. Works on Linux, macOS and Windows.
- Where a struct is expected (a parameter, `let x: Opcoes = ...`, `return`, a struct field), `{ token: "abc" }` is that struct: `novo_cliente({ token: token })`.
- The return type can be left out: `fn dobro(x: int) { return x * 2 }` returns `int`. The first `return` decides it. It still has to be written for `none`, `[]`, `{}` and for a function that only calls itself.
- A function whose first parameter is a struct can be called on it: `app.start()` is the same as `start(app)`, and `bot.run("!", comandos)` finds `jabcord.run`. Calls can be chained: `app.com_porta(8080).start()`.

## 1.5.0

### Added

- Struct fields can have a default value: `ativo: bool = true`. A field with a default can be left out when the struct is created, which makes options and settings easy to pass to a function.
- `jabu/env` reads `.env` files by itself, the first time `env.get` is used. `JABU_ENV` picks the environment (`development` when not set), and `.env.<mode>.local`, `.env.local`, `.env.<mode>` and `.env` are read in that order. A real environment variable always wins over a file.
- `env.mode()` returns the environment, and `env.load(path)` reads one more `.env` file.
- `jabu init` adds `.env` and `.env.*` to the `.gitignore`.
- Errors suggest the right name when one is misspelled: `[str] has no 'lenght'. Did you mean 'length'?`. This works for fields, methods, functions, variables, types and functions of a module.

### Changed

- A missing function of a module reads `'json' has no function 'prase'` instead of showing the internal name (`std.json.prase`).

## 1.4.0

### Added

- macOS support, on Intel and Apple Silicon. The installer (`install.sh`) and `jabu update` now work on a Mac, and `make dist-macos` builds both versions.

### Fixed

- `jabu/http` and `jabu/ws` compile on macOS, which has no `MSG_NOSIGNAL`: a client that disconnects no longer kills the program there.
- `jabu/ws` finds Homebrew's OpenSSL for `wss://` on macOS.

## 1.3.0

### Added

- The standard library can now be imported as `jabu/`: `import jabu/http` is the same as `import std/http`. Both keep working, and the docs now use `jabu/`.

## [1.2.0] - 2026-12-21

### Added

- `std/ws`: WebSocket client, with `ws://` and `wss://`. `ws.receive(socket, ms)` waits at most that long and
  answers `"timeout"`, so a program can do other things (like a heartbeat) while it waits. Pings are
  answered by themselves. On Linux and Termux, `wss://` uses the system OpenSSL; on Windows, WinHTTP.

### Fixed

- On Windows with the bundled TinyCC, programs that used `std/http` or `std/json` failed with
  `undefined symbol 'strtoull'`: msvcrt.dll does not have `strtoll`/`strtoull`, so Jabu now uses
  `_strtoi64`/`_strtoui64` there. Thanks to 0xviny (#1).

## [1.1.0] - 2026-12-21

### Added

- Import only what you need: `import std/http: get, serve, Request` brings those names, used without
  `http.` in front. Each one can get another name with `as`: `import math: dobro as duas_vezes`.
- Linux arm64 (Raspberry Pi, ARM servers and Termux on Android): `make dist-arm64` builds it, and
  `install.sh` picks the right download for the machine.
- Jabu finds `clang` too, the C compiler that Termux installs.

### Changed

- Paths in error messages are tidy: an import of `"../api/rest"` from `src/core` shows `src/api/rest.jabu`
  instead of `src/core/../api/rest.jabu`.
- `http.fetch` keeps its temporary files in `TMPDIR` when it is set (Termux has no `/tmp`).
- The docs were rewritten to teach step by step, and every example is checked by `tools/check_docs.py`.
- The files in `src/runtime` open without errors in VS Code: `src/runtime/editor.h` gives the editor
  what the compiler adds when it builds a program.

## [1.0.0] - 2026-12-21

The first stable version. From here on, code that works on 1.x keeps working on every 1.x.

### Added

- The standard library, inside the compiler (nothing to install):
  - `std/fs`: `read`, `write`, `append`, `remove`, `exists`, `is_folder`, `make_folder` and `list`.
  - `std/time`: `now`, `since`, `sleep` and `format`.
  - `std/env`: `get` and `args`. `jabu run app.jabu a b` now passes `a b` to the program.
  - `std/json`: `parse` with clear errors, `encode`, and functions to build, change and read values.
  - `std/http`: a web server with routes, `:params`, query, headers, JSON, 404 and 405, CORS and
    `OPTIONS`, plus `fetch` and `get_text` to call other servers (HTTPS included).
- Text methods: `split`, `join`, `replace`, `starts_with`, `ends_with`, `index_of`, `slice`, `chars`,
  `repeat` and `to_int`. `slice` and `index_of` count characters, so accents and emoji work.
- Texts can be compared with `<`, `<=`, `>` and `>=` (alphabetical order).
- `import std/http` and `import lib/math` work without quotes too.
- Documentation in `docs/`: the whole language and the standard library, with examples.
  `python3 tools/check_docs.py` checks that every example compiles.

### Changed

- Using a word of the language as a name (`fn f(to: int)`) now says so and suggests another name,
  instead of a list of confusing errors.

## [0.9.0] - 2026-12-21

### Added

- Memory is freed on its own. Every program now has a garbage collector: when a program has allocated
  as much again as was alive after the last collection, it frees what is no longer used, like Go.
  A loop that creates millions of texts, lists and maps stays at a few megabytes.
- Optional values: `int?` is an int or `none`. `value ?? fallback` gives a fallback,
  `if let x = value { ... } else { ... }` uses it only when there is one, and `value == none` checks.
  `map.get(key)` gives an optional instead of stopping the program.
- Errors without exceptions: `fn divide(a: int, b: int): int ! str` can fail with `return error("...")`.
  `divide(1, 0)?` passes the error up, `divide(1, 0) catch 0` gives a fallback, and
  `let x = divide(1, 0) catch e { ... }` runs a block that must leave with `return`, `break` or `continue`.
  `fn save(): ! str` can fail and gives nothing back. An error that is not handled is a compile error.
- `and` and `or`.
- `%`, the rest of a division.

## [0.8.1] - 2026-12-21

### Fixed

- On Windows, importing a package that is not installed said "could not read logger.jabu".
  It now says the package is not installed and how to install it.
- Code written outside a function now says to put it inside `fn main() { ... }`.

## [0.8.0] - 2026-12-21

### Added

- Maps: values found by a key. `{"Ana": 20, "Bia": 25}` is a `{str: int}`; keys are `int` or `str`.
  `m[k]` reads (a missing key stops the program with a clear message), `m[k] = v` adds or changes,
  and there are `.length`, `.has(k)`, `.remove(k)`, `.clear()`, `.keys()` and `.values()`.
  A map keeps the order its keys were added, and finding a key stays fast with many keys.
- `for key, value in map` and `for key in map`.
- `for i, item in list` gives the position of each item.

### Fixed

- The name of a `for` is no longer visible after the loop.

## [0.7.1] - 2026-12-21

### Added

- `jabu version` says when a newer version is out, and how to update. Without internet it only shows the version.

## [0.7.0] - 2026-12-21

### Added

- Functions as values. A function can be stored in a variable, a list or a struct field, passed to another
  function and returned from one. Its type is written `fn(int, str): bool`, or `fn(str)` when it returns nothing.
  Functions from other modules work too: `router.route("/hi", users.list)`.
- Escapes in text: `\n`, `\t`, `\r`, `\\`, `\"`, `\{`, `\}`, `\e` (for terminal colors) and `\u{1F600}`.
  An unknown escape like `\p` is now an error.

### Fixed

- Text written over more than one line works.

## [0.6.0] - 2026-12-21

### Added

- Packages. `jabu install name` downloads a package from [jabulang/packages](https://github.com/jabulang/packages)
  into `jabu_modules/` and saves it in `jabu.json`; `jabu install` alone installs everything in `jabu.json`,
  and `jabu remove name` removes one. Packages bring their own dependencies, and two packages that need
  different versions of the same one give a clear error before anything is changed.
- Downloads are kept in `~/.jabu/cache`, so installing the same version again needs no internet.
- `import name` finds packages in `jabu_modules`, and `import "name/file"` a file inside one.
- `jabu init` creates `jabu.json`, `main.jabu` and `.gitignore`.
- `jabu check file` looks for errors without building, and works for libraries without `main`.
- `jabu build` and `jabu check` say how long they took.

## [0.5.1] - 2026-12-21

### Changed

- Only functions and structs marked with `pub` can be used from other modules. The rest stays private to its file.
  Code written for 0.5.0 needs `pub` in front of what other files use.

### Added

- `import "lib/greetings" as hi` gives a module another name.
- Text inside `{}` in text works: `"{greet("Ana")}"`.

### Fixed

- Two files with the same name in different folders can both be imported.
- A variable with the name of an imported module is now an error, since `user.name()` would mean two things.

## [0.5.0] - 2026-12-21

### Added

- Modules. Every `.jabu` file is a module, and `import` brings in another one:
  `import math` reads `math.jabu` next to the file, and `import "lib/math"` reads `lib/math.jabu`.
  Functions and structs of a module are used with its name in front: `math.double(2)`, `math.Point { x: 1 }`,
  and `math.Point` as a type.
- Modules can import each other, and each module has its own names, so two modules can both have a `hello`.
- Errors inside a module show the module's file.

## [0.4.3] - 2026-12-21

### Added

- `jabu update` updates Jabu to the latest version. It works when Jabu was installed with the installer.

## [0.4.2] - 2026-12-20

### Fixed

- The Windows download of 0.4.1 was built before TinyCC was included, so it asked for `gcc`. The Windows zip now comes with TinyCC and works without installing anything.

## [0.4.1] - 2026-12-20

### Added

- Windows support: `jabu.exe` runs in PowerShell and builds `.exe` programs.
- The Windows download comes with TinyCC, so nothing else needs to be installed.
- Jabu finds a C compiler by itself: `JABU_CC`, then `gcc` or `cc`, then the TinyCC next to `jabu`.
- Overflow checks no longer depend on `gcc`, so any C compiler works.
- Text with accents shows correctly in the Windows terminal.

## [0.4.0] - 2026-12-20

### Added

- `struct` with fields of any type, created with `Name { field: value }`.
- Reading and changing fields with `.`, including nested fields like `a.b.c = 1`.
- `print` and `{}` show structs, like `Point { x: 1, y: 2 }`.
- Lists like `[1, 2, 3]` and list types like `[int]`, including lists of lists and lists inside structs.
- `list[i]` to read and change items, with a clear error when the index is outside the list.
- `.length`, `.add()`, `.remove()`, `.has()` and `.clear()` on lists.
- `for item in list` loops.
- Lists are copied when stored, so changing one list never changes another by surprise.

## [0.3.0] - 2026-12-20

First public version.

### Added

- `jabu run`, `jabu build`, `jabu c`, `jabu ast`, `jabu tokens` and `jabu version` commands.
- Compilation to C, built with the system C compiler.
- Functions with typed parameters and return values, callable in any order.
- `let` (fixed) and `var` (changeable) variables.
- `int`, `bool` and `str` types, checked at compile time.
- `if`, `else if` and `else`.
- `for i in a to b`, `while`, `break` and `continue`.
- Text interpolation with `{}` in any text, joining texts with `+`.
- `.length` (counts letters, not bytes), `.bytes`, `.upper()`, `.lower()`, `.trim()` and `.has()`.
- `print` and `input`.
- Integer overflow and division by zero stop the program with a clear message.
- Error messages with file and line.

### Known limitations

- Texts created while the program runs are only freed when it ends.

[0.9.0]: https://github.com/jabulang/jabu/releases/tag/v0.9.0
[0.8.1]: https://github.com/jabulang/jabu/releases/tag/v0.8.1
[0.8.0]: https://github.com/jabulang/jabu/releases/tag/v0.8.0
[0.7.1]: https://github.com/jabulang/jabu/releases/tag/v0.7.1
[0.7.0]: https://github.com/jabulang/jabu/releases/tag/v0.7.0
[0.6.0]: https://github.com/jabulang/jabu/releases/tag/v0.6.0
[0.5.1]: https://github.com/jabulang/jabu/releases/tag/v0.5.1
[0.5.0]: https://github.com/jabulang/jabu/releases/tag/v0.5.0
[0.4.3]: https://github.com/jabulang/jabu/releases/tag/v0.4.3
[0.4.2]: https://github.com/jabulang/jabu/releases/tag/v0.4.2
[0.4.1]: https://github.com/jabulang/jabu/releases/tag/v0.4.1
[0.4.0]: https://github.com/jabulang/jabu/releases/tag/v0.4.0
[0.3.0]: https://github.com/jabulang/jabu/releases/tag/v0.3.0

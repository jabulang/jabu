<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/banner-escuro.png">
  <img alt="Jabu" src="assets/banner-claro.png" width="100%">
</picture>

[![Release](https://img.shields.io/github/v/release/jabulang/jabu?color=7A3CE0)](https://github.com/jabulang/jabu/releases)
[![License](https://img.shields.io/github/license/jabulang/jabu?color=2BD67B)](LICENSE)
[![Discord](https://img.shields.io/discord/1584264073011527691?color=B48CFF&label=discord)](https://discord.gg/EQHv5rhUmX)

</div>

**Nativa por natureza.** Uma linguagem de programação compilada, simples e rápida.

**Português** · [English](README.en.md)

```
fn main() {
    let name = input("Qual seu nome? ").trim()
    print("Olá, {name}! Seu nome tem {name.length} letras.")

    for i in 1 to 3 {
        print("volta {i}")
    }

    print(double(21))
}

fn double(x: int): int {
    return x * 2
}
```

## Por que Jabu?

- **Rápida:** vira um programa nativo, sem precisar de Node ou Python instalados.
- **Erros antes de rodar:** tipos e nomes são conferidos ao compilar, com a linha do problema.
- **Segura com números:** se uma conta estoura o limite, o programa para em vez de dar um resultado errado.
- **Texto do jeito certo:** `"Antônio".length` é 7 e `"ação".upper()` é `"AÇÃO"`.

## Instalação

A Jabu roda no Windows, no Linux (x86-64 e ARM64) e no Termux, no Android. Mais detalhes em [jabu.vinipires.dev](https://jabu.vinipires.dev).

### Windows

No PowerShell:

```
irm https://jabu.vinipires.dev/install.ps1 | iex
```

Não precisa instalar mais nada: a Jabu já traz um compilador C pequeno (TinyCC). Se você tiver o `gcc` instalado, ela usa ele, e os programas ficam mais rápidos.

#### "Uma política de Controle de Aplicativo bloqueou este arquivo"

Isso é o **Controle Inteligente de Aplicativos** (Smart App Control) do Windows 11. Ele bloqueia todo programa sem assinatura digital, e isso inclui a Jabu e os programas que ela compila no seu PC. O mesmo acontece com C, Rust e Go. Não dá para liberar só um programa, então é preciso desligar:

1. Abra **Segurança do Windows**.
2. Vá em **Controle de aplicativos e do navegador** → **Configurações do Controle Inteligente de Aplicativos**.
3. Escolha **Desativado**.

Depois é só rodar `jabu version` de novo.

### Linux, macOS e Termux

No terminal:

```
curl -fsSL https://jabu.vinipires.dev/install.sh | sh
```

Precisa de um compilador C: no Ubuntu, `sudo apt install build-essential`, no Mac, `xcode-select --install`, e no Termux, `pkg install clang`.

Para atualizar depois, é só rodar `jabu update`.

### Sem o instalador

Baixe o arquivo do seu sistema em [Releases](https://github.com/jabulang/jabu/releases), ou compile o código:

```
git clone https://github.com/jabulang/jabu.git
cd jabu
make
sudo make install
```

## Uso

```
jabu run hello.jabu     # compila e roda, sem deixar arquivo na pasta
jabu run                # roda o projeto (o "main" do jabu.json)
jabu build hello.jabu   # cria o executável em build/hello
jabu check hello.jabu   # procura erros sem compilar
jabu c hello.jabu       # mostra o código C gerado
jabu version            # mostra a versão
jabu update             # atualiza a Jabu
```

## Pacotes

```
jabu init               # cria jabu.json, main.jabu e .gitignore
jabu install discord    # instala um pacote e salva no jabu.json
jabu install            # instala tudo que está no jabu.json
jabu remove discord     # remove um pacote
```

Os pacotes ficam em `jabu_modules/` e são usados com `import discord`.
Veja a lista e como publicar o seu em [jabulang/packages](https://github.com/jabulang/packages).

## O que já existe

| Recurso | Exemplo |
| --- | --- |
| Variáveis | `let nome = "Ana"` (fixa), `var idade = 20` (muda) e `const LIMITE = 10` (no arquivo todo) |
| Tipos | `int`, `bool`, `str`, só alguns valores (`"get" \| "post"`), mais de um tipo (`int \| str`) e `any` |
| Funções | `fn dobro(x: int): int { return x * 2 }`, valor padrão (`timeout: int = 30`) e valor com nome (`get("/", timeout: 5)`) |
| Funções como valor | `let f: fn(int): int = dobro`, `aplicar(dobro, 5)`, listas e structs com funções |
| Condições | `if`, `else if`, `else`, e `if` como valor: `let cor = if escuro { "#fff" } else { "#000" }` |
| Escolha | `match n { 1 => ..., 2, 3 => ..., else => ... }`, também com tipos: `int => ...` |
| Repetição | `for i in 1 to 10`, `while`, `break`, `continue` |
| Structs | `struct User { name: str }` e `User { name: "Ana" }` |
| Listas | `[1, 2, 3]`, `[int]`, `xs[0]`, `.add()`, `.remove()`, `.has()`, `for x in xs`, `for i, x in xs` |
| Mapas | `{"Ana": 20}`, `{str: int}`, `idades["Ana"]`, `.get()`, `.has()`, `.remove()`, `for nome, idade in idades` |
| Opcionais | `int?`, `none`, `valor ?? 0`, `if let x = valor { }` |
| Erros | `fn dividir(a: int, b: int): int ! str`, `return error("...")`, `dividir(1, 0)?`, `catch` |
| Operadores | `+ - * / %`, `== != < <= > >=`, `and`, `or`, `!` |
| Memória | liberada sozinha por um coletor de lixo, como no Go |
| Texto | `"Olá, {nome}!"`, `.split()`, `.replace()`, `.slice()`, `.index_of()`, `.to_int()`, `.join()` e mais |
| Entrada e saída | `print(x)` e `input("pergunta")` |
| Módulos | `import math`, `import lib/math as m`, `import math: dobro`, `pub fn` para exportar e `pub import` pra lib com vários arquivos |
| Formatação | `jabu fmt`, e `jabu fmt --check` pra CI |
| Testes | `test "soma" { check_equal(soma(1, 2), 3) }` e `jabu test` |
| Pacotes | `jabu install nome`, `import nome`, e um `jabu.json` com as dependências |
| Arquivos | `import jabu/fs`, `fs.read("a.txt")?`, `fs.write(...)`, `fs.list("pasta")` |
| JSON | `import jabu/json`, `json.parse(texto)?`, `json.encode(valor)` |
| Web | `import jabu/http`, servidor com rotas e `http.fetch` para chamar APIs |
| WebSocket | `import jabu/ws`, `ws.connect("wss://...")`, `ws.send`, `ws.receive` |
| TCP e UDP | `import jabu/net`, `net.connect(host, porta, tls: true)`, `net.listen`, `net.udp`, com `jabu/bytes` |
| Tempo e ambiente | `jabu/time` (`now`, `sleep`, `format`) e `jabu/env` (`get`, `args`) |

## Uma API em Jabu

```
import jabu/http

fn ola(req: http.Request): http.Response {
    let nome = req.params["nome"]
    return http.json(200, "\{\"oi\": \"{nome}\"\}")
}

fn main() {
    http.serve(8080, [http.get("/ola/:nome", ola)]) catch e {
        print(e)
    }
}
```

## Documentação

Tudo sobre a linguagem e a biblioteca padrão, com exemplos, está em [docs](docs/README.md).
Veja também os programas em [examples](examples).

## Desenvolvimento

```
make debug   # compila com checagens de memória
make test    # roda os testes
python3 tools/check_docs.py   # confere os exemplos da documentação
```

## Comunidade

Entre no [Discord](https://discord.gg/EQHv5rhUmX) para tirar dúvidas e acompanhar o desenvolvimento.

## Licença

[MIT](LICENSE)

# Módulos e pacotes

## Dividindo em arquivos

Quando o programa cresce, você separa em arquivos. Cada arquivo `.jabu` é um módulo.

`matematica.jabu`:

```
pub fn dobro(x: int): int {
    return x * 2
}

pub struct Ponto {
    x: int
    y: int
}

fn segredo(): int {
    return 42
}
```

`main.jabu`, na mesma pasta:

```
import matematica

fn main() {
    print(matematica.dobro(4))
    let p = matematica.Ponto { x: 1, y: 2 }
    print(p)
}
```

Só o que tem `pub` pode ser usado de outro arquivo. O `segredo` ali fica só pro `matematica.jabu`.

Se uma struct ou função `pub` usa uma struct sem `pub` (num campo, num parâmetro ou no retorno), a Jabu avisa: quem importa o arquivo receberia um valor de um tipo que não consegue nem escrever. A solução é colocar `pub` na outra struct também.

O caminho é relativo ao arquivo que está importando, sem o `.jabu`:

```
import utils/texto
import "../compartilhado/config"
```

## Escolhendo o nome

Se o nome do módulo for grande, ou se dois módulos tiverem o mesmo nome, use `as`:

```
import utils/texto as t

fn main() {
    print(t.gritar("oi"))
}
```

## Pegando só algumas coisas

Com `:` depois do nome você escolhe o que quer, e usa direto, sem o nome do módulo na frente:

```
import matematica: dobro, Ponto

fn main() {
    print(dobro(4))
    let p = Ponto { x: 1, y: 2 }
}
```

Também dá pra dar outro nome pra cada coisa:

```
import matematica: dobro as duas_vezes
```

Nesse caso só o que você escolheu fica disponível. Se depois quiser `matematica.outra_coisa`, adiciona `outra_coisa` na lista ou faz o import normal também.

## Uma lib com vários arquivos: `pub import`

Uma lib grande fica dividida em arquivos, mas quem usa quer escrever só `import jabcord`. Pra isso o arquivo principal da lib marca os arquivos dela com `pub import`, igual o `export ... from` do JavaScript:

```
// jabcord.jabu, o arquivo principal da lib
pub import "./client.jabu"
pub import "./types/"
import "./internal/segredo.jabu"

pub fn versao(): str {
    return "0.1.0"
}
```

Quem usa a lib chega em tudo que tem `pub` nesses arquivos pelo nome da lib:

```
import jabcord

fn main() {
    let app = jabcord.new_client("token")      // está em client.jabu
    let config = jabcord.Config {}             // está em types/config.jabu
    print(jabcord.versao())
}
```

Também funciona com `import jabcord: Config, new_client`. O que não tem `pub` continua privado, e um arquivo importado sem `pub` (o `internal/segredo.jabu` ali) fica só pra lib usar. Um arquivo com `pub import` pode ter os seus próprios, e a Jabu segue até o fim. Se dois arquivos tiverem o mesmo nome, vale o do arquivo principal e depois o primeiro `pub import` da lista.

## Importando uma pasta inteira

Num bot com muitos eventos ou comandos, dá pra deixar um arquivo pra cada um numa pasta e importar a pasta toda, com `/` no fim:

```
import "./eventos/"
```

Assim a Jabu pega todos os `.jabu` da pasta e das subpastas, em ordem alfabética do caminho. Pra adicionar um evento, é só criar um arquivo novo nela: o `main` não muda.

As subpastas servem pra organizar. Com `commands/moderacao/ban.jabu`, `commands/diversao/dado.jabu` e `commands/ping.jabu`, o `import "@/commands/"` pega os três. Pastas que começam com `.`, a `jabu_modules` e a `build` ficam de fora, e a Jabu desce até 8 níveis.

Cada arquivo tem uma função `pub` com o mesmo nome. `eventos/ready.jabu`:

```
import "../tipos.jabu"

pub fn evento() {
    return tipos.Evento {
        nome: "ready",
        rodar: fn(bot: tipos.Bot) { print("{bot.nome} ligou!") }
    }
}
```

No `main.jabu`, `eventos.evento()` chama o `evento()` de cada arquivo e te dá uma lista com o que eles devolveram:

```
import "./eventos/"
import "./tipos.jabu"

fn main() {
    let bot = tipos.Bot { nome: "Jabuzinho" }
    for e in eventos.evento() {
        bot.on(e.nome, e.rodar)
    }
}
```

Se a função não devolve nada, chama ela sozinha numa linha, e ela roda em cada arquivo:

```
comandos.registrar(bot)
```

Se faltar a função em algum arquivo, ou se um arquivo devolver um tipo diferente dos outros, o erro diz qual arquivo é.

A pasta é lida quando a Jabu compila, e não com o programa rodando, porque a Jabu é compilada. Como o `jabu run` compila toda vez, pra você dá no mesmo: criou o arquivo, rodou, ele já entrou.

## Pastas do projeto: `@/`

Um caminho que começa com `@/` parte da pasta do projeto, a que tem o `jabu.json`, e não do arquivo que importa. Isso deixa um pacote instalado em `jabu_modules` ler as pastas de quem instalou:

```
import "@/commands/"
```

Assim dá pra fazer uma lib de bot que acha os comandos sozinha. Quem usa só cria `commands/ping.jabu` com um `pub fn command()`, e a lib, no `start`, percorre `commands.command()`. Ninguém precisa escrever handler nem registrar comando por comando.

Os arquivos da pasta podem importar a própria lib pra usar os tipos dela. Se a pasta não existir no projeto, o erro diz qual pasta criar.

## Pastas escolhidas pelo projeto: arquivo de config

Quando é quem usa a lib que escolhe as pastas, a lib define um arquivo de config com nome fixo, como o `seyfert.config` do JavaScript. O projeto escreve as pastas nele, e o import da lib usa esses valores entre `{ }`.

O projeto cria `jabcord.config.jabu` na pasta dele:

```
import jabcord

pub const config = jabcord.Config {
    locations: { base: "src", commands: "commands", events: "events" }
}
```

E a lib importa o config e as pastas que ele diz:

```
import "@/jabcord.config.jabu" as settings
import "@/{config.locations.base}/{config.locations.commands}/"
import "@/{config.locations.base}/{config.locations.events}/"

pub fn start() {
    for c in commands.command() {
        print("comando {c.name}")
    }
}
```

O `{config.locations.base}` é o `pub const config` de um arquivo importado antes, seguido campo por campo. Cada pasta é chamada pelo último nome: `commands` e `events` acima. Use `as` pra dar outro nome.

A Jabu lê o config quando compila, então o valor tem que ser um texto fixo, como `"src"`, sem chamar função nem montar o texto com `{ }`. Também não pode sair da pasta do projeto: nada de `..` ou de começar com `/`. Um campo que ficou no valor padrão da struct não conta: escreva ele no config. Se faltar alguma coisa, o erro diz qual campo é.

## A biblioteca padrão

Os módulos que começam com `jabu/` já vêm na Jabu, sem instalar nada:

```jabu
import jabu/time
import jabu/fs: exists

fn main() {
    let inicio = time.now()
    print(exists("main.jabu"))
    print("levou {time.since(inicio)} ms")
}
```

`std/` também funciona (`import std/http` é o mesmo que `import jabu/http`), pra quem está acostumado com outras linguagens.

São eles: [fs](std/fs.md), [time](std/time.md), [env](std/env.md), [json](std/json.md), [http](std/http.md), [ws](std/ws.md), [term](std/term.md) e [crypto](std/crypto.md).

## Pacotes da comunidade

Pacotes são módulos que outras pessoas publicaram. A lista fica em [jabulang/packages](https://github.com/jabulang/packages).

```
jabu init              # começa um projeto
jabu install logger    # instala o pacote
```

E usa igual a um arquivo seu:

```
import logger

fn main() {
    logger.info("servidor ligado")
}
```

A Jabu guarda os pacotes na pasta `jabu_modules` e anota no `jabu.json` quais o projeto usa. Quem baixar seu projeto roda `jabu install` e recebe todos.

Quer publicar o seu? Veja [Criando um pacote](guias/pacotes.md).

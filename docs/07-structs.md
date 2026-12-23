# Structs

Uma struct junta vários valores num tipo seu. O nome começa com letra maiúscula.

```jabu
struct Ponto {
    x: int
    y: int
}

struct Usuario {
    nome: str
    idade: int
    casa: Ponto
}

fn main() {
    var ana = Usuario { nome: "Ana", idade: 20, casa: Ponto { x: 1, y: 2 } }
    print(ana.nome)

    ana.idade = ana.idade + 1
    ana.casa.x = 10
    print(ana)
}
```

Quando você cria uma struct, preenche todos os campos. Pra mudar um campo depois, a variável precisa ser `var`.

O `print` mostra a struct inteira, o que ajuda muito quando você quer ver o que tem dentro.

## Valor padrão

Um campo pode ter um valor padrão, com `=`. Aí ele pode ficar de fora quando você cria a struct:

```jabu
struct Opcoes {
    token: str
    intents: [str] = ["Guilds"]
    ativo: bool = true
    tentativas: int = 3
}

fn conectar(opcoes: Opcoes) {
    print("conectando com {opcoes.intents.length} intents, {opcoes.tentativas} tentativas")
}

fn main() {
    conectar(Opcoes { token: "abc" })
    conectar(Opcoes { token: "abc", intents: ["GuildMessages", "MessageContent"], tentativas: 5 })
}
```

Quando a Jabu já sabe que ali vai uma `Opcoes`, como no parâmetro de uma função, dá pra deixar o nome de fora:

```jabu
struct Opcoes {
    token: str
    intents: [str] = ["Guilds"]
    ativo: bool = true
}

fn conectar(opcoes: Opcoes) {
    print("{opcoes.token}: {opcoes.intents.join(", ")}")
}

fn main() {
    conectar({ token: "abc" })
    conectar({
        token: "abc",
        intents: ["GuildMessages", "MessageContent"],
    })
}
```

Isso vale em parâmetro, em `let x: Opcoes = { ... }`, no `return` e em campo de outra struct. Continua tudo checado: campo com nome errado ou tipo errado dá erro. Fora desses lugares, `{ ... }` é um mapa, como sempre foi.

É o jeito de fazer uma função que recebe configurações: cada campo tem o seu tipo, então dá pra juntar texto, lista e `bool` na mesma struct, e quem usa só passa o que quer mudar. Se errar o nome de um campo, a Jabu avisa e já sugere o certo.

O valor padrão é calculado de novo toda vez que a struct é criada, então uma lista padrão nunca é dividida entre duas structs.

## Comparando

Duas structs são iguais quando todos os campos são iguais:

```jabu
struct Ponto {
    x: int
    y: int
}

fn main() {
    print(Ponto { x: 1, y: 2 } == Ponto { x: 1, y: 2 })
    print(Ponto { x: 1, y: 2 } != Ponto { x: 3, y: 2 })
}
```

## Funções que recebem e devolvem structs

```jabu
struct Ponto {
    x: int
    y: int
}

fn mover(p: Ponto, quanto: int): Ponto {
    return Ponto { x: p.x + quanto, y: p.y + quanto }
}

fn main() {
    let inicio = Ponto { x: 0, y: 0 }
    print(mover(inicio, 5))
}
```

## Chamando como método

Se o primeiro parâmetro de uma função é uma struct, dá pra chamar a função com um ponto, a partir da struct:

```jabu
struct App {
    nome: str
    porta: int = 3000
}

fn start(app: App) {
    print("{app.nome} rodando na porta {app.porta}")
}

fn com_porta(app: App, porta: int): App {
    return App { nome: app.nome, porta: porta }
}

fn main() {
    let app = App { nome: "meu bot" }
    app.start()                       // é o mesmo que start(app)
    app.com_porta(8080).start()       // dá pra encadear
}
```

Não precisa escrever nada de diferente na função: `app.start()` e `start(app)` são a mesma coisa, escritas de dois jeitos. Funciona também com struct de outro módulo, se a função for `pub`. Com o JabCord, por exemplo, dá pra escrever `bot.run("!", comandos)`.

A struct chega na função como uma cópia. Se a função precisa mudar alguma coisa, ela devolve a struct nova, como o `com_porta` acima.

## Campo que pode faltar

Se um campo nem sempre tem valor, coloca `?` no tipo e usa `none` quando não tiver:

```jabu
struct Usuario {
    nome: str
    apelido: str?
}

fn main() {
    let ana = Usuario { nome: "Ana", apelido: "Aninha" }
    let bia = Usuario { nome: "Bia", apelido: none }
    print(ana.apelido ?? ana.nome)
    print(bia.apelido ?? bia.nome)
}
```

Mais sobre isso em [Opcionais e erros](08-opcionais-e-erros.md).

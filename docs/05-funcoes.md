# Funções

Uma função é um pedaço de código com nome, que você chama quando precisa.

```jabu
fn dobro(x: int): int {
    return x * 2
}

fn saudar(nome: str) {
    print("Olá, {nome}!")
}

fn main() {
    print(dobro(21))
    saudar("Ana")
}
```

- Cada parâmetro tem um tipo: `x: int`.
- O que a função devolve pode vir depois dos parênteses, `: int`, mas não precisa: a Jabu descobre pelo `return`. Se não devolve nada, não escreve.
- A ordem no arquivo não importa. Pode chamar uma função que está mais pra baixo.

## Sem escrever o tipo de retorno

```jabu
fn dobro(x: int) {
    return x * 2
}

fn nomes() {
    return ["Ana", "Bia"]
}

fn main() {
    print(dobro(21) + 1)
    print(nomes().join(", "))
}
```

O primeiro `return` decide o tipo, e os outros têm que combinar com ele. Tem dois casos em que a Jabu não tem como adivinhar e pede pra você escrever:

- quando o `return` é `none`, `[]` ou `{}`, porque não dá pra saber o que vai dentro: escreva `: str?`, `: [str]` ou `: {str: int}`;
- quando a função só chama ela mesma, sem nenhum `return` com valor antes.

Nos parâmetros o tipo continua obrigatório: é ele que deixa o editor e os erros te ajudarem.

## Uma função que chama ela mesma

```jabu
fn fatorial(n: int) {
    if n <= 1 {
        return 1
    }
    return n * fatorial(n - 1)
}

fn main() {
    print(fatorial(10))
}
```

## Passando uma função pra outra

Uma função também é um valor. Dá pra guardar numa variável ou passar como parâmetro. O tipo dela é escrito assim: `fn(int): int`.

```jabu
fn dobro(x: int): int {
    return x * 2
}

fn triplo(x: int): int {
    return x * 3
}

fn aplicar(f: fn(int): int, valor: int): int {
    return f(valor)
}

fn main() {
    print(aplicar(dobro, 5))    // 10
    print(aplicar(triplo, 5))   // 15

    let contas: [fn(int): int] = [dobro, triplo]
    for conta in contas {
        print(conta(7))
    }
}
```

É assim que funcionam as rotas de uma API: cada rota guarda a função que vai responder.

No tipo, dá pra dar nome aos parâmetros, pra deixar claro o que cada um é: `fn(req: http.Request, id: int): str`. O nome só explica (o editor mostra ele), e o tipo é o mesmo de `fn(http.Request, int): str`.

## Função sem nome

Quando a função só é usada num lugar, dá pra escrever ela ali mesmo, sem nome, com `fn(...) { }`:

```jabu
fn aplicar(f: fn(int): int, valor: int): int {
    return f(valor)
}

fn main() {
    print(aplicar(fn(x: int) { return x * 2 }, 5))   // 10

    let gritar = fn(texto: str) {
        return texto.upper() + "!"
    }
    print(gritar("oi"))                               // OI!
}
```

Quando o lugar já diz o tipo, nem precisa escrever os tipos dos parâmetros: a Jabu pega de onde a função vai. Quem cria a função que recebe outra escreve os tipos uma vez, e quem usa só escreve os nomes:

```jabu
import jabu/http

struct Resposta {
    status: int
    corpo: str
}

fn get(caminho: str, handler: fn(req: http.Request, res: Resposta): Resposta) {
    print("rota {caminho}")
}

fn main() {
    get("/oi", fn(req, res) {
        return Resposta { status: 200, corpo: "oi de {req.path}" }
    })
}
```

Funciona quando a função vai pra um parâmetro, um campo de struct, um `let x: fn(...)` ou um `return`. Se não tiver de onde tirar o tipo, a Jabu pede pra escrever.

É o jeito mais curto de passar o que fazer pra uma rota, um comando de bot ou um campo de struct:

```jabu
import jabu/http

fn main() {
    let rotas = [
        http.get("/", fn(req: http.Request) {
            return http.text(200, "olá!")
        }),
    ]
    print(rotas.length)
}
```

### Usando as variáveis de fora

A função sem nome enxerga as variáveis do código em volta:

```jabu
fn contador(inicio: int): fn(int): int {
    return fn(passo: int): int { return inicio + passo }
}

fn main() {
    let saudacao = "Olá"
    let cumprimentar = fn(nome: str) { print("{saudacao}, {nome}!") }
    cumprimentar("Ana")

    let mais = contador(100)
    print(mais(1))
}
```

Ela guarda uma cópia de cada variável no momento em que é criada. Se a variável mudar depois, a função continua com o valor de antes, e dentro dela essas variáveis não mudam: pra mudar algo, devolva o valor novo com `return`.

## Dizendo o nome do valor

Na chamada, dá pra dizer pra qual parâmetro vai cada valor. Ajuda a ler quando a função recebe vários números ou bools, e deixa trocar a ordem.

```jabu
fn test(description: str, handler: fn(), value: int) {
    handler()
    print("{description}: {value}")
}

fn main() {
    test("soma", fn() {}, value: 7)
    test(value: 1, description: "fora de ordem", handler: fn() {})
}
```

Os valores sem nome vêm primeiro, na ordem dos parâmetros. Depois deles, os com nome, em qualquer ordem. Se errar um nome, esquecer um valor ou passar o mesmo duas vezes, a Jabu avisa antes de rodar.

## Valor padrão

Um parâmetro pode ter um valor que entra quando a chamada não passa nada:

```jabu
fn get(path: str, timeout: int = 30, metodo: "get" | "post" = "get") {
    print("{metodo} {path} em até {timeout}s")
}

fn main() {
    get("/")
    get("/lento", 60)
    get("/salvar", metodo: "post")
}
```

O padrão é um valor fixo, como `30`, `"get"`, `true` ou `[]`. Junto com os nomes, dá pra mudar só o que importa e deixar o resto como está.

## Só alguns valores: `"get" | "post"`

Quando um parâmetro só pode ser um de poucos valores, escreva os valores no lugar do tipo:

```jabu
fn request(path: str, type: "get" | "post") {
    print("{type} {path}")
}

fn nivel(n: 1 | 2 | 3) {
    print(n * 10)
}

fn main() {
    request("/", "get")
    nivel(2)
}
```

Dentro da função, `type` é um `str` normal e `n` é um `int` normal. A diferença é na chamada: `request("/", "put")` não compila, e o erro diz quais valores servem. Funciona em parâmetros, em campos de struct, no `let` e no `return`.

## Mais de um tipo: `int | str`

Um parâmetro também pode aceitar tipos diferentes. Pra usar o valor, pergunte o que ele é com `is`. Dentro do `if`, ele já é daquele tipo:

```jabu
fn tamanho(value: int | str | bool): int {
    if value is int {
        return value
    } else if value is str {
        return value.length
    }
    return 0
}

fn main() {
    print(tamanho(7))
    print(tamanho("jabuticaba"))
    print(tamanho(true))
    let coisas: [int | str] = [1, "dois", 3]
    print(coisas)
}
```

Com dois tipos, o `else` já sabe que é o outro. Sem o `is`, a Jabu não deixa fazer conta nem chamar método, porque não dá pra saber o que tem ali.

Se o valor pode ser qualquer coisa, use `any`. Funciona do mesmo jeito, com `is`:

```jabu
struct Ponto {
    x: int
    y: int
}

fn mostra(value: any) {
    if value is Ponto {
        print("ponto em {value.x}, {value.y}")
    } else {
        print("outra coisa: {value}")
    }
}

fn main() {
    mostra(Ponto { x: 1, y: 2 })
    mostra([1, 2, 3])
}
```

Prefira `int | str` quando souber os tipos: aí a Jabu confere cada chamada e avisa quando um `is` nunca vai dar certo.

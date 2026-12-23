# Valores e variáveis

## `let` e `var`

```jabu
fn main() {
    let nome = "Ana"
    var pontos = 10
    pontos = pontos + 5
    print("{nome} tem {pontos} pontos")
}
```

Use `let` pra um valor que não muda e `var` pra um que vai mudar. Se você tentar mudar um `let`, a Jabu avisa antes de rodar.

Os nomes podem ter acento: `let preço = 10`, `var ação = "salvar"`, `struct Usuário`. Só não podem ter espaço, emoji ou símbolo, e não podem começar com número.

Você não precisa dizer o tipo, a Jabu descobre sozinha. Mas pode, se quiser deixar claro:

```jabu
fn main() {
    let idade: int = 30
    var nomes: [str] = []
    nomes.add("Bia")
    print(idade)
    print(nomes)
}
```

### `const`: valores do arquivo todo

Um valor que nunca muda e que várias funções usam pode ficar fora delas, com `const`:

```jabu
const LIMITE = 140
const BRANCO = "#ffffff"

fn texto_para(brilho: int): str {
    if brilho > LIMITE {
        return "#000000"
    }
    return BRANCO
}

fn main() {
    print(texto_para(200))
    print(texto_para(80))
}
```

Com `pub const`, outros arquivos usam também, como `cores.LIMITE`. Um `const` não muda: pra guardar algo que muda, use `var` dentro da função.

## Os tipos básicos

| Tipo | O que guarda | Exemplo |
|---|---|---|
| `int` | número inteiro | `42`, `-7` |
| `bool` | verdadeiro ou falso | `true`, `false` |
| `str` | texto | `"olá"` |

Com eles você monta os outros: lista `[int]`, mapa `{str: int}`, e as suas structs. Também dá pra aceitar só alguns valores, como `"get" | "post"`, ou mais de um tipo, como `int | str` (veja em [Funções](05-funcoes.md)).

## Contas e comparações

```jabu
fn main() {
    print(7 + 3)     // 10
    print(7 - 3)     // 4
    print(7 * 3)     // 21
    print(7 / 2)     // 3, a divisão de inteiros corta o resto
    print(7 % 2)     // 1, o resto
    print(10 > 3)    // true
    print("ana" < "bia")   // true, ordem alfabética
    print("a" + "b")       // ab
}
```

Pra comparar: `==`, `!=`, `<`, `<=`, `>` e `>=`. Pra juntar condições: `and`, `or` e `!` (não). Quem vem de JavaScript ou C também pode escrever `&&` e `||`, que é a mesma coisa.

```jabu
fn main() {
    let idade = 20
    let tem_ingresso = true
    if idade >= 18 and tem_ingresso {
        print("pode entrar")
    }
    if !tem_ingresso {
        print("compra o ingresso")
    }
}
```

## Quando a conta dá errado

Se um número passar do limite do `int`, ou se você dividir por zero, o programa para e diz o que aconteceu. Ele não continua com um número errado escondido.

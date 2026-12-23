# Decisões e repetições

## `if`

```jabu
fn main() {
    let nota = 7
    if nota >= 9 {
        print("ótimo")
    } else if nota >= 6 {
        print("passou")
    } else {
        print("recuperação")
    }
}
```

Não precisa de parênteses na condição, mas as chaves são obrigatórias.

### `if` como valor

Quando cada lado só escolhe um valor, o `if` pode ir direto no `let`, no `return` ou dentro do texto:

```jabu
fn main() {
    let nota = 7
    let situacao = if nota >= 6 { "passou" } else { "recuperação" }
    print(situacao)
    print("fundo {if nota >= 9 { "verde" } else { "cinza" }}")
}
```

Cada lado tem um valor só, e o `else` é obrigatório. Os dois lados precisam dar o mesmo tipo.

## `match`: um caminho pra cada valor

Quando o `if` vira uma fila de `else if` comparando o mesmo valor, o `match` deixa mais limpo:

```jabu
fn nota(n: int) {
    match n {
        10 => print("perfeito")
        7, 8, 9 => print("bom")
        else => print("estude mais")
    }
}

fn main() {
    nota(10)
    nota(8)
    nota(3)
}
```

Cada linha tem um ou mais valores separados por vírgula, `=>` e o que fazer. Pra mais de uma linha de código, use `{ }`. O `else` pega o resto e vem por último.

Com valores fixos, como `"get" | "post"`, a Jabu confere se cada valor tem a sua linha. Se faltar um, ela avisa antes de rodar:

```jabu
fn request(metodo: "get" | "post" | "put") {
    match metodo {
        "get" => print("lendo")
        "post", "put" => print("gravando")
    }
}

fn main() {
    request("put")
}
```

Com mais de um tipo, como `int | str`, cada linha leva um tipo, e dentro dela o valor já é daquele tipo:

```jabu
fn descreve(valor: int | str) {
    match valor {
        int => print("número, o dobro é {valor * 2}")
        str => print("texto com {valor.length} letras")
    }
}

fn main() {
    descreve(21)
    descreve("jabuticaba")
}
```

O `match` funciona com `int`, `str`, `bool`, valores fixos, tipos com `|` e `any`. Com `int`, `str` ou `any`, o `else` é obrigatório.

## `while`: repete enquanto for verdade

```jabu
fn main() {
    var n = 3
    while n > 0 {
        print(n)
        n = n - 1
    }
    print("já!")
}
```

## `for` com números

`1 to 5` vai do 1 até o 5, contando o 5:

```jabu
fn main() {
    var soma = 0
    for i in 1 to 100 {
        soma = soma + i
    }
    print(soma)   // 5050
}
```

## `for` em listas e mapas

```jabu
fn main() {
    let frutas = ["maçã", "banana", "jabuticaba"]
    for fruta in frutas {
        print(fruta)
    }

    // com a posição junto
    for i, fruta in frutas {
        print("{i}: {fruta}")
    }

    let estoque = {"café": 10, "pão": 3}
    for nome, quantidade in estoque {
        print("{nome}: {quantidade}")
    }
}
```

## Pulando e parando

`continue` pula pra próxima volta, e `break` sai do laço:

```jabu
fn main() {
    for i in 1 to 10 {
        if i % 2 == 0 {
            continue
        }
        if i > 7 {
            break
        }
        print(i)   // 1, 3, 5, 7
    }
}
```

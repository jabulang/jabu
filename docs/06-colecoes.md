# Listas e mapas

## Listas

Uma lista guarda vários valores do mesmo tipo, em ordem.

```jabu
fn main() {
    var nomes = ["Ana", "Bia"]
    nomes.add("Caio")
    print(nomes)            // ["Ana", "Bia", "Caio"]
    print(nomes.length)     // 3
    print(nomes[0])         // Ana, a contagem começa do 0

    nomes[1] = "Beatriz"
    print(nomes.has("Caio"))   // true

    let primeiro = nomes.remove(0)
    print(primeiro)         // Ana
    print(nomes)            // ["Beatriz", "Caio"]
}
```

| | |
|---|---|
| `.length` | quantos itens tem |
| `.add(x)` | coloca no fim |
| `.remove(i)` | tira o item da posição `i` e te devolve ele |
| `.has(x)` | `true` se o item está na lista |
| `.clear()` | esvazia |
| `.join(sep)` | junta uma lista de textos |
| `.repeat(n)` | uma lista nova com os itens repetidos `n` vezes: `[0].repeat(3)` dá `[0, 0, 0]` |

Uma lista vazia precisa do tipo, senão a Jabu não sabe o que vai dentro:

```jabu
fn main() {
    var numeros: [int] = []
    numeros.add(10)
    print(numeros)
}
```

Se você pedir uma posição que não existe, tipo `nomes[10]` numa lista de 3, o programa para e mostra a posição e o tamanho da lista.

## Mapas

Um mapa guarda valores por nome, que a gente chama de chave.

```jabu
fn main() {
    var idades = {"Ana": 20, "Bia": 25}
    idades["Caio"] = 30
    idades["Ana"] = 21

    print(idades["Bia"])     // 25
    print(idades.length)     // 3
    print(idades.has("Caio"))   // true
    print(idades.keys())     // ["Ana", "Bia", "Caio"]

    idades.remove("Bia")
    print(idades)
}
```

`idades["Zé"]` para o programa, porque o Zé não está no mapa. Quando você não tem certeza se a chave existe, usa o `get` e diz o que usar se não achar:

```jabu
fn main() {
    let idades = {"Ana": 20}
    print(idades.get("Zé") ?? 0)   // 0
}
```

| | |
|---|---|
| `m[k]` | o valor da chave |
| `m.get(k) ?? padrão` | o valor, ou o padrão se não existir |
| `m[k] = v` | cria ou troca |
| `.has(k)` | a chave existe? |
| `.remove(k)` | tira a chave |
| `.keys()` / `.values()` | listas com as chaves e os valores |
| `.length` | quantas chaves |
| `.clear()` | esvazia |

As chaves podem ser `str` ou `int`. O mapa lembra a ordem em que você colocou as coisas.

## Comparando

`==` compara item por item. Dois mapas são iguais quando têm as mesmas chaves e valores, em qualquer ordem:

```jabu
fn main() {
    print([1, 2] == [1, 2])
    print({"a": 1, "b": 2} == {"b": 2, "a": 1})
    let vazia: [int] = []
    print(vazia == [])
}
```

## Cópias

Listas e mapas são copiados quando você passa pra outra variável ou pra uma função:

```jabu
fn main() {
    var a = [1, 2]
    let b = a
    a.add(3)
    print(a)   // [1, 2, 3]
    print(b)   // [1, 2], o b não mudou
}
```

Assim uma função nunca mexe na sua lista sem você ver.

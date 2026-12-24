# jabu/bytes: bytes

```
import jabu/bytes
```

Texto na Jabu não guarda o byte zero, e uma lista `[int]` gasta 8 bytes de memória pra cada byte. Pra protocolos de rede, arquivos binários e qualquer coisa que não seja texto, use `bytes`: cada byte ocupa um byte, e o zero funciona normal.

## Montando

```
import jabu/bytes

fn main() {
    let b = bytes.new()
    b.add(1)                 // um byte, de 0 a 255
    b.add_u32(1234)          // um número em 4 bytes
    b.add_text("oi")
    b.add_cstring("pires")   // o texto e um byte zero no fim
    print(b.hex())           // 01000004d26f697069726573 00
    print(b.length())        // 13
}
```

As funções `add` devolvem os próprios bytes, então dá pra encadear: `bytes.new().add(1).add_u16(80)`.

Os números vão em big endian, a ordem que os protocolos de rede usam (PostgreSQL, Redis, DNS). Pra little endian, que é a ordem de arquivos feitos em PC e de alguns protocolos (MySQL, MongoDB), use `add_u16_le`, `add_u32_le` e `add_u64_le`.

## Lendo

```
import jabu/bytes

fn ler(b: bytes.Bytes): ! str {
    let tipo = b.at(0)?
    let tamanho = b.u32(1)?
    let nome = b.cstring(5)?
    print("{tipo} {tamanho} {nome}")
}
```

Ler fora do fim dá erro, então as funções de leitura devolvem `int ! str` e o `?` passa o erro pra frente.

| Função | O que lê |
|---|---|
| `b.at(posição)` | um byte, de 0 a 255 |
| `b.u16(p)`, `b.u32(p)` | número sem sinal, big endian |
| `b.i16(p)`, `b.i32(p)`, `b.i64(p)` | número com sinal, big endian |
| `b.u16_le(p)`, `b.u32_le(p)`, `b.i32_le(p)`, `b.i64_le(p)` | o mesmo, little endian |
| `b.text(de, quantos)` | os bytes como texto (sem `quantos`, até o fim) |
| `b.cstring(de)` | um texto que termina num byte zero |

## Mexendo

| Função | O que faz |
|---|---|
| `b.slice(de, quantos)` | bytes novos com um pedaço |
| `b.copy()` | bytes novos com o mesmo conteúdo |
| `b.find(outros)`, `b.find_text("\r\n")` | onde começa, ou -1 |
| `b.drop(n)` | tira os primeiros n bytes e guarda o resto (bom pra buffer) |
| `b.set(posição, valor)` | troca um byte |
| `b.clear()` | esvazia |
| `b.equal(outros)` | se o conteúdo é igual |
| `b.xor(outros)` | byte a byte, o "ou exclusivo" dos dois |
| `b.list()` | como `[int]` |
| `b.hex()`, `b.base64()` | como texto |
| `bytes.from_text(t)`, `bytes.from_list(l)`, `bytes.from_base64(t)` | bytes a partir de outra coisa |

Uma variável com bytes aponta pros bytes, então duas variáveis podem mostrar os mesmos bytes: o que você adiciona por uma aparece na outra. Quando precisar de bytes separados, use `copy()`. Pelo mesmo motivo, compare o conteúdo com `equal`: o `==` diz se é o mesmo bloco.

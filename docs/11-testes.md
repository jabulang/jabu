# Testes

A Jabu já vem com testes: não precisa instalar nada.

## O primeiro teste

Os testes ficam em arquivos que terminam em `_test.jabu`. Cada `test` tem um nome e o código que confere alguma coisa. `math_test.jabu`:

```
import "./math"

test "soma dois números" {
    check(math.soma(1, 2) == 3)
    check_equal(math.soma(2, 2), 4)
}

test "dobra cada item" {
    check_equal(math.dobro([1, 2]), [2, 4])
}
```

E roda com:

```
jabu test
```

A Jabu procura todos os `_test.jabu` do projeto, inclusive nas pastas, e roda cada teste:

```
math_test.jabu
  ok    soma dois números
  ok    dobra cada item
2 passed, 0 failed

all tests passed in 1 file (120 ms)
```

Pra rodar um arquivo só: `jabu test math_test.jabu`.

## `check` e `check_equal`

- `check(condição)` falha quando a condição é `false`, e mostra o código que falhou.
- `check_equal(o_que_veio, o_esperado)` compara os dois valores. Funciona com números, textos, bools, listas, mapas, structs e opcionais.

Quando um teste falha, a Jabu diz o arquivo, a linha e o que veio:

```
  FAIL  soma dois números
        math_test.jabu:5: expected 4, got 5
```

O teste continua depois de uma falha, pra mostrar tudo o que deu errado de uma vez, e os outros testes rodam normalmente. Se algum falhar, o `jabu test` termina com código 1, o que serve pra parar um deploy ou um GitHub Actions.

## Onde escrever

Um `test` pode ficar em qualquer arquivo, até no mesmo do `main`. O `jabu run` ignora os testes, e o `jabu test` ignora o `main`. `check` e `check_equal` só funcionam dentro de um `test`.

Se o seu `jabu.json` já tem um script chamado `test`, o `jabu test` roda o script, como antes.

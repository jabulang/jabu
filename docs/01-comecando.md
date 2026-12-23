# Começando

<!-- description: Como instalar a Jabu no Windows, Linux, Mac e Termux, escrever o primeiro programa e usar os comandos run, build, check e init. -->

## Instalando

No **Windows**, abre o PowerShell e cola:

```
irm https://jabu.vinipires.dev/install.ps1 | iex
```

No **Linux**, no **Mac** e no Termux (Android):

```
curl -fsSL https://jabu.vinipires.dev/install.sh | sh
```

Fecha o terminal, abre de novo e confere:

```
jabu version
```

No Linux e no Mac você também precisa de um compilador de C, porque a Jabu usa ele por baixo. No Ubuntu é `sudo apt install build-essential`, no Mac é `xcode-select --install` e no Termux é `pkg install clang`. No Windows ele já vem junto.

## O primeiro programa

Cria um arquivo `ola.jabu`:

```jabu
fn main() {
    print("Olá, mundo!")
}
```

E roda:

```
jabu run ola.jabu
```

Todo programa começa pela `main`. É ali que você coloca o que quer que aconteça.

## Perguntando coisas pra quem usa

```jabu
fn main() {
    let nome = input("Qual seu nome? ").trim()
    print("Prazer, {nome}!")
}
```

`input` mostra a pergunta e espera a pessoa digitar. O `.trim()` tira os espaços que sobram nas pontas.

## Comentários

Tudo depois de `//` é ignorado. Serve pra deixar anotações pra você mesmo:

```jabu
fn main() {
    // isso aqui a Jabu não lê
    print(1)
}
```

## Os comandos

| Comando | Pra quê |
|---|---|
| `jabu run app.jabu` | roda o programa |
| `jabu run` | roda o projeto da pasta (o `main` do `jabu.json`) |
| `jabu check app.jabu` | só procura erros, sem rodar |
| `jabu build app.jabu` | cria o executável na pasta `build/` |
| `jabu test` | roda os testes (veja [Testes](11-testes.md)) |
| `jabu fmt` | arruma os espaços e a indentação de todos os `.jabu` do projeto |
| `jabu init` | começa um projeto novo |
| `jabu install nome` | instala um pacote |
| `jabu remove nome` | remove um pacote |
| `jabu update` | atualiza a Jabu |
| `jabu version` | mostra a versão |

O `jabu run` não deixa nada na sua pasta: ele compila escondido, roda e apaga. Só o `jabu build` cria arquivo, e é o executável, que roda sozinho em qualquer computador com o mesmo sistema, sem precisar da Jabu instalada. Quer ver o C que a Jabu gera? `jabu c app.jabu`.

### Scripts

Comandos que você usa sempre podem ganhar um nome, no `jabu.json`:

```
"scripts": {
  "start": "jabu run .",
  "start:prod": "JABU_ENV=production jabu run .",
  "dev": "jabu run exemplos.jabu"
}
```

Aí é só `jabu start`, `jabu dev` ou `jabu run start:prod`. O que vier depois vai pro programa: `jabu start --porta 8080`. O script roda na pasta do `jabu.json`, mesmo que você esteja numa subpasta.

O `NOME=valor` no começo vale no Windows também, porque é a própria Jabu que coloca a variável. Scripts com `&&`, `|` ou `>` rodam no terminal do sistema.

### Deixando o código arrumado

`jabu fmt` reescreve os `.jabu` do projeto com os espaços e a indentação que as docs usam: 4 espaços por nível, um espaço em volta de `=` e das contas, e no máximo uma linha em branco seguida. Comentários e textos ficam como estão. Pra um arquivo só: `jabu fmt app.jabu`.

Com `jabu fmt --check`, nada muda: ele só diz quais arquivos mudariam e termina com erro, o que serve pra um GitHub Actions. No VS Code, "Format Document" faz o mesmo.

### Começando de um template

Em vez de começar do zero, dá pra começar de um projeto pronto que algum pacote oferece:

```
jabu init saudacao:bot meu-bot
```

Isso cria a pasta `meu-bot` com o projeto do template e instala o que ele usa. Também funciona com uma pasta sua: `jabu init ./minha-base/ novo-projeto`. Os templates de cada pacote aparecem na página dele no [marketplace](https://jabu.vinipires.dev/marketplace/).

### Rodando na hora

O `jabu run` é feito pra você testar toda hora, então ele compila com o **tcc**, que leva uns 20 milissegundos em vez dos 300 do gcc. No Windows o tcc já vem junto da Jabu. No Linux, é só instalar: `sudo apt install tcc`. Sem ele, o `run` usa o gcc normalmente.

O `jabu build` e o modo `production` (`JABU_ENV=production`) sempre usam o gcc com otimização, porque aí o que importa é o programa rodar rápido, não compilar rápido. Pra escolher outro compilador, use a variável `JABU_CC`.

Dentro de um projeto (uma pasta com `jabu.json`), dá pra deixar o nome do arquivo de fora: `jabu run`, `jabu run .`, `jabu build` e `jabu check` usam o arquivo do `"main"`. Pra passar argumentos pro programa: `jabu run . a b`.

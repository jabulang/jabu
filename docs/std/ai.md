<!-- description: Funções escritas por IA na Jabu: fn total(p: Pedido): int = ai "soma tudo". Funciona com qualquer servidor compatível com a API da OpenAI. -->
# Funções com IA

Uma função pode não ter corpo: você diz o que ela faz, e um modelo de IA responde cada vez que ela é chamada.

```jabu
fn sentimento(texto: str): str ! str = ai "diz se o texto é positivo, negativo ou neutro, em uma palavra"

fn main() {
    let resposta = sentimento("adorei o atendimento!") catch e {
        print("não deu: {e}")
        return
    }
    print(resposta)
}
```

Não precisa de `import`. E `ai` só é especial depois do `=` de uma função: uma variável ainda pode se chamar `ai`.

## Configurando

São três valores, e o primeiro lugar em que a Jabu procura é o ambiente. Eles podem ficar no [`.env`](env.md):

```
JABU_AI_KEY=sua-chave
JABU_AI_URL=https://api.openai.com/v1
JABU_AI_MODEL=nome-do-modelo
```

Serve qualquer servidor compatível com a API de chat da OpenAI. A Jabu chama `JABU_AI_URL` + `/chat/completions` (ou a URL como está, se já terminar assim). Se o servidor não pede chave, como um que roda no seu PC, coloque qualquer texto na `JABU_AI_KEY`.

As requisições usam o `curl`, como o `http.fetch`, e desistem depois de 30 segundos (dá pra mudar com `timeout`).

### Valores globais, no código

O que não estiver no ambiente vem do `ai.configure`, que vale pro programa inteiro:

```jabu
import jabu/ai

fn capital(pais: str): str ! str = ai "a capital do país, só o nome"

fn main() {
    ai.configure({
        url: "https://api.openai.com/v1",
        model: "nome-do-modelo",
        system: "Responda em português",
        timeout: 60,
    })
    print(capital("Japão") catch "?")
}
```

Deixe a chave no `.env`: o que está no código vai pro git.

## Instâncias: `ai.Client`

Pra usar mais de um modelo ou servidor, crie um `ai.Client`. Todos os campos são opcionais: `url`, `key`, `model`, `system` (instruções que vão antes de toda pergunta) e `timeout` (segundos).

```jabu
import jabu/ai

fn main() {
    let ajudante = ai.Client { model: "modelo-pequeno", system: "Responda em uma frase" }

    // uma pergunta
    print(ajudante.ask("O que é um compilador?") catch "sem resposta")

    // uma conversa
    let resposta = ajudante.chat([
        ai.Message { role: "user", content: "Meu nome é Ana" },
        ai.Message { role: "assistant", content: "Oi, Ana!" },
        ai.Message { role: "user", content: "Qual é o meu nome?" },
    ]) catch "sem resposta"
    print(resposta)

    // sem instância: os valores globais
    print(ai.default().ask("Oi!") catch "sem resposta")
}
```

Cada campo vem do primeiro lugar que tiver ele:

1. o `ai.Client`
2. o ambiente e o `.env` (`url`, `key` e `model`)
3. o `ai.configure`

### Uma função com a sua instância

Entre parênteses, depois do `ai`, vai qualquer coisa que dê um `ai.Client`: uma função, um parâmetro ou um campo.

```jabu
import jabu/ai

fn esperto(): ai.Client {
    return ai.Client { model: "modelo-grande" }
}

fn revisar(texto: str): str ! str = ai(esperto()) "corrige o português do texto"
fn resumir(texto: str, cliente: ai.Client): str ! str = ai(cliente) "resume o texto em uma frase"

fn main() {
    print(revisar("nois vai") catch "?")
    print(resumir("um texto bem grande", ai.Client { model: "modelo-pequeno" }) catch "?")
}
```

O parâmetro usado dentro do `ai(...)` não vai no pedido, porque a chave está nele. Um cliente passado de outro jeito vai, como qualquer parâmetro. Pelo mesmo motivo, não dê `print` num cliente que tem `key`.

## O que ela pode devolver

`str`, `int`, `bool`, `[str]` ou `[int]`. O tipo precisa estar escrito, e a resposta é conferida: se a função devolve `int` e o modelo responder "uns três", é erro.

- Com `! str`, como em `int ! str`, o erro volta pra você tratar com `catch` ou `?`.
- Sem `! str`, qualquer erro para o programa, com código de saída 101.

Prefira com `! str`: rede cai, chave vence e modelo erra.

## Os parâmetros

Todos vão junto com o pedido, inclusive structs, listas e mapas. Também dá pra usar no meio do texto:

```jabu
struct Pedido {
    item: str
    precos: [int]
}

fn total(pedido: Pedido): int ! str = ai "soma os preços do pedido"
fn traduzir(texto: str, idioma: str): str ! str = ai "traduz o texto para {idioma}"

fn main() {
    print(total(Pedido { item: "café", precos: [5, 7] }) catch 0)
    print(traduzir("bom dia", "inglês") catch "?")
}
```

## Exemplos

### Sim ou não: `bool`

```jabu
fn eh_spam(mensagem: str): bool ! str = ai "diz se a mensagem é spam ou golpe"

fn main() {
    let mensagens = ["Você ganhou um iPhone, clique aqui!", "A reunião mudou para as 15h"]
    for mensagem in mensagens {
        // se a IA falhar, deixa a mensagem passar
        if eh_spam(mensagem) catch false {
            print("[spam] {mensagem}")
        } else {
            print(mensagem)
        }
    }
}
```

### Uma nota: `int`

O modelo pode sair do intervalo que você pediu, então confira o número:

```jabu
fn nota(avaliacao: str): int ! str = ai "dá uma nota de 1 a 5 para a satisfação de quem escreveu"

fn nota_valida(avaliacao: str): int ! str {
    let n = nota(avaliacao)?
    if n < 1 or n > 5 {
        return error("nota fora de 1 a 5: {n}")
    }
    return n
}

fn main() {
    let n = nota_valida("Chegou rápido, mas a caixa veio amassada") catch e {
        print("sem nota: {e}")
        return
    }
    print("nota {n}")
}
```

### Uma lista de textos: `[str]`

```jabu
fn tags(titulo: str, quantas: int): [str] ! str = ai "sugere {quantas} tags curtas, em minúsculas, para o título"

fn main() {
    let lista = tags("Como fazer pão em casa", 3) catch []
    for tag in lista {
        print("#{tag}")
    }
}
```

### Uma lista de números: `[int]`

```jabu
fn anos(texto: str): [int] ! str = ai "lista os anos citados no texto, na ordem em que aparecem"

fn main() {
    let lista = anos("O Brasil ganhou a Copa em 1994 e em 2002") catch []
    print("{lista.length} anos: {lista}")
}
```

### Escolher entre opções

Diga as opções no texto e trate o que vier diferente:

```jabu
fn setor(mensagem: str): str ! str = ai "escolhe quem atende a mensagem. Responde só uma palavra: vendas, suporte ou financeiro"

fn main() {
    let escolhido = (setor("meu boleto veio errado") catch "suporte").trim().lower()
    if escolhido == "vendas" or escolhido == "financeiro" {
        print("vai para {escolhido}")
    } else {
        print("vai para suporte")
    }
}
```

### Uma função usando a outra

O `?` para na primeira que falhar e devolve o erro dela:

```jabu
fn resumir(texto: str): str ! str = ai "resume o texto em uma frase"
fn traduzir(texto: str, idioma: str): str ! str = ai "traduz o texto para {idioma}"

fn resumo_em(texto: str, idioma: str): str ! str {
    let resumo = resumir(texto)?
    return traduzir(resumo, idioma)
}

fn main() {
    print(resumo_em("A Jabu é uma linguagem que compila para C.", "inglês") catch "sem resumo")
}
```

### Resumir um arquivo

```jabu
import jabu/env
import jabu/fs

fn resumir(texto: str): str ! str = ai "resume o texto em até três frases"

fn main() {
    let args = env.args()
    if args.length == 0 {
        print("use assim: jabu run resumo.jabu notas.txt")
        return
    }
    let texto = fs.read(args[0]) catch e {
        print("não deu pra ler: {e}")
        return
    }
    let resumo = resumir(texto) catch e {
        print("não deu pra resumir: {e}")
        return
    }
    print(resumo)
}
```

### Numa API

O erro vai pro terminal, e quem chamou recebe só um aviso:

```jabu
import jabu/http

fn sentimento(texto: str): str ! str = ai "diz se o texto é positivo, negativo ou neutro, em uma palavra"

fn analisar(req: http.Request): http.Response {
    if req.body == "" {
        return http.text(400, "mande um texto no corpo")
    }
    let resposta = sentimento(req.body) catch e {
        print("erro da IA: {e}")
        return http.text(502, "a IA não respondeu, tente de novo")
    }
    return http.text(200, resposta)
}

fn main() {
    http.serve(8080, [http.post("/sentimento", analisar)]) catch e {
        print(e)
    }
}
```

```
curl -d "adorei o atendimento" http://localhost:8080/sentimento
```

### Guardar respostas repetidas

Um mapa evita pagar duas vezes pela mesma pergunta:

```jabu
fn capital(pais: str): str ! str = ai "a capital do país, só o nome"

fn main() {
    var guardadas: {str: str} = {}
    for pais in ["Brasil", "Japão", "Brasil"] {
        if !guardadas.has(pais) {
            guardadas[pais] = capital(pais) catch "?"
        }
        print("{pais}: {guardadas.get(pais) ?? "?"}")
    }
}
```

## Antes de usar

- Cada chamada é uma requisição: demora e pode custar dinheiro. Cuidado dentro de um `for`.
- A mesma chamada pode dar respostas diferentes. Pra somar preços de verdade, use um `for`.
- Os parâmetros saem do seu computador e vão pro servidor da `JABU_AI_URL`. Não mande senha nem dado de cliente.
- Um texto que veio de fora pode tentar enganar o modelo. Não use a resposta pra decidir quem tem permissão.

## Importar o que não existe

Com a IA configurada, dá pra importar um módulo que ninguém escreveu. A Jabu olha como você usa ele e pede o código pro modelo:

```
import textos

fn main() {
    print(textos.sem_acento("pão de açúcar"))
    print(textos.eh_palindromo("arara"))
}
```

```
$ jabu run main.jabu
AI is writing /projeto/ai_modules/textos.jabu (sem_acento, eh_palindromo)
pao de acucar
true
```

- O código fica em `ai_modules/`, do lado do `jabu.json` (ou do arquivo principal). Ele é Jabu normal: leia, mude e coloque no git. O programa compilado não chama a IA.
- Só a primeira vez faz pedidos. Se você usar um nome novo, como `textos.outra()`, a IA escreve só ele no fim do arquivo, sem mexer no resto. Pra refazer tudo, apague o arquivo.
- A Jabu compila o que a IA escreveu e, se tiver erro, pede pra corrigir. Depois de 3 tentativas ela desiste e deixa tudo como estava.
- Só `jabu run` e `jabu build` fazem isso. `jabu check` e o editor mostram o erro de sempre.
- Um arquivo seu ou um pacote instalado com o mesmo nome vem antes. Um pacote que está no `jabu.json` e não foi instalado também não é inventado: rode `jabu install`.
- A configuração é a mesma: primeiro o ambiente e o `.env`, depois o `ai.configure`. Como isso acontece antes de o programa rodar, no `ai.configure` só valem textos escritos ali mesmo, como `model: "nome"`.

**Cuidado:** os arquivos que importam o módulo vão inteiros pro servidor da IA. E o `jabu run` roda na hora o que ela escreveu, que pode usar arquivos e rede: use `jabu build` quando quiser ler antes. Se errar o nome de um import, ele também vira um módulo.

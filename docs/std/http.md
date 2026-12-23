# jabu/http: criando uma API

```
import jabu/http
```

## Uma API em 10 linhas

```jabu
import jabu/http

fn ola(req: http.Request): http.Response {
    let nome = req.query.get("nome") ?? "mundo"
    return http.text(200, "Olá, {nome}!")
}

fn main() {
    let rotas = [http.get("/", ola)]
    http.serve(8080, rotas) catch e {
        print(e)
    }
}
```

Roda e abre http://localhost:8080/?nome=Ana no navegador. Cada requisição aparece no terminal, tipo `GET / 200`.

## Rotas

Uma rota liga um caminho a uma função. A função recebe a requisição e devolve a resposta.

```
http.get("/usuarios", listar)
http.post("/usuarios", criar)
http.put("/usuarios/:id", trocar)
http.patch("/usuarios/:id", editar)
http.delete("/usuarios/:id", apagar)
```

Uma parte com `:` no começo é um parâmetro. Com a rota `/usuarios/:id`, quem acessa `/usuarios/7` chega na função com `req.params["id"]` valendo `"7"`.

Um `*` no começo da última parte pega o resto do caminho, com as barras. Com `/docs/*pagina`, quem acessa `/docs/guias/api` chega com `req.params["pagina"]` valendo `"guias/api"`. Só `/docs` não entra nessa rota: pra ele, faça outra.

Você não precisa tratar caminho que não existe: a Jabu responde 404 sozinha. Se o caminho existe mas com outro método (um `POST` numa rota só de `GET`), ela responde 405.

Pra ter sua própria página de não encontrado, coloque um `http.fallback` na lista. Ele só é chamado quando nenhuma outra rota serve:

```
http.fallback(fn(req) {
    return http.html(404, "<h1>Essa página não existe</h1>")
})
```

## O que chega: `http.Request`

| Campo | O que tem |
|---|---|
| `req.method` | `"GET"`, `"POST"`... |
| `req.path` | o caminho, tipo `"/usuarios/7"` |
| `req.params` | os `:parametros` da rota |
| `req.query` | o que vem depois do `?` na URL |
| `req.headers` | os cabeçalhos, com o nome em minúsculas |
| `req.body` | o corpo, normalmente um JSON |
| `req.ip` | quem pediu, tipo `"203.0.113.7"`. Atrás de um proxy, use `http.real_ip(req)` |

## O que volta: `http.Response`

| Função | Devolve |
|---|---|
| `http.text(status, texto)` | texto |
| `http.html(status, html)` | uma página |
| `http.json(status, texto)` | JSON (use com `json.encode`) |
| `http.redirect(url)` | manda o navegador pra outro endereço |
| `http.with_header(resp, nome, valor)` | a mesma resposta com mais um cabeçalho |
| `http.cors(resp)` | libera a resposta pra sites em outro domínio |
| `http.file(caminho)` | um arquivo do disco, do jeito que ele é: imagem, fonte, PDF |

## Arquivos e imagens

O `http.file` manda um arquivo inteiro, byte por byte, com o tipo certo pela extensão (`image/png` pra `.png`). Se o arquivo não existe, ele responde 404.

Pra servir uma pasta inteira, como as imagens e o CSS de um site, use o `http.static`:

```jabu
import jabu/http

fn main() {
    let rotas = [
        http.get("/", fn(req) {
            return http.html(200, "<link rel=\"stylesheet\" href=\"/estilo.css\"><img src=\"/logo.png\">")
        }),
        http.static("/", "public"),
    ]
    http.serve(8080, rotas) catch e {
        print(e)
    }
}
```

Com isso, `/logo.png` responde com `public/logo.png`. Ele não sai da pasta (`..` não passa) e não mostra arquivo escondido (os que começam com `.`). Se o arquivo não existe, a Jabu continua procurando nas outras rotas, então o `static` pode ficar em qualquer lugar da lista. Também dá pra pôr num caminho: `http.static("/arquivos", "uploads")`.

## Uma API com JSON

```jabu
import jabu/http
import jabu/json
import jabu/env

fn erro(status: int, mensagem: str): http.Response {
    var corpo = json.object()
    corpo = json.set(corpo, "erro", json.str(mensagem))
    return http.json(status, json.encode(corpo))
}

fn somar(req: http.Request): http.Response {
    let dados = json.parse(req.body) catch e {
        return erro(400, "mande um JSON: {e}")
    }
    let a = json.int(dados, "a") ?? 0
    let b = json.int(dados, "b") ?? 0

    var corpo = json.object()
    corpo = json.set(corpo, "resultado", json.num(a + b))
    return http.json(200, json.encode(corpo))
}

fn main() {
    let porta = (env.get("PORT") ?? "8080").to_int() catch 8080
    let rotas = [http.post("/somar", somar)]
    http.serve(porta, rotas) catch e {
        print(e)
    }
}
```

Testando no terminal:

```
curl -X POST -d '{"a": 2, "b": 3}' localhost:8080/somar
```

A porta vem da variável `PORT`, porque é assim que a maioria das hospedagens passa a porta pro seu programa.

## Chamando outra API

```jabu
import jabu/http
import jabu/json

fn main() {
    let resposta = http.fetch("GET", "https://api.github.com/repos/jabulang/jabu", {"User-Agent": "jabu"}, "") catch e {
        print("não consegui: {e}")
        return
    }
    let repo = json.parse(resposta.body) catch json.null()
    print("estrelas: {json.int(repo, "stargazers_count") ?? 0}")
}
```

`http.fetch(método, url, cabeçalhos, corpo)` devolve uma `http.Response` com `status` e `body`. Pra um GET simples, `http.get_text(url)` já devolve o corpo direto.

O `fetch` usa o `curl` do sistema, que já vem no Windows 10 e 11 e na maioria dos Linux.

## Antes e depois das rotas

Algumas coisas valem pra todas as rotas: conferir login, limitar pedidos, colocar um cabeçalho. Elas entram na mesma lista das rotas:

```
import jabu/http

fn main() {
    let senha = "abc"
    let routes = [
        http.limit(60, 60),
        http.allow_from(["https://meusite.com"]),
        http.before(fn(req: http.Request): http.Response? {
            if req.path.starts_with("/admin") and (req.headers.get("authorization") ?? "") != senha {
                return http.text(401, "sem acesso")
            }
            return none
        }),
        http.after(fn(req: http.Request, res: http.Response): http.Response {
            return http.with_header(res, "X-Feito-Com", "Jabu")
        }),
        http.get("/admin", fn(req: http.Request): http.Response { return http.text(200, "painel") }),
    ]
    http.serve(8080, routes) catch e {
        print(e)
    }
}
```

- `http.before(f)` roda antes das rotas, em todo pedido. Se devolver uma resposta, ela vai direto e as rotas nem rodam. Com `none`, segue normal.
- `http.after(f)` recebe a resposta pronta e devolve a que vai ser enviada.
- `http.limit(max, segundos)` deixa cada endereço fazer até `max` pedidos por janela de segundos. Os outros recebem `429` com `Retry-After`.
- `http.allow_from([...])` deixa páginas desses sites chamarem a API pelo navegador. Com `["*"]`, qualquer site.

Rodam na ordem da lista. Se o servidor estiver atrás de um proxy, como Cloudflare, Discloud ou nginx, o endereço que chega é o do proxy. Nesse caso, `http.real_ip(req)` pega o de quem pediu pelos cabeçalhos que o proxy manda, e o `http.limit` já usa ele. Sem proxy na frente, qualquer um pode escrever esses cabeçalhos, então não confie neles.

## O que ainda não dá

- O servidor atende uma requisição de cada vez. Pra maioria das APIs não faz diferença, mas uma rota que demora segura as outras.
- Pra WebSocket, use o [jabu/ws](ws.md).
